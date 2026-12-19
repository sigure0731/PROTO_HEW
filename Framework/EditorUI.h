#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

#include "RenderSystem.h"
#include "StageAreas.h"
class PhysicsSystem;
class GameObject;
class Scene;
class Camera2D;
class SceneManager;
struct ID3D11ShaderResourceView;

class EditorUI
{
public:
	enum class Mode
	{
		EDIT,
		PLAY
	};

	void Draw(SceneManager& sceneManager, Camera2D& camera);
	void ToggleVisible();

	// 表示の切替と、編集モード／プレイモードの切替をまとめて行う。
	// （F1 で「エディターを出して編集モード」までいくため）
	void ToggleVisible(SceneManager& sceneManager);

	// 編集モード中の表示倍率（マウスホイールで変わる）
	float GetViewRange() const
	{
		return editorViewRange;
	}

	bool IsVisible() const
	{
		return isVisible;
	}

	// 当たり判定の枠を表示するか
	bool ShowColliders() const
	{
		return showColliders;
	}

	bool IsPaused() const
	{
		return isPaused;
	}

	bool ShouldTick();

	Mode GetMode() const
	{
		return mode;
	}

	bool IsEditMode() const
	{
		return mode == Mode::EDIT;
	}

private:
	// Undo/Redo 用に保存するオブジェクトの状態
	struct ObjectSnapshot
	{
		std::string prefabName;
		std::string name;
		bool isLayoutObject = false;
		DirectX::XMFLOAT3 position = {};
		DirectX::XMFLOAT3 rotation = {};
		DirectX::XMFLOAT3 scale = { 1.f, 1.f, 1.f };

		// 保存と同じ中身（SceneLayout::SaveObjectText）。コンポーネントの設定もすべて入る。
		// 名前と Transform だけでは、インスペクターで変えた数値やコライダーの形を戻せないため
		std::string state;
	};

	struct HistoryEntry
	{
		enum class Type
		{
			MODIFY, // 名前・Transform・設定の変更
			CREATE,
			DESTROY,
			STAGE   // ステージ全体の設定（エリア・画面の UI の位置・背景）
		};

		Type type = Type::MODIFY;

		// 同じ操作でまとめて消した／置いたものには同じ番号が入る。
		// 0 なら単独の操作。Ctrl+Z はこの番号の塊をまとめて戻す
		std::uint64_t groupId = 0;

		std::uint64_t instanceId = 0;
		ObjectSnapshot before; // MODIFY：変更前 / DESTROY：削除前
		ObjectSnapshot after; // MODIFY：変更後 / CREATE：生成時

		// STAGE のときだけ使う（SceneLayout::SaveStageText）
		std::string stageBefore;
		std::string stageAfter;
	};

	// UI widgets
	void DrawHierarchy(Scene& scene);
	void DrawInspector(Scene& scene);
	void DrawToolbar(SceneManager& sceneManager);
	void HandleViewportMouse(Scene& scene, Camera2D& camera);
	void DrawSelectionOutline(GameObject& obj, const Camera2D& camera);
	void DrawLayoutSave(SceneManager& sceneManager);
	void DrawPrefabPalette(Scene& scene, const Camera2D& camera);
	void DrawDebug(PhysicsSystem& physics, RenderSystem& render);
	void HandleCamPan(Camera2D& camera);
	void HandleCamZoom();

	void ValidateSelection(Scene& scene);

	GameObject* Pick(Scene& scene, const Camera2D& camera, DirectX::XMFLOAT2 mousePosScreen);

	void EnterPlayMode(SceneManager& sceneManager);
	void EnterEditMode(SceneManager& sceneManager);

	// 見た目を切り替える。今の見た目のステージを保存してから、シーンを読み直す
	void SwitchLook(SceneManager& sceneManager, int look);

	bool CanEditViewport() const
	{
		return mode == Mode::EDIT || isPaused;
	}

	// グリッド・矩形ツール
	bool IsRectToolActive() const
	{
		return IsEditMode() && !isAreaToolActive &&
			(isRectEraser || !rectPrefab.empty());
	}

	bool IsRectPrefab(const std::string& prefabName) const;
	void HandleRectTool(Scene& scene, const Camera2D& camera);
	void CancelRectTool();

	// 四角の中にあるものをまとめて消す
	void EraseInRect(
		Scene& scene,
		DirectX::XMFLOAT2 rectMin,
		DirectX::XMFLOAT2 rectMax);

	// ブラシ：パレットで選んだものを、マウス位置に置き続ける
	bool IsBrushActive() const
	{
		return IsEditMode() && !isAreaToolActive &&
			(!brushPrefab.empty() || isEraser);
	}

