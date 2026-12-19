#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "Keyboard.h"
#include "MonoBehavior.h"
#include "Mouse.h"
#include "RenderLayer.h"

// チュートリアルの看板（1 マス）。画面にキー（Z など）を大きく出す。
// そのキーが押されている間は画面が青く光り、文字が押し込まれる。
// 「このキーを押せばいい」と、押した手ごたえで分かるようにするため
//（以前はプレイヤーが触れたら光っていたが、それだと何を押したかと結びつかなかった）。
//
// 以前は触れると上に説明の板（キー・点か棒・説明）を出していたが、
// 板を読む間は足が止まるので、看板そのものに大きく出す形にした。
//
// キーは行（rows）の「キー」に書く。「/」で区切ったものや 2 行目以降も、順番に切り替えて出す
//（例：キー「S/↓」→ S と ↓ を交互に出す）。中身は編集モードのインスペクターで書き換える
//（シーンの JSON に保存。SceneLayout の tutorialSettings）。
// 「つなぎ」「説明」「押し方」は以前の名残で、今は画面に出さない（保存はそのまま残す）。
//
// 文字はフォントでは書かず、看板の絵に描いてある（tools/gen_tutorial.py）。
// フォントを大きくするとぼやけ、プレイヤーより手前に出てしまうため。
// 絵は横にキーの文字、縦に状態（消えている・点いている・押し込み、それぞれ左右反転あり）を並べてある
class TutorialSignComponent : public MonoBehavior
{
public:
	enum class Mark
	{
		Tap,   // 点：押す
		Hold,  // 棒：押し続ける
		None,  // なし
	};

	struct Row
	{
		std::string keys = "Z";
		std::string joiner = "or";
		Mark mark = Mark::Tap;
		std::string label;
	};

	static constexpr int maxRows = 3;

	// 絵の並び。tools/gen_tutorial.py の GLYPH_ORDER（横）と SIGN_ROWS（縦）に合わせる
	static constexpr int glyphCount = 45;
	static constexpr int sheetRows = 6;

	// 初めて置いたときの中身。ダッシュの説明（左クリックを押し続ける。以前は Z だった）
	std::vector<Row> rows = { Row{ "Click", "or", Mark::Hold, "ダッシュ" } };

	// キーを離してから光を消すまでの時間（秒）。
	// 押してすぐ離すと 1 フレームほどしか光らず、光ったと分からないため
	static constexpr double lingerSeconds = 0.25;

	// キーが複数あるとき、1 つを出しておく時間（秒）
	static constexpr double keyCycleSeconds = 1.0;

	// 今あるすべての看板。GameScene::OnDrawUI が画面の絵を切り替えるのに使う。
	// 全オブジェクト（2500 個ほど）から毎フレーム GetComponent で探すと、それだけで 1ms 以上かかっていた
	static std::vector<TutorialSignComponent*>& All()
	{
		static std::vector<TutorialSignComponent*> all;
		return all;
	}

	TutorialSignComponent()
	{
		All().push_back(this);
	}

	~TutorialSignComponent() override
	{
		std::erase(All(), this);
	}

	TutorialSignComponent(const TutorialSignComponent&) = delete;
	TutorialSignComponent& operator=(const TutorialSignComponent&) = delete;

	void Awake() override
	{
		if (owner != nullptr)
		{
			anim = owner->GetComponent<AnimatorComponent>();
		}
	}

	// 左右の反転（ケーブルを右に出すか左に出すか）。
	// 絵ごと反転すると文字まで裏返るので、反転した形の行を使う（UpdateScreen）
	bool IsFlipX() const
	{
		return flipX;
	}

	void SetFlipX(const bool inFlip)
	{
		flipX = inFlip;
		shownFrame = -1;
	}

	// 画面に出すコマを選ぶ。GameScene::OnDrawUI から毎フレーム呼ぶ。
	// 編集モードではコンポーネントの Update が来ないが、ここは呼ばれるので、
	// 編集中もキーを書き換えればすぐ看板に出る（押せば光るのも確かめられる）
	void UpdateScreen()
	{
		if (anim == nullptr)
		{
			return;
		}

		const double now = Now();

		// 出すキーを全部の行から集める
		std::vector<int> glyphs;

		for (int i = 0; i < RowCount(); ++i)
		{
			for (const std::string& key : SplitKeys(rows[i].keys))
			{
				glyphs.push_back(GlyphIndex(key));
			}
		}

		// キーが空のときは「?」を出す。何も出ないと、置いたのに壊れて見える
		if (glyphs.empty())
		{
			glyphs.push_back(unknownGlyph);
		}

		// 看板のキーのうち、今押されているもの。
		// 「S/↓」の看板で S が出ているときに ↓ を押したら、↓ に切り替えて光らせる
		int pressedGlyph = -1;
		const Keyboard* input = owner != nullptr ? &owner->GetContext().keyboard : nullptr;
		const Mouse* mouse = owner != nullptr ? &owner->GetContext().mouse : nullptr;

		if (input != nullptr)
		{
			for (const int glyph : glyphs)
			{
				// 左クリックはキーボードではないので別に見る
				if (glyph == clickGlyph)
				{
					if (mouse != nullptr && mouse->LeftPressed())
					{
						pressedGlyph = glyph;
						break;
					}

					continue;
				}

				const int keyCode = KeyCodeOf(glyph);

				if (keyCode >= 0 && input->KeyIsPressed(static_cast<unsigned char>(keyCode)))
				{
					pressedGlyph = glyph;
					break;
				}
			}
		}

		if (pressedGlyph >= 0)
		{
			litGlyph = pressedGlyph;
			litUntil = now + lingerSeconds;
		}

		const bool isPressed = pressedGlyph >= 0;
		const bool isLit = isPressed || now < litUntil;

		// 光っている間（離した直後も）は押したキーを出し続ける。
		// それ以外は、キーが複数あれば順番に切り替える
		const int glyph = isLit
			? litGlyph
			: glyphs[static_cast<size_t>(now / keyCycleSeconds) % glyphs.size()];

		int row = isLit ? (isPressed ? rowPressed : rowOn) : rowOff;

		if (flipX)
		{
			row += rowFlipOffset;
		}

		const int frame = row * glyphCount + glyph;

		// 変わったときだけ絵を差し替える
		if (frame != shownFrame)
		{
			anim->SetAnimationRange("Static", frame, frame, 1.f, false);
			shownFrame = frame;
		}
	}

private:
	// 縦の並び（gen_tutorial.py の SIGN_ROWS）。反転したものは 3 行下にある
	static constexpr int rowOff = 0;
	static constexpr int rowOn = 1;
	static constexpr int rowPressed = 2;
	static constexpr int rowFlipOffset = 3;

