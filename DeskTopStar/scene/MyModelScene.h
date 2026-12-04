#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <string>
#include "../system/SceneClassFactory.h"
#include "../system/IScene.h"
#include "../system/C3DShape.h"
#include "../system/Camera.h"
#include "../system/CGmdlMesh.h"
#include "../system/CGmdlMeshRenderer.h"
#include "../system/CGmdlSkeleton.h"
#include "../system/CEnvironmentCube.h"
#include "../system/commontypes.h"

class MymodelScene : public IScene
{
public:
	explicit MymodelScene();
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	void init() override;
	void dispose() override;
	void debugui() override;						// Debug の ImGui のパネル（下の 3 つを描く）
	void resume() override;							// 隠れていた後にまた表示されるとき（光源を送り直す）

	void DebugFreeCamera();							// フリーカメラ（初回は左下）
	void DebugModel();								// モデル読み込み・情報（初回は左上）
	void DebugMaterial();							// マテリアル編集（初回は右側）
	void DebugJoint();								// 関節表示用（現在は未使用。必要なら debugui() に足す）

	Camera* getcamera() { return &m_camera; }

private:
	/// .gmdl を読み直す。失敗しても直前のモデルは表示したまま。
	bool LoadModel(const std::string& path);

	/// 読み込んだモデルの AABB からカメラ距離と表示スケールを決める。
	void FitToModel();

	/// 現在の設定からワールド行列を作る。
	Matrix4x4 BuildWorldMatrix() const;

	/// 関節ツリーを 1 ノードぶん描く（子を再帰的にたどる）。
	void DrawJointTreeNode(int nodeIndex);

	/// 編集した PBR マテリアルを、読み込み中の .gmdl（PBRM チャンク）へ書き戻す。
	bool SavePbrMaterials();

	/// ImGui の平行光源設定を Renderer（b4 の LightBuffer）へ送る。
	void ApplyLight();

	/// フリーカメラの設定値（m_freeCam）からカメラの位置・注視点・上方向を計算して m_camera へ反映する。
	/// Debug では ImGui のパネルで値を変え、Release でも同じ値でカメラを置く。
	void ApplyFreeCamera();

	// ---- フリーカメラの設定値（Debug では ImGui から触る）--------------------
	struct FreeCameraState {
		float	elevation = -PI / 2.0f;				// 仰角
		float	azimuth   = PI / 2.0f;				// 方位角
		float	radius    = 500.0f;					// 注視点からの距離
		Vector3	lookat    = { 0.0f, 0.0f, 0.0f };	// 注視点
	};
	FreeCameraState m_freeCam;

	Camera m_camera;									// 固定カメラ
	std::array<std::unique_ptr<Segment>,3> m_segments;	// ワールド軸表示用線分

	std::unique_ptr<CGmdlMesh>			m_mesh;			// .gmdl から読んだメッシュ
	std::unique_ptr<CGmdlMeshRenderer>	m_renderer;		// その描画用
	CGmdlSkeleton						m_skeleton;		// ノード階層＝関節（表示とポーズ）

	// ---- 表示設定（ImGui から触る） ----------------------------------------
	std::string m_modelPath;						// 現在読んでいる .gmdl
	std::string m_loadError;						// 直近の読み込みエラー

	Vector3 m_position{ 0.0f, 0.0f, 0.0f };			// 表示位置
	Vector3 m_rotation{ 0.0f, 0.0f, 0.0f };			// 表示回転（ラジアン）
	float	m_scale = 1.0f;							// 表示スケール

	bool	m_showAxis     = true;					// ワールド軸を描くか
	bool	m_wireframe    = false;					// ワイヤーフレーム表示
	bool	m_disableCulling = true;				// 裏面も描く（片面モデル対策）
	bool	m_showMesh     = true;					// メッシュを描くか（骨だけ見たいとき用）
	int		m_visibleSubset = -1;					// -1 で全サブセット

	// ---- PBR ----------------------------------------------------------------
	bool	m_usePbr = false;						// PBR シェーダで描くか
	int		m_pbrMaterialIndex = 0;					// ImGui で編集中のマテリアル
	CEnvironmentCube m_env;							// PBR パス用のカメラ・露出（b7/b9）

	// ---- 平行光源（1 本。ImGui から方向などを変えて Renderer へ送る）--------
	Vector3	m_lightDirection{ 0.5f, -1.0f, 0.8f };	// 光が進む方向（Renderer::Init の既定値と同じ）
	Color	m_lightColor{ 1.0f, 1.0f, 1.0f, 1.0f };	// 光の色
	float	m_lightIntensity = 1.5f;				// 光の強さ（Diffuse に掛ける）
	float	m_lightAmbient   = 0.2f;				// 一定アンビエントの明るさ
	bool	m_lightEnable    = true;

	std::string m_pbrSaveMessage;					// 直近の保存結果（ImGui 表示用）
	bool		m_pbrSaveOk = true;					// 保存が成功したか（表示色用）

	CGmdlSkeleton::DrawOptions m_jointDraw;			// 関節の表示設定

	// ---- 読み込んだモデルの情報（ImGui 表示用） ----------------------------
	Vector3 m_boundsMin{};
	Vector3 m_boundsMax{};
};

REGISTER_CLASS(MymodelScene)
