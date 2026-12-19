#include "PrefabRegistry.h"

#include "GameObject.h"
#include "PhysicsTest.h"

#include "BoxCollider2D.h"
#include "FallingFloorComponent.h"
#include "AutoTileComponent.h"
#include "CameraController.h"
#include "PlayerController.h"
#include "Rigidbody2DComponent.h"
#include "TextLabel.h"
#include "PlatformLayoutComponent.h"
#include "AnimatorComponent.h"
#include "CheckpointComponent.h"
#include "CheckpointLayoutComponent.h"
#include "RetryTransitionComponent.h"
#include "SpeedBoostComponent.h"
#include "BreakableObjectComponent.h"
#include "BreakableLayoutComponent.h"
#include "OneWayPlatformLayoutComponent.h"
#include "DashOrbComponent.h"
#include "TutorialSignComponent.h"
#include "DemoWallComponent.h"
#include "PlayerAudioComponent.h"
#include "WarpComponent.h"
#include "GoalComponent.h"
#include "StartPointComponent.h"
#include "KeyComponent.h"
#include "DoorComponent.h"
#include "StaminaComponent.h"
#include "AccelerationDeviceComponent.h"
#include "SpringComponent.h"
#include "SpikeTrapComponent.h"
#include "GravityBodyComponent.h"
#include "AfterImageComponent.h"
#include "SpikeComponent.h"
#include "LookSettings.h"

void RegisterPrefabs()
{
	// player
	PrefabRegistry::Instance().Register("player", [](GameObject& object)
	{
		object.SetTag(ObjectTag::PLAYER);

		// physics
		auto& playerRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.f);
		playerRb.SetFreezeRotation(true);
		playerRb.SetGravity(800.f);
		// 当たり判定の高さは縦 1 マス（64px、比率 64 / 83.2 / 2 = 0.3846）。
		// 横幅は角に引っかからないよう、見た目より片側 4px ずつ細くして 56px
		//（比率 56 / 83.2 / 2 = 0.3365）。これで 1 マスの通路に 4px ずつ余裕ができる。
		object.AddComponent<BoxCollider2D>(
			DirectX::XMFLOAT2(0.3365f, 0.3846f), DirectX::XMFLOAT2(0.f, 0.f), false, *object.GetTransform());

		// animation
		auto& anim = object.AddComponent<AnimatorComponent>(object.GetRenderer());
		anim.SetRenderLayer(RenderLayer::Player);
		anim.SetSortOrder(0);

		if (Look::current == 2)
		{
			// 見た目２：ダンゴムシ（tools/build_dango.py が作る）。
			// PlayerController は待機・歩き・ジャンプ・ダッシュ・スライディングの
			// 名前でアニメを切り替えるので、絵の無いものにも 1 コマの絵を入れておく
			struct DangoAnim
			{
				const char* name;   // PlayerController が使う名前（Right / Left を付ける前）
				const char* sheet;  // assets/look2/player/ のシート名（_r / _l を付ける前）
				int lastFrame;
				float fps;
				bool loop;
			};

			static constexpr DangoAnim dangoAnims[] =
			{
				// 待機は 4 コマのうち 1 コマだけ息をする。4fps でほぼ 1 秒に 1 回
				{ "Static", "dango_idle", 3, 4.0f, true },

				// 歩きは脚を交互に出す 4 コマ。キツネの歩き（14fps）より少し遅くして、小さい虫らしくちょこちょこ動かす
				{ "Walk", "dango_walk", 3, 10.0f, true },

				// 丸まって転がる 4 コマ（ダッシュ中と空中）。PlayerController::UpdateRoll。
				// 1 コマで甲羅の継ぎ目 1/4 本分だけ回り、4 コマで継ぎ目 1 本分進んで元の絵に戻る。
				// 本当の転がる速さに合わせると 80fps 近くになりちらつくので、目で追える 16fps にした
				{ "Roll", "dango_roll", 3, 16.0f, true },

				// 丸まったまま止まっているとき（低い隙間の中など）。転がる絵のままだと、止まっているのに回って見えた
				{ "RollStill", "dango_roll", 0, 1.0f, true },

				// 丸まりかけ（2 コマ）と開きかけ（3 コマ）。1 回だけ流す。
				// 長さは PlayerController の curlDuration / uncurlDuration と合わせる（2 / 20 = 0.1 秒、3 / 20 = 0.15 秒）
				{ "Curl", "dango_curl", 1, 20.0f, false },
				{ "Uncurl", "dango_uncurl", 2, 20.0f, false },

				// しゃがみ（見た目２でも下を押せばしゃがむ）は立った絵のまま
				{ "Slide", "dango", 0, 1.0f, true },
			};

			for (const DangoAnim& entry : dangoAnims)
			{
				for (const bool isRight : { true, false })
				{
					const std::string animName = std::string(entry.name) + (isRight ? "Right" : "Left");
					const std::string base = std::string("../../assets/look2/player/") + entry.sheet + (isRight ? "_r" : "_l");
					const std::wstring wideBase(base.begin(), base.end());

					anim.AddAnimation(animName, wideBase + L".png", wideBase + L".json");
					anim.SetAnimationRange(animName, 0, entry.lastFrame, entry.fps, entry.loop);
				}
			}
		}
		else
		{
			//待機中に表示する
			// 待機（4 コマ）
			anim.AddAnimation("StaticRight", L"../../assets/player/player_idle_r.png", L"../../assets/player/player_idle_r.json");
			anim.AddAnimation("StaticLeft",  L"../../assets/player/player_idle_l.png", L"../../assets/player/player_idle_l.json");

			// 歩き（8 コマ）
			anim.AddAnimation("WalkRight", L"../../assets/player/player_walk_r.png", L"../../assets/player/player_walk_r.json");
			anim.AddAnimation("WalkLeft",  L"../../assets/player/player_walk_l.png", L"../../assets/player/player_walk_l.json");

			// ジャンプ（かがむ → 上昇 → 落下の 3 コマ）
			anim.AddAnimation("JumpRight", L"../../assets/player/player_jump_r.png", L"../../assets/player/player_jump_r.json");
			anim.AddAnimation("JumpLeft",  L"../../assets/player/player_jump_l.png", L"../../assets/player/player_jump_l.json");

			// ダッシュ（前傾の 6 コマ）
			anim.AddAnimation("DashRight", L"../../assets/player/player_dash_r.png", L"../../assets/player/player_dash_r.json");
			anim.AddAnimation("DashLeft",  L"../../assets/player/player_dash_l.png", L"../../assets/player/player_dash_l.json");

			// スライディング
			anim.AddAnimation("SlideRight", L"../../assets/player/player_slide_r.png", L"../../assets/player/player_slide_r.json");
			anim.AddAnimation("SlideLeft",  L"../../assets/player/player_slide_l.png", L"../../assets/player/player_slide_l.json");

			// 待機はゆっくりループ
			// 待機は 8 コマ。呼吸と尻尾の振りを入れたぶん増やしてある
			anim.SetAnimationRange("StaticRight", 0, 7, 9.0f, true);
			anim.SetAnimationRange("StaticLeft",  0, 7, 9.0f, true);

			// 歩き
			anim.SetAnimationRange("WalkRight", 0, 7, 14.0f, true);
			anim.SetAnimationRange("WalkLeft",  0, 7, 14.0f, true);

			// ジャンプは一度だけ再生し、落下の絵で止める
			anim.SetAnimationRange("JumpRight", 0, 2, 12.0f, false);
			anim.SetAnimationRange("JumpLeft",  0, 2, 12.0f, false);

			// ダッシュは速くループ
			anim.SetAnimationRange("DashRight", 0, 5, 20.0f, true);
			anim.SetAnimationRange("DashLeft",  0, 5, 20.0f, true);

			// スライディングは 8 コマ。しゃがみでも同じ絵を使うので、
			// 止まっている間も尻尾が振れるようにコマを増やしてある
			anim.SetAnimationRange("SlideRight", 0, 7, 10.0f, true);
			anim.SetAnimationRange("SlideLeft",  0, 7, 10.0f, true);
		}

		// 最初に表示するアニメーションを決める。
		anim.SetCurrAnimation("StaticRight");

		// AddAnimation() が画像のフレーム寸法をScaleへ設定するため、
		// 全アニメーションの登録後にプレイヤーの表示サイズを設定する。（横1.3マス × 縦1.3マス）
		object.GetTransform()->SetScale({ 83.2f, 83.2f, 1.0f });

		// ダッシュ中の残像
		object.AddComponent<AfterImageComponent>();

		//加速
		object.AddComponent<SpeedBoostComponent>();

		//スタミナ（試用なので消して差し替えてね）
		object.AddComponent<StaminaComponent>();

		//プレイヤーのSE管理
		object.AddComponent<PlayerAudioComponent>();

		// script
		auto& controller = object.AddComponent<PlayerController>();
		controller.SetInput(object.GetContext().keyboard, object.GetContext().mouse);
		object.AddComponent<CameraController>();

		//トランジション
		object.AddComponent<RetryTransitionComponent>();

		auto& label = object.AddComponent<TextLabel>();
		label.posOffset = { 10.f, 0.f };
		label.isDrawingScreen = true;
	});

	// block (physics sample)
	PrefabRegistry::Instance().Register("block", [](GameObject& object)
	{
		object.SetTag(ObjectTag::BLOCK);

		auto& anim = object.AddComponent<AnimatorComponent>(object.GetRenderer());
		anim.SetRenderLayer(RenderLayer::Default);
		anim.SetSortOrder(0);
		anim.SetStatic(L"../../assets/jinx.jpg");

		object.GetTransform()->SetScale(0.05f);

		auto& rb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
		rb.SetGravity(500.f);

		object.AddComponent<BoxCollider2D>(
			DirectX::XMFLOAT2(0.5f, 0.5f),
			DirectX::XMFLOAT2(0.f, 0.f),
			false,
			*object.GetTransform());

		object.AddComponent<PhysicsTest>();
	});

	//プラットフォーム
	PrefabRegistry::Instance().Register("platform_layout", [](GameObject& object)
		{
			//object.AddComponent<PlatformLayoutComponent>();
		});
	//編集モードで個別配置する地面
	PrefabRegistry::Instance().Register("platform", [](GameObject& object)
		{
			object.SetTag(ObjectTag::GROUND);

			// 地面の見た目：隣との繋がりで絵を切り替える（オートタイル）。
			// 8 列 x 6 行のタイルセットから 1 コマを選ぶ
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetSheet(
				L"../../assets/tile_ground_auto.png",
				AutoTileComponent::sheetColumns,
				AutoTileComponent::sheetRows);

			// タイリングは使わない。使うとタイルセット全体が繰り返される
			anim.SetTileSize({ 0.0f, 0.0f });

			object.AddComponent<AutoTileComponent>();

			// 初期サイズ。編集モードのインスペクターから変更できる
			// 1 マス（64px）にそろえる
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			// 動かない地面として設定
			auto& platformRb =
				object.AddComponent<Rigidbody2DComponent>(
					*object.GetTransform(),
					1.0f);
			platformRb.SetGravity(0.0f);
			platformRb.SetIsStatic(true);

			// 通常の当たり判定。triggerはfalse
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());
		});
	// チェックポイント
	PrefabRegistry::Instance().Register("checkpoint", [](GameObject& object)
		{
			object.SetTag(ObjectTag::CHECKPOINT);

			// チェックポイントの画像とアニメーションを管理する。
			auto& anim = object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(1);

			// プレイヤーが触れるまでは、これまで使っていた静止画像を表示する。
			anim.SetStatic(L"../../assets/flag.png");

			// 旗のアニメーション。触れる前からはためかせる。
			// 止まっている旗は「ただ置いてあるもの」に見えてしまう
			anim.AddAnimation(
				"Wave",
				L"../../assets/flag_wave.png",
				L"../../assets/flag_wave.json");

			// 触れる前の黒い旗。コマ割りは同じなので json は使い回す
			anim.AddAnimation(
				"WaveDark",
				L"../../assets/flag_wave_dark.png",
				L"../../assets/flag_wave.json");

			// 4 コマ繰り返し。どちらの状態でも同じ速さではためく
			anim.SetAnimationRange("Wave", 0, 3, 8.0f, true);
			anim.SetAnimationRange("WaveDark", 0, 3, 8.0f, true);

			// 触れるまでは黒いまま
			anim.SetCurrAnimation("WaveDark");

			// 静止画像・シート画像の登録で変わったサイズを、表示用の大きさに設定する。
			// 1 マス（64px）にそろえる
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			// チェックポイントを物理的に動かない状態にする。
			auto& checkpointRb =
				object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			checkpointRb.SetGravity(0.0f);
			checkpointRb.SetIsStatic(true);

			// プレイヤーが触れたことを検知するTrigger判定。
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,
				*object.GetTransform());

			// 接触時の復帰地点登録と、アニメーション開始を担当する。
			object.AddComponent<CheckpointComponent>();
		});
	PrefabRegistry::Instance().Register("checkpoint_layout", [](GameObject& object)
		{
			object.AddComponent<CheckpointLayoutComponent>();
		});

	// 壊せるオブジェクトの配置
	PrefabRegistry::Instance().Register("breakable_layout", [](GameObject& object)
		{
			object.AddComponent<BreakableLayoutComponent>();
		});

	//針
	PrefabRegistry::Instance().Register("spike", [](GameObject& object)
		{
			object.SetTag(ObjectTag::SPIKE);

			// 針の見た目（絵の下 3 分の 2 が当たり判定と同じ高さ）
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_spike.png");
			object.GetTransform()->SetScale({ 64.f, 64.f, 1.f });
		
			auto& spikeRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);

			spikeRb.SetGravity(0.0f);
			spikeRb.SetIsStatic(true);

			// 絵とぴったり同じ大きさ。
			// 1 マス 64px のうち、下から 42px ぶんが針の本体
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 21.0f / 64.0f),
				DirectX::XMFLOAT2(0.0f, -11.0f / 64.0f),
				true,
				*object.GetTransform());

			object.AddComponent<SpikeComponent>().SetDirection(
				SpikeComponent::Direction::Up);
		});

	// 針の罠ブロック（1 マス）。乗れる地形で、踏むと予兆のあと上に針が出る（SpikeTrapComponent）。
	// 絵は tools/gen_spike_trap.py
	// ふつうの罠と速い罠は、絵と速さの設定だけが違う
	const auto setupSpikeTrap = [](GameObject& object, const wchar_t* texture, const bool isFast)
		{
			object.SetTag(ObjectTag::GROUND);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(texture);
			object.GetTransform()->SetScale({ 64.f, 64.f, 1.f });

			auto& trapRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);
			trapRb.SetGravity(0.0f);
			trapRb.SetIsStatic(true);

			// 1 マスまるごとの地形
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			object.AddComponent<SpikeTrapComponent>().SetFast(isFast);
		};

	PrefabRegistry::Instance().Register("spike_trap", [setupSpikeTrap](GameObject& object)
		{
			setupSpikeTrap(object, L"../../assets/tile_spike_trap.png", false);
		});

	// 速く出る針の罠。予兆が短く、絵は黒っぽい鋼に金（ふつうの罠の上位版に見せる）
	PrefabRegistry::Instance().Register("spike_trap_fast", [setupSpikeTrap](GameObject& object)
		{
			setupSpikeTrap(object, L"../../assets/tile_spike_trap_fast.png", true);
		});

	// 針（天井）。上向きの針を上下にひっくり返したもの
	PrefabRegistry::Instance().Register("spike_down", [](GameObject& object)
		{
			object.SetTag(ObjectTag::SPIKE);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_spike_down.png");
			object.GetTransform()->SetScale({ 64.f, 64.f, 1.f });

			auto& downRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);
			downRb.SetGravity(0.0f);
			downRb.SetIsStatic(true);

			// 上をそろえて、下から 42px ぶん
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 21.0f / 64.0f),
				DirectX::XMFLOAT2(0.0f, 11.0f / 64.0f),
				true,
				*object.GetTransform());

			object.AddComponent<SpikeComponent>().SetDirection(
				SpikeComponent::Direction::Down);
		});

	// 針（右向き）。左の壁から生える
	PrefabRegistry::Instance().Register("spike_right", [](GameObject& object)
		{
			object.SetTag(ObjectTag::SPIKE);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_spike_right.png");
			object.GetTransform()->SetScale({ 64.f, 64.f, 1.f });

			auto& rightRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);
			rightRb.SetGravity(0.0f);
			rightRb.SetIsStatic(true);

			// 左をそろえて、横 42px ぶん
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(21.0f / 64.0f, 0.5f),
				DirectX::XMFLOAT2(-11.0f / 64.0f, 0.0f),
				true,
				*object.GetTransform());

			object.AddComponent<SpikeComponent>().SetDirection(
				SpikeComponent::Direction::Right);
		});

	// 針（左向き）。右の壁から生える
	PrefabRegistry::Instance().Register("spike_left", [](GameObject& object)
		{
			object.SetTag(ObjectTag::SPIKE);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_spike_left.png");
			object.GetTransform()->SetScale({ 64.f, 64.f, 1.f });

			auto& leftRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);
			leftRb.SetGravity(0.0f);
			leftRb.SetIsStatic(true);

			// 右をそろえて、横 42px ぶん
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(21.0f / 64.0f, 0.5f),
				DirectX::XMFLOAT2(11.0f / 64.0f, 0.0f),
				true,
				*object.GetTransform());

			object.AddComponent<SpikeComponent>().SetDirection(
				SpikeComponent::Direction::Left);
		});




	// 壊れる床
	PrefabRegistry::Instance().Register("breakable_floor", [](GameObject& object)
		{
			object.SetTag(ObjectTag::GROUND);

			auto& rb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);

			rb.SetGravity(0.0f);
			rb.SetIsStatic(true);

			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			auto& breakable = object.AddComponent<BreakableObjectComponent>();
			breakable.SetBreakType(
				BreakableObjectComponent::BreakType::Dive);
		});

	// 壊れる壁
	// 壊れる壁。重力つき（下に支えが無くなると落ちる）は、絵と GravityBodyComponent だけが違う
	const auto setupBreakableWall = [](GameObject& object, const wchar_t* texture)
		{
			object.SetTag(ObjectTag::GROUND);

			// 壊れる壁の見た目
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(texture);

			// 1 マスで完結する絵なので、繰り返しは使わない
			anim.SetTileSize({ 0.0f, 0.0f });

			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& rb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);

			rb.SetGravity(0.0f);
			rb.SetIsStatic(true);

			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			auto& breakable = object.AddComponent<BreakableObjectComponent>();
			breakable.SetBreakType(
				BreakableObjectComponent::BreakType::Boost);
		};

	PrefabRegistry::Instance().Register("breakable_wall", [setupBreakableWall](GameObject& object)
		{
			setupBreakableWall(object, L"../../assets/tile_breakable.png");
		});

	// 重力つきの壊れる壁。下に支えが無くなると真下へ落ち、はさまれたプレイヤーは死ぬ。
	// 絵は壊れる壁に下向きの山形を足したもの（tools/gen_gravity.py）
	PrefabRegistry::Instance().Register("breakable_wall_gravity", [setupBreakableWall](GameObject& object)
		{
			setupBreakableWall(object, L"../../assets/tile_breakable_gravity.png");
			object.AddComponent<GravityBodyComponent>();
		});



	// 隠しブロック。
	//
	// 地形とまったく同じ絵で出す。オートタイルの隣接判定にも参加させるので、
	// 周りの地形の縁の絵も「ここは地面である」として描かれる。
	// 参加させないと、ここだけ縁が回り込んでしまって一目で分かってしまう。
	//
	// sheet だけ差し替えて、ひび入りの隠しブロック（下の "hidden_block_cracked"）にも使う
	const auto setupHiddenBlock = [](GameObject& object, const wchar_t* sheet)
		{
			object.SetTag(ObjectTag::GROUND);

			// 見た目は "platform" とまったく同じ設定にする
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetSheet(
				sheet,
				AutoTileComponent::sheetColumns,
				AutoTileComponent::sheetRows);
			anim.SetTileSize({ 0.0f, 0.0f });

			object.AddComponent<AutoTileComponent>();

			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& hiddenRb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);
			hiddenRb.SetGravity(0.0f);
			hiddenRb.SetIsStatic(true);

			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			// 壊し方は壊れる壁と同じ（ダッシュ）。
			// 破片だけは地形の絵にして、壊れた後も地形が崩れたように見せる
			auto& hiddenBreak =
				object.AddComponent<BreakableObjectComponent>();
			hiddenBreak.SetBreakType(
				BreakableObjectComponent::BreakType::Boost);
			hiddenBreak.SetPieceTexture(L"../../assets/tile_ground.png");
		};

	PrefabRegistry::Instance().Register("hidden_block", [setupHiddenBlock](GameObject& object)
		{
			setupHiddenBlock(object, L"../../assets/tile_ground_auto.png");
		});

	// ひび入りの隠しブロック。地形の絵に、外から見える面（隣にブロックが無い面）だけ
	// うっすらひびを描き足したもの（tools/gen_hidden_cracked.py）。
	// よく見れば壊せそうと分かる、気づいた人へのごほうび用。並び・当たり判定・壊し方は隠しブロックと同じ
	PrefabRegistry::Instance().Register("hidden_block_cracked", [setupHiddenBlock](GameObject& object)
		{
			setupHiddenBlock(object, L"../../assets/tile_hidden_cracked_auto.png");
		});

	// 片方向足場
	PrefabRegistry::Instance().Register("one_way_platform",
		[](GameObject& object)
		{
			object.SetTag(ObjectTag::ONE_WAY_PLATFORM);

			// 片方向足場の見た目
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_oneway.png");
			anim.SetTileSize({ 64.0f, 64.0f });

			// 1 マス（64px）にそろえる
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& rb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);

			rb.SetGravity(0.0f);
			rb.SetIsStatic(true);

			// 上をそろえて、高さは 24px。
			// 絵（tile_oneway.png の上 24px）と 1 ドットもずらさない。
			// 上基準なので、足場の上面が 1 マスの上辺にそろう
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 12.0f / 64.0f),
				DirectX::XMFLOAT2(0.0f, 20.0f / 64.0f),
				false,
				*object.GetTransform());
		});

	// 片方向足場の配置
	// 消える床（名前は以前のまま falling_floor）。乗ると揺れてその場で消え、しばらくすると戻ってくる
	// ふつうの床とすぐ崩れる床は、絵と調整値だけが違う
	const auto setupFallingFloor = [](GameObject& object, const wchar_t* texture, const bool isFast)
		{
			// 最初は普通の地形扱い。すり抜けるかどうかは床ごとの設定で、
			// FallingFloorComponent が毎フレーム ONE_WAY_PLATFORM に切り替える
			object.SetTag(ObjectTag::GROUND);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(texture);
			anim.SetTileSize({ 64.0f, 64.0f });

			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& rb = object.AddComponent<Rigidbody2DComponent>(
				*object.GetTransform(), 1.0f);

			rb.SetGravity(0.0f);
			rb.SetIsStatic(true);

			// 片方向足場と同じ形（上をそろえた 24px）
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 12.0f / 64.0f),
				DirectX::XMFLOAT2(0.0f, 20.0f / 64.0f),
				false,
				*object.GetTransform());

			object.AddComponent<FallingFloorComponent>().SetFast(isFast);
		};

	PrefabRegistry::Instance().Register("falling_floor", [setupFallingFloor](GameObject& object)
		{
			setupFallingFloor(object, L"../../assets/tile_falling.png", false);
		});

	// すぐ崩れる消える床。乗ってから消えるまでが短い。絵は赤茶けたひび入りの石（tools/gen_crumble_floor.py）
	PrefabRegistry::Instance().Register("falling_floor_fast", [setupFallingFloor](GameObject& object)
		{
			setupFallingFloor(object, L"../../assets/tile_falling_fast.png", true);
		});

	PrefabRegistry::Instance().Register("one_way_platform_layout",
		[](GameObject& object)
		{
			//object.AddComponent<OneWayPlatformLayoutComponent>();
		});

	//共通ワープのトリガー。移動先はシーンごとにインスペクターで設定
	// ステージ全体の背景。
	//
	// 当たり判定も Rigidbody も持たない、ただの絵。
	// プレハブにしてあるのは、編集モードでコピーして
	// 横に並べられるようにするため
	PrefabRegistry::Instance().Register("background", [](GameObject& object)
		{
			object.SetTag(ObjectTag::DEFAULT);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());

			anim.SetRenderLayer(RenderLayer::BackGround);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/haikei.png");

			// 5 画面分の幅、2 画面分の高さ
			object.GetTransform()->SetScale({ 9600.0f, 2160.0f, 1.0f });
		});

	PrefabRegistry::Instance().Register("warp", [](GameObject& object)
		{
			object.SetName("Warp");

			//Triggerの大きさ。
			object.GetTransform()->SetScale({ 80.0f,160.0f,1.0f });

			auto& warpRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);

			warpRb.SetGravity(0.0f);
			warpRb.SetIsStatic(true);

			//Triggerなのでプレイヤーを押さず接触の検知のみ
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,
				*object.GetTransform());

			object.AddComponent<WarpComponent>();
		});

	PrefabRegistry::Instance().Register("goal", [](GameObject& object)
		{
			object.SetName("Goal");

			// ゴールの見た目
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_goal.png");

			//初期サイズ。編集モードで変更可
			// 1 マス（64px）にそろえる
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			//Trigger
			auto& goalRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);

			goalRb.SetGravity(0.0f);
			goalRb.SetIsStatic(true);

			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,	//Triggerのみでプレイヤーを押さない
				*object.GetTransform());

			object.AddComponent<GoalComponent>();
		});

	// スタート地点の旗（1 マス）。ゴールに触れたあと、クリア演出が終わるとここへ飛ぶ。
	// 絵は tools/gen_start_flag.py。触れても何も起きない目印なので、当たり判定は持たない
	PrefabRegistry::Instance().Register("start_point", [](GameObject& object)
		{
			object.SetName("StartPoint");

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);

			// チェックポイントの旗と同じ並び（プレイヤーより奥）
			anim.SetSortOrder(1);
			anim.SetStatic(L"../../assets/tile_start.png");

			// 1 マス（64px）にそろえる
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			object.AddComponent<StartPointComponent>();
		});


	// ばね（1 マス）。触れると上へ跳ね上げる（SpringComponent）
	// 上向きのばね。重力つき（下に支えが無くなると落ちる）は、絵と GravityBodyComponent だけが違う。
	// 重力つきの絵はコマの並びが同じなので、JSON は tile_spring.json を使う
	const auto setupSpring = [](GameObject& object, const wchar_t* sheet)
		{
			object.SetName("Spring");

			// 絵は 3 コマ（0：待機、1：伸びきり、2：戻りかけ）。tools/gen_spring.py
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.AddAnimation("Idle", sheet, L"../../assets/tile_spring.json");
			anim.SetAnimationRange("Idle", 0, 0, 1.0f, true);
			anim.AddAnimation("Bounce", sheet, L"../../assets/tile_spring.json");
			// 伸びきり → 戻りかけを 1 回だけ。長さは SpringComponent::bounceAnimDuration と同じ
			anim.SetAnimationRange("Bounce", 1, 2, 15.0f, false);
			anim.SetCurrAnimation("Idle");
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& springRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			springRb.SetGravity(0.0f);
			springRb.SetIsStatic(true);

			// 当たり判定は、待機の絵のばねの部分だけ（トリガー）。
			// 絵は 32 ドットで、板の上面が 14 行目・板の幅が 3〜28 列目（gen_spring.py）。
			// 64px のマスでは 上端 = 中心から +4px（32 - 28）、下端 = マスの下端（-32px）。
			//   halfExtents.y = (4 + 32) / 2 / 64 = 18 / 64、offset.y = (4 - 32) / 2 / 64 = -14 / 64
			//   halfExtents.x = 26 ドット ÷ 32 ÷ 2 = 0.40625
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.40625f, 18.0f / 64.0f),
				DirectX::XMFLOAT2(0.0f, -14.0f / 64.0f),
				true,	// トリガー
				*object.GetTransform());

			object.AddComponent<SpringComponent>();
		};

	PrefabRegistry::Instance().Register("spring", [setupSpring](GameObject& object)
		{
			setupSpring(object, L"../../assets/tile_spring.png");
		});

	// 重力つきのばね。下に支えが無くなると真下へ落ち、はさまれたプレイヤーは死ぬ。
	// 絵は土台を重りにして下向きの山形を足したもの（tools/gen_gravity.py）
	PrefabRegistry::Instance().Register("spring_gravity", [setupSpring](GameObject& object)
		{
			setupSpring(object, L"../../assets/tile_spring_gravity.png");
			object.AddComponent<GravityBodyComponent>();
		});

	// 横向きのばね（1 マス）。壁に付けて置き、触れると横へ弾き飛ばす。
	// 絵は上向きのばねを回したもの（gen_spring.py）で、コマの並びは同じなので JSON も同じものを使う。
	// directionX：+1 は右へ弾く（土台が左＝壁が左）、-1 は左へ弾く
	auto registerSideSpring = [](const char* prefabName, const wchar_t* sheet, const float directionX)
		{
			PrefabRegistry::Instance().Register(prefabName, [sheet, directionX](GameObject& object)
				{
					object.SetName("Spring");

					auto& anim =
						object.AddComponent<AnimatorComponent>(object.GetRenderer());
					anim.SetRenderLayer(RenderLayer::Default);
					anim.SetSortOrder(0);
					anim.AddAnimation("Idle", sheet, L"../../assets/tile_spring.json");
					anim.SetAnimationRange("Idle", 0, 0, 1.0f, true);
					anim.AddAnimation("Bounce", sheet, L"../../assets/tile_spring.json");
					anim.SetAnimationRange("Bounce", 1, 2, 15.0f, false);
					anim.SetCurrAnimation("Idle");
					object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

					auto& springRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
					springRb.SetGravity(0.0f);
					springRb.SetIsStatic(true);

					// 上向きのばねの当たり判定を 90 度回したもの（縦と横を入れ替え、土台の側へ寄せる）
					object.AddComponent<BoxCollider2D>(
						DirectX::XMFLOAT2(18.0f / 64.0f, 0.40625f),
						DirectX::XMFLOAT2(-directionX * 14.0f / 64.0f, 0.0f),
						true,	// トリガー
						*object.GetTransform());

					object.AddComponent<SpringComponent>().directionX = directionX;
				});
		};

	registerSideSpring("spring_right", L"../../assets/tile_spring_right.png", 1.0f);
	registerSideSpring("spring_left", L"../../assets/tile_spring_left.png", -1.0f);

	// ダッシュのオーブ（1 マス）。取るとダッシュが使えるようになる（DashOrbComponent）
	PrefabRegistry::Instance().Register("dash_orb", [](GameObject& object)
		{
			object.SetName("DashOrb");

			// 光る 4 コマ（tools/gen_dash_orb.py）。8fps で 1 周 0.5 秒、ゆっくり脈打つ速さ
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			// 台座より手前、プレイヤーより奥
			anim.SetSortOrder(1);
			anim.AddAnimation("Idle", L"../../assets/tile_dash_orb.png", L"../../assets/tile_dash_orb.json");
			anim.SetAnimationRange("Idle", 0, 3, 8.0f, true);
			anim.SetCurrAnimation("Idle");
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& orbRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			orbRb.SetGravity(0.0f);
			orbRb.SetIsStatic(true);

			// 当たり判定は玉と光の輪のあたり（トリガー）。
			// 玉は半径 7 ドット、光の輪は半径 11 ドット（32 ドットの絵）。
			// 輪の少し内側の 10 ドット = 10 / 32 ≒ 0.3 マス。触れたつもりで取れないことが無いよう、玉より広め
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.3f, 0.3f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,	// トリガー
				*object.GetTransform());

			object.AddComponent<DashOrbComponent>();
		});

	// オーブの台座（1 マス）。飾り。オーブが特別な物だと見せるために下に置く。
	// 当たり判定は付けない（乗ったり引っかかったりせず、プレイヤーは前を通り過ぎる）
	PrefabRegistry::Instance().Register("dash_shrine", [](GameObject& object)
		{
			object.SetName("DashShrine");

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			// プレイヤーやオーブより奥に描く
			anim.SetSortOrder(-1);
			anim.SetStatic(L"../../assets/tile_dash_shrine.png");
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });
		});

	// チュートリアルの看板（1 マス）。画面にキー（Z など）を大きく出し、触れると光る（TutorialSignComponent）
	PrefabRegistry::Instance().Register("tutorial_sign", [](GameObject& object)
		{
			object.SetName("TutorialSign");

			// 横にキーの文字、縦に状態を並べた絵（tools/gen_tutorial.py）。
			// どのコマを出すかは TutorialSignComponent::UpdateScreen が決める
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			// プレイヤーより奥（前を通り過ぎる）
			anim.SetSortOrder(-1);
			anim.SetSheet(
				L"../../assets/tile_tutorial.png",
				TutorialSignComponent::glyphCount,
				TutorialSignComponent::sheetRows);
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& signRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			signRb.SetGravity(0.0f);
			signRb.SetIsStatic(true);

			// 触れたかを見るだけ（トリガー）。1 マスちょうど
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,
				*object.GetTransform());

			object.AddComponent<TutorialSignComponent>();
		});

	// デモ版の行き止まり（1 マス、通れない壁）。触れると「今はデモ版だからいけないよ。」を出す（DemoWallComponent）。
	// 通路の床から天井まで縦に積んで使う（跳び越えられないように）
	PrefabRegistry::Instance().Register("demo_wall", [](GameObject& object)
		{
			object.SetName("DemoWall");

			// 壁として扱う（地形と同じく、乗ったり壁に張り付いたりできる）
			object.SetTag(ObjectTag::GROUND);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_demo_wall.png");

			// 1 マスで完結する絵なので、繰り返しは使わない（壊れる壁と同じ）
			anim.SetTileSize({ 0.0f, 0.0f });

			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& wallRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			wallRb.SetGravity(0.0f);
			wallRb.SetIsStatic(true);

			// 1 マスちょうどの、通れない当たり判定
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			object.AddComponent<DemoWallComponent>();
		});

	// 鍵（1 マス）。触れると拾い、プレイヤーについてくる（KeyComponent）
	PrefabRegistry::Instance().Register("key", [](GameObject& object)
		{
			object.SetName("Key");

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			// ついてくるときにプレイヤーの後ろに見えるよう、プレイヤー（0）より奥
			anim.SetSortOrder(-1);
			anim.SetStatic(L"../../assets/tile_key.png");
			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& keyRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			keyRb.SetGravity(0.0f);
			keyRb.SetIsStatic(true);

			// 当たり判定は鍵の絵のあたり（トリガー）。絵は横 22 ドット・縦 14 ドットほど（32 ドット中）。
			// 触れたつもりで拾えないことが無いよう、横 0.35・縦 0.3 マスと絵より少し広め
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.35f, 0.3f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,	// トリガー
				*object.GetTransform());

			object.AddComponent<KeyComponent>();
		});

	// 鍵で開く扉（1 マス、通れない）。鍵を持って触れると、つながった扉ごと消える（DoorComponent）。
	// 縦に積んで使う
	PrefabRegistry::Instance().Register("door", [](GameObject& object)
		{
			object.SetName("Door");

			// 壁として扱う（地形と同じく、乗ったり壁に張り付いたりできる）
			object.SetTag(ObjectTag::GROUND);

			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_door.png");

			// 1 マスで完結する絵なので、繰り返しは使わない（壊れる壁と同じ）
			anim.SetTileSize({ 0.0f, 0.0f });

			object.GetTransform()->SetScale({ 64.0f, 64.0f, 1.0f });

			auto& doorRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);
			doorRb.SetGravity(0.0f);
			doorRb.SetIsStatic(true);

			// 1 マスちょうどの、通れない当たり判定
			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				false,
				*object.GetTransform());

			// 消え方は壊れる壁と同じ。プレイヤーの動きでは壊れないようにする
			auto& doorBreak = object.AddComponent<BreakableObjectComponent>();
			doorBreak.SetBreakType(BreakableObjectComponent::BreakType::None);
			doorBreak.SetPieceTexture(L"../../assets/tile_door.png");

			object.AddComponent<DoorComponent>();
		});

	//加速装置
	PrefabRegistry::Instance().Register("acceleration_device", [](GameObject& object)
		{
			object.SetName("AccelerationDevice");

			// 加速装置の見た目
			auto& anim =
				object.AddComponent<AnimatorComponent>(object.GetRenderer());
			anim.SetRenderLayer(RenderLayer::Default);
			anim.SetSortOrder(0);
			anim.SetStatic(L"../../assets/tile_boost.png");
			object.GetTransform()->SetScale({ 64.0f,64.0f,1.0f });

			auto& deviceRb = object.AddComponent<Rigidbody2DComponent>(*object.GetTransform(), 1.0f);

			deviceRb.SetGravity(0.0f);
			deviceRb.SetIsStatic(true);

			object.AddComponent<BoxCollider2D>(
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				true,	//Trigger
				*object.GetTransform());

			object.AddComponent<AccelerationDeviceComponent>();
		});
}