	void HandleBrush(Scene& scene, const Camera2D& camera);
	void DrawBrushPreview(const Camera2D& camera);
	void CancelBrush();
	void DrawGrid(const Camera2D& camera);
	void DrawRectPreview(const Camera2D& camera);
	void DrawColliderOutlines(Scene& scene, const Camera2D& camera);

	// エリア（カメラが映す範囲）
	void DrawAreaWindow(Scene& scene);
	void HandleAreaTool(const Camera2D& camera);
	void DrawAreas(const Camera2D& camera);

	// プレイ中のカメラ描画範囲を枠で示す
	void DrawCameraView(Scene& scene, const Camera2D& camera);

	// 画面に重ねる UI（スタミナゲージ）を編集モードで動かす。
	// つかんでいる間は true を返し、その間はオブジェクトの選択やドラッグをさせない
	bool HandleHudDrag();
	void DrawHudOverlay();

	// 隠しブロックの場所を編集モードだけで示す
	void DrawHiddenBlocks(Scene& scene, const Camera2D& camera);

	// エリアの範囲をドラッグで変える
	void DrawAreaHandles(const Camera2D& camera);

	// 長さ（px）をマス数に直す
	int CellCount(float length) const;
	int PickAreaHandle(const Camera2D& camera, DirectX::XMFLOAT2 mouse) const;
	void ResizeArea(const Camera2D& camera, DirectX::XMFLOAT2 mouse);

	// 指定したエリアの枠の線の上にマウスがあるか（取っ手ではなく、辺そのもの）
	bool IsOnAreaEdge(
		const Camera2D& camera,
		DirectX::XMFLOAT2 mouse,
		int areaIndex) const;

	// 枠の線をクリックされたエリアを探す。無ければ -1
	int PickAreaEdge(const Camera2D& camera, DirectX::XMFLOAT2 mouse) const;

	// Ctrl+C / Ctrl+V でエリアやオブジェクトを複製する
	void HandleClipboard(Scene& scene, const Camera2D& camera);

	// ------------------------------------------------ 範囲選択
	// 何も持っていないときに、置いたもののない所（背景の上）からドラッグすると四角で囲んで選べる。
	// 選んだものはまとめて動かす・Delete で消す・Ctrl+C / Ctrl+V で複製できる
	bool IsRangeSelectable(Scene& scene, GameObject& obj) const;
	bool IsInGroupSelection(const GameObject* obj) const;
	void FinishMarquee(Scene& scene, const Camera2D& camera);
	void MoveGroup(const Camera2D& camera);
	void DeleteSelection(Scene& scene);
	void HandleSelectionKeys(Scene& scene);
	void DrawMarquee(const Camera2D& camera);
	void DrawGroupInspector(Scene& scene);
	void ClearGroupSelection();

	// 選んでいるものを並べ直す。2 つ以上なら範囲選択、1 つなら今までの 1 つ選び
	void SetSelection(std::vector<GameObject*> objects);

	// 大きさを変えずに、区画ごと動かす
	void MoveArea(const Camera2D& camera, DirectX::XMFLOAT2 mouse);

	// コライダーの大きさをドラッグで変える
	void DrawColliderHandles(Camera2D& camera);
	void DrawRollCollider(Camera2D& camera);

	// 落ちたら戻る高さの赤い線。つかんで上下に動かせる
	void DrawFallLimit(const Camera2D& camera);
	bool IsNearFallLimit(const Camera2D& camera) const;
	bool HandleFallLimitDrag(const Camera2D& camera);
	bool isFallLimitDragging = false;
	int PickColliderHandle(
		GameObject& obj, Camera2D& camera, DirectX::XMFLOAT2 mouse);
	void ResizeCollider(
		GameObject& obj, Camera2D& camera, DirectX::XMFLOAT2 mouse);

	// オブジェクトそのもの（見た目のスケール）の大きさを変える取っ手
	void DrawObjectHandles(Camera2D& camera);
	int PickObjectHandle(
		GameObject& obj, Camera2D& camera, DirectX::XMFLOAT2 mouse);
	void ResizeObject(
		GameObject& obj, Camera2D& camera, DirectX::XMFLOAT2 mouse);

	// 置こうとしているマスを空ける。
	// 別の種類が置いてあれば消して上書きし、置いてよければ true を返す
	bool PrepareCell(
		Scene& scene,
		DirectX::XMFLOAT2 point,
		const std::string& prefabName);
	DirectX::XMFLOAT2 SnapToGrid(DirectX::XMFLOAT2 pos, const DirectX::XMFLOAT3& scale) const;

	// Undo/Redo
	static ObjectSnapshot TakeSnapshot(GameObject& obj);
	static ObjectSnapshot TakeHistorySnapshot(GameObject& obj);