	// 横の並び（gen_tutorial.py の GLYPH_ORDER）：A〜Z、0〜9、↑↓←→、Shift、Space、Enter、左クリック、?
	static constexpr int digitGlyph = 26;
	static constexpr int upGlyph = 36;
	static constexpr int downGlyph = 37;
	static constexpr int leftGlyph = 38;
	static constexpr int rightGlyph = 39;
	static constexpr int shiftGlyph = 40;
	static constexpr int spaceGlyph = 41;
	static constexpr int enterGlyph = 42;
	static constexpr int clickGlyph = 43;
	static constexpr int unknownGlyph = 44;

	// キーの名前から、絵の横の番号を出す。大文字小文字は区別しない
	static int GlyphIndex(const std::string& key)
	{
		std::string upper = key;

		for (char& c : upper)
		{
			if (c >= 'a' && c <= 'z')
			{
				c = static_cast<char>(c - 'a' + 'A');
			}
		}

		if (upper.size() == 1)
		{
			const char c = upper[0];

			if (c >= 'A' && c <= 'Z')
			{
				return c - 'A';
			}

			if (c >= '0' && c <= '9')
			{
				return digitGlyph + (c - '0');
			}
		}

		if (upper == "↑" || upper == "UP") { return upGlyph; }
		if (upper == "↓" || upper == "DOWN") { return downGlyph; }
		if (upper == "←" || upper == "LEFT") { return leftGlyph; }
		if (upper == "→" || upper == "RIGHT") { return rightGlyph; }
		if (upper == "SHIFT" || upper == "シフト") { return shiftGlyph; }
		if (upper == "SPACE" || upper == "スペース") { return spaceGlyph; }
		if (upper == "ENTER" || upper == "RETURN" || upper == "エンター") { return enterGlyph; }
		if (upper == "CLICK" || upper == "LCLICK" || upper == "MOUSE" ||
			upper == "クリック" || upper == "左クリック") { return clickGlyph; }

		return unknownGlyph;
	}

	// 絵の横の番号から、そのキーの仮想キーコード（Keyboard が使う番号）を出す。無ければ -1
	static int KeyCodeOf(const int glyph)
	{
		if (glyph >= 0 && glyph < digitGlyph)
		{
			return 'A' + glyph;
		}

		if (glyph >= digitGlyph && glyph < upGlyph)
		{
			return '0' + (glyph - digitGlyph);
		}

		// Windows の仮想キーコード（VK_UP など）。PlayerController.cpp の KEY_* と同じ値
		switch (glyph)
		{
		case upGlyph:    return 0x26;
		case downGlyph:  return 0x28;
		case leftGlyph:  return 0x25;
		case rightGlyph: return 0x27;
		case shiftGlyph: return 0x10;
		case spaceGlyph: return 0x20;
		case enterGlyph: return 0x0D;
		default:         return -1;
		}
	}

	int RowCount() const
	{
		return std::clamp(static_cast<int>(rows.size()), 0, maxRows);
	}

	static std::string Trim(std::string_view s)
	{
		const size_t begin = s.find_first_not_of(" \t");

		if (begin == std::string_view::npos)
		{
			return {};
		}

		const size_t end = s.find_last_not_of(" \t");
		return std::string(s.substr(begin, end - begin + 1));
	}

	// 「S/↓」を「S」「↓」に分ける。空のものは飛ばす
	static std::vector<std::string> SplitKeys(const std::string& keys)
	{
		std::vector<std::string> result;
		size_t begin = 0;

		while (begin <= keys.size())
		{
			const size_t slash = keys.find('/', begin);
			const size_t end = (slash == std::string::npos) ? keys.size() : slash;
			std::string one = Trim(std::string_view(keys).substr(begin, end - begin));

			if (!one.empty())
			{
				result.push_back(std::move(one));
			}

			if (slash == std::string::npos)
			{
				break;
			}

			begin = slash + 1;
		}

		return result;
	}

	// キーの切り替えは時刻で数える。編集モードでは Update が来ないので deltaTime で数えられない
	static double Now()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}

	AnimatorComponent* anim = nullptr;
	bool flipX = false;

	// 最後に押されたキー（絵の横の番号）と、光を消す時刻
	int litGlyph = 0;
	double litUntil = 0.0;

	// 今出しているコマ（-1 = まだ出していない）
	int shownFrame = -1;
};
