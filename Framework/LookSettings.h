#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

#include <nlohmann/json.hpp>

// 見た目の切り替え（見た目１／見た目２）。
//
// 2 つの案を見比べてから 1 つに決めるためのもの。見た目だけでなく、
// ステージ（レベルデザイン）とカメラの設定も見た目ごとに別に持つ。
// ステージもカメラも、もともとシーンの JSON に入っているので、
// 見た目ごとに読み書きする JSON を分けるだけで一緒に切り替わる。
//
//   見た目１：Game.json（今まで通り）
//   見た目２：Game_look2.json
//
// 見た目２の JSON がまだ無いときは見た目１の JSON を読む。
// つまり最初は見た目１のステージのコピーから始まり、保存した時点で別のファイルになる
namespace Look
{
	// 見た目の数。増やすときはここと、絵を選んでいる所（PrefabRegistry など）を足す
	inline constexpr int count = 2;

	// 今の見た目（1 始まり）
	inline int current = 1;

	// どの見た目で終わったかを覚えておくファイル。
	// 次に起動したときも同じ見た目から始まるようにするため
	inline constexpr auto settingsPath = "../../assets/look.json";

	// シーンの JSON の名前に付ける印。見た目１は今までのファイルをそのまま使うので何も付けない
	inline std::string SceneSuffix(const int look)
	{
		return look <= 1 ? std::string() : "_look" + std::to_string(look);
	}

	inline std::string SceneSuffix()
	{
		return SceneSuffix(current);
	}

	// 画面に出す名前
	inline std::string Label(const int look)
	{
		return look == 1 ? "見た目１" : look == 2 ? "見た目２" : "見た目" + std::to_string(look);
	}

	// 絵のパスを、今の見た目用のものに置き換える。
	//
	// 見た目２なら "assets/xxx.png" を "assets/look2/xxx.png" に読み替え、
	// そのファイルがあればそちらを返す。無ければ元のパスのまま。
	// こうしておくと、見た目２の絵を同じ名前で assets/look2/ に置くだけで
	// オブジェクトのコードを一つも変えずに差し替わる（無いものは見た目１の絵のまま）。
	// そのかわり、見た目２の絵は元の絵と同じ大きさ・同じコマの並びで作ること
	inline std::wstring ResolveAsset(const std::wstring& path)
	{
		if (current <= 1)
		{
			return path;
		}

		static const std::wstring marker = L"assets/";
		const size_t pos = path.find(marker);

		if (pos == std::wstring::npos)
		{
			return path;
		}

		const std::wstring lookDir = L"look" + std::to_wstring(current) + L"/";

		// 最初から見た目専用のフォルダを指しているもの（プレイヤーなど）はそのまま
		if (path.compare(pos + marker.size(), lookDir.size(), lookDir) == 0)
		{
			return path;
		}

		std::wstring candidate = path;
		candidate.insert(pos + marker.size(), lookDir);

		// 同じ絵を何度も読むので、ファイルがあるかどうかは一度だけ調べて覚えておく
		static std::unordered_map<std::wstring, bool> found;
		auto it = found.find(candidate);

		if (it == found.end())
		{
			std::error_code error;
			it = found.emplace(candidate, std::filesystem::exists(candidate, error)).first;
		}

		return it->second ? candidate : path;
	}

	inline void Load()
	{
		current = 1;

		std::ifstream in(settingsPath, std::ios::binary);
		if (!in)
		{
			return;
		}

		const nlohmann::json root = nlohmann::json::parse(in, nullptr, false);
		if (root.is_object() && root.contains("current") && root["current"].is_number_integer())
		{
			const int value = root["current"].get<int>();

			// 壊れた値で起動できなくならないように、範囲外は見た目１に戻す
			current = (value >= 1 && value <= count) ? value : 1;
		}
	}

	inline void Save()
	{
		nlohmann::json root;
		root["current"] = current;

		std::ofstream out(settingsPath, std::ios::binary | std::ios::trunc);
		if (out)
		{
			out << root.dump(1) << "\n";
		}
	}
}