	// 編集モードで、タイルのつながりを貼り直すべきフレームか
	bool ShouldRefreshAutoTiles(Scene& scene);
	size_t autoTileObjectCount = 0;
	bool isAutoTileDirty = true;
	static void ApplySnapshot(GameObject& obj, const ObjectSnapshot& snapshot);
	static bool IsSameState(const ObjectSnapshot& a, const ObjectSnapshot& b);
	GameObject* Respawn(Scene& scene, const ObjectSnapshot& snapshot);
	void RemapInstanceId(std::uint64_t oldId, std::uint64_t newId);

	void PushHistory(HistoryEntry entry);
	void RecordModify(GameObject& obj, const ObjectSnapshot& before);
	void RecordCreate(GameObject& obj);
	void RecordDestroy(GameObject& obj);
	void TrackInspectorEdit(GameObject& obj, const ObjectSnapshot& frameStart);

	void Undo(Scene& scene);
	void Redo(Scene& scene);

	// 履歴 1 つぶんだけ戻す／やり直す
	void UndoOne(Scene& scene);
	void RedoOne(Scene& scene);

	// ここからここまでを「ひとつの操作」としてまとめる
	void BeginHistoryGroup();
	void EndHistoryGroup();
	void HandleHistoryShortcuts(Scene& scene);
	void ClearHistory();

	// 操作の前後を比べて、変わったものを全部履歴に積む（あらゆる操作を「戻る」の対象にする）。
	//
	// 以前は操作ごとに RecordModify などを呼んで記録していたが、呼び忘れた操作
	//（インスペクターの数値、エリア、落下の線、ゲージの位置など）は戻せなかった。
	// いまは「マウスやキーを離して手が空いた瞬間」に、前回の状態と比べて差を記録する
	void UpdateEditHistory(Scene& scene);
	void CaptureBaseline(Scene& scene);
	void CommitEdits(Scene& scene);

private:
	bool isVisible = false;
	bool isPaused = false;

	bool stepRequested = false;

	Scene* lastScene = nullptr;
	GameObject* selectedObject = nullptr;

	// 範囲選択で 2 つ以上選んでいるときの中身。
	// このときは selectedObject を nullptr にする（取っ手やインスペクターは 1 つ向けの作りのため）
	std::vector<GameObject*> selectedObjects;

	// 囲む四角をドラッグしている最中か。始点はワールド座標で持つ（ドラッグ中に右ドラッグで画面を動かしても崩れない）
	bool isMarqueeDragging = false;
	DirectX::XMFLOAT2 marqueeStartWorld = {};
	DirectX::XMFLOAT2 marqueeStartScreen = {};

	// 四角を引かずにクリックだけで離したときに選ぶもの（背景など）
	GameObject* marqueeClickTarget = nullptr;

	// まとめて動かしている最中か。つかんだものを基準にマス目へ合わせ、ほかは同じだけずらす
	bool isGroupDragging = false;
	GameObject* groupDragAnchor = nullptr;
	DirectX::XMFLOAT2 groupDragOffset = {};
	std::vector<DirectX::XMFLOAT3> groupDragStartPositions;

	bool isDragging = false;
	DirectX::XMFLOAT2 objDragOffset = {};
	ObjectSnapshot dragStartSnapshot;

	std::string saveMessage;
	bool saveValid = true;

	Mode mode = Mode::PLAY;
	std::string playModeStartScene;

	bool isPanning = false;

	// グリッド：1マスのサイズ（後で調整できるように変数にしておく）
	float gridSize = 64.f;
	bool isGridEnabled = true;

	// 当たり判定の枠を表示するか
	bool showColliders = true;

	// 見た目２：プレイヤーを選んでいるとき、丸まったときの当たり判定を重ねて出すか
	bool showRollCollider = true;

	// 編集モード中の表示倍率。大きいほど広く映る
	float editorViewRange = 1.f;

	// 矩形ツールで配置するプレハブ（ドラッグした範囲に 1 つだけ生成してスケールを合わせる）
	std::vector<std::string> rectPrefabNames = { "platform", "one_way_platform", "breakable_wall" };
	std::string rectPrefab;
	bool isRectDragging = false;

	// 範囲消しゴム。ドラッグした中のものをまとめて消す
	bool isRectEraser = false;

	DirectX::XMFLOAT2 rectDragStart = {};

	// エリア：ドラッグでカメラの範囲を作る
	bool isAreaToolActive = false;
	bool isAreaDragging = false;
	DirectX::XMFLOAT2 areaDragStart = {};

	// 枠の線をつかんで区画ごと動かしている最中か
	bool isAreaMoving = false;

	// つかんだ場所が、区画の左下からどれだけ離れているか
	DirectX::XMFLOAT2 areaMoveGrab = {};

	// Ctrl+C で覚えたもの。エリアとオブジェクトのどちらか一方だけ持つ
	bool hasAreaClipboard = false;
	StageAreas::Area areaClipboard;

	bool hasObjectClipboard = false;
	ObjectSnapshot objectClipboard;

	// 範囲選択したものの複製。貼るときは、まとまりの真ん中をマウスの位置に合わせる
	bool hasGroupClipboard = false;
	std::vector<ObjectSnapshot> groupClipboard;
	DirectX::XMFLOAT2 groupClipboardCenter = {};
	int selectedArea = -1;
	bool showAreas = true;
	bool showCameraView = true;

	// ------------------------------------------------ 前回のプレイの軌跡
	// プレイ中のプレイヤーの姿を一定間隔で記録し、編集モードで半透明に並べる。
	// 「このジャンプはどこまで届いたか」をステージを直しながら確かめるため
	struct TrailSample
	{
		DirectX::XMFLOAT2 position = {};
		DirectX::XMFLOAT2 size = {};

		// そのときのコマ（UV）と絵。
		// 絵は TextureCache が起動中ずっと持っているので（Clear は呼ばれない）、
		// シーンを作り直しても見た目を切り替えても、この指す先は消えない。
		// ComPtr にしないのは、このヘッダーに d3d11.h を入れると
		// windows.h の min/max マクロが std::min などを壊すため
		DirectX::XMFLOAT2 uvOffset = {};
		DirectX::XMFLOAT2 uvScale = { 1.f, 1.f };
		ID3D11ShaderResourceView* texture = nullptr;
		bool flipX = false;

		// 復帰・ワープで飛んだところ。ここで線を切る
		bool startsNewStroke = false;
	};

	// 最初からダッシュを使えるか（PlayerController::dashUnlockedAtStart）のチェック
	void DrawDashUnlockSetting();

	void RecordPlayTrail(SceneManager& sceneManager);
	void DrawPlayTrail(const Camera2D& camera);

	std::vector<TrailSample> playTrail;
	float playTrailTimer = 0.f;
	bool showPlayTrail = true;
	bool showHiddenBlocks = true;

	// つかんでいるコライダーの取っ手（-1 = つかんでいない）
	int colliderHandle = -1;
	bool isColliderResizing = false;

	// つかんでいるエリアの取っ手（-1 = つかんでいない）
	int areaHandle = -1;
	bool isAreaResizing = false;
	bool showAreaWindow = true;

	// 物理のデバッグ表示（普段は出さない）
	bool showDebugWindow = false;

	// スタミナゲージをつかんで動かしている最中か
	bool isHudDragging = false;

	// つかんだ場所が、ゲージの左上からどれだけ離れているか（論理ピクセル）
	DirectX::XMFLOAT2 hudDragGrab = {};

	// ゲージの右下の取っ手をつかんで、大きさを変えている最中か
	bool isHudResizing = false;

	// つかんだときの倍率と幅。マウスが動いた幅の比で倍率を決める
	float hudResizeStartScale = 1.f;
	float hudResizeStartWidth = 1.f;

	// オブジェクトの大きさを取っ手で変えている最中か
	bool isObjectResizing = false;

	// つかんでいる取っ手（0〜7、ColliderHandlePos と同じ並び）
	int objectHandle = -1;

	// 大きさを変え始める前の状態。離したときに 1 回だけ履歴へ積む
	ObjectSnapshot objectResizeStart;

	// 編集モードに入った直後にプレイヤーを選ぶ
	bool selectPlayerOnNextDraw = true;

	// ブラシ：選んだものを置き続ける（消しゴムを含む）
	std::string brushPrefab;
	bool isEraser = false;
	bool hasPaintedCell = false;
	DirectX::XMFLOAT2 paintedCell = {};

	// Undo/Redo
	std::vector<HistoryEntry> undoHistory;
	std::vector<HistoryEntry> redoHistory;
	// 範囲消しゴムで一度に数百個消えることがあるので、
	// その塊がまるごと入るだけの数を持っておく
	size_t historyLimit = 1000;

	// まとめている最中の番号（0 ならまとめていない）
	std::uint64_t historyGroup = 0;
	std::uint64_t nextHistoryGroup = 1;
	ObjectSnapshot inspectorEditStart;

	// 前回記録したときの状態（配置オブジェクトの ID → 状態、ステージ全体）
	std::unordered_map<std::uint64_t, ObjectSnapshot> baselineObjects;
	std::string baselineStage;
	bool hasBaseline = false;

	// 前のフレームで操作の途中だったか（ドラッグ中・入力中など）
	bool wasEditBusy = false;

	// RecordModify などが呼ばれた：次に手が空いたら必ず比べる
	bool historyDirty = false;
};