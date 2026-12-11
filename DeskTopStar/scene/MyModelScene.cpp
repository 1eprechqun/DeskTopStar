#include	<algorithm>
#include	<cmath>
#include	<array>
#include	<cstdint>
#include	<limits>
#include	<memory>
#include	<utility>
#include	<d3d11.h>
#include	<string>
#include	<vector>
#include	<filesystem>

#include	"MyModelScene.h"
#include	"../system/Cwindow.h"
#include	"../system/renderer.h"
#include	"../system/CShader.h"
#include	"../system/MeshManager.h"
#include	"../system/C3DShape.h"
#include	"../system/commontypes.h"
#include	"../system/imgui/imgui.h"
#include	"../system/DebugUI.h"
#include	"../system/DebugConfig.h"
#include	"../system/SphereDrawer.h"
#include	"../system/LineDrawer.h"
#include	"../system/CPolar3D.h"
#include	"../system/CGmdlMesh.h"
#include	"../system/CGmdlMeshRenderer.h"
#include	"../system/CGmdlSkeleton.h"
#include	"../system/gmdl/ModelFormat.h"
#include	"../system/gmdl/ModelBinary.h"
#include	"../system/transform.h"

// ============================================================================
// 無名名前空間 : このファイル内だけで使う定数とヘルパ
// ============================================================================
namespace {

	// ワールド軸の表示色（X=赤, Y=緑, Z=シアン）
	const Color WORLD_AXIS_COLORS[3] = {
		Color(1, 0, 0, 1),
		Color(0, 1, 0, 1),
		Color(0, 1, 1, 1),
	};

	// ImGui のコンボから選べるモデル。assets/model 以下の .gmdl を並べてある。
	//
	// 【注意】日本語を含むパスは必ず u8"..." で書くこと。
	//   日本語版 Windows の MSVC は、ふつうの "..." を Shift-JIS（CP932）に変換して
	//   埋め込む（ソースが UTF-8 でも）。ImGui も CGmdlMesh::Load（Utf8ToPath）も
	//   UTF-8 前提なので、Shift-JIS のままだと
	//     ・ImGui のコンボで文字化けする
	//     ・ファイルが見つからず読み込みエラーになる
	//   u8"..." ならコンパイラ設定に関係なく必ず UTF-8 のバイト列になる。
	const char8_t* const MODEL_PRESETS_U8[] = {
		u8"assets/model/akai/akaiPBR.gmdl",
		u8"assets/model/man/manPBR.gmdl",
		u8"assets/model/woman/womanPBR.gmdl",
		u8"assets/model/blue/bluePBR.gmdl",
		u8"assets/model/glinco/glincoPBR.gmdl",
		u8"assets/model/hal/halPBR.gmdl",
		u8"assets/model/hal/halchan1PBR.gmdl",
		u8"assets/model/hal/halchan2PBR.gmdl",
		u8"assets/model/hal/04/StagePBR.gmdl",
		u8"assets/model/jack1/jack1PBR.gmdl",
		u8"assets/model/jack1/JACK式ポプ子1.1PBR.gmdl",
		u8"assets/model/jack1/JACK式ポプ子1.1_ボーン構造verPBR.gmdl",
		u8"assets/model/jack1/JACK式ポプ子_冬服1.1_ボーン構造verPBR.gmdl",
		u8"assets/model/jack2/jack2PBR.gmdl",
		u8"assets/model/jack2/JACK式ピピ美1.0PBR.gmdl",
		u8"assets/model/jack2/JACK式ピピ美1.0_ボーン構造verPBR.gmdl",
		u8"assets/model/jack2/JACK式ピピ美_冬服1.0_ボーン構造verPBR.gmdl",
		u8"assets/model/StarDestroyer/StarDestroyerPBR.gmdl",
		u8"assets/model/TIE-Fighter/TIE_FighterPBR.gmdl",
		u8"assets/model/X-Wing/X-WingPBR.gmdl",
		u8"assets/model/ISS_lowpory/ISS_low2_1024PBR.gmdl",
		u8"assets/model/rocket/Blue+RocketPBR.gmdl",
		u8"assets/model/tree/lowpolytree02PBR.gmdl"
	};
	constexpr int MODEL_PRESET_COUNT = static_cast<int>(std::size(MODEL_PRESETS_U8));

	// C++20 の u8"..." は const char8_t* 型なので、ImGui / LoadModel が受け取る
	// const char*（中身は UTF-8）に詰め替えたテーブルを用意しておく。
	const std::array<const char*, MODEL_PRESET_COUNT> MODEL_PRESETS = [] {
		std::array<const char*, MODEL_PRESET_COUNT> table{};
		for (int i = 0; i < MODEL_PRESET_COUNT; ++i) {
			table[i] = reinterpret_cast<const char*>(MODEL_PRESETS_U8[i]);
		}
		return table;
	}();

	constexpr const char* SHADER_KEY     = "Shader3D";
	constexpr const char* SHADER_KEY_PBR = "Shader3D_PBR";

	//--------------------------------------------------------------------------
	// パネル（ImGui のウィンドウ）を開く。必ず ImGui::End() とペアで使うこと。
	// 位置と大きさは初回だけ指定し、あとは自由に移動・リサイズ・ドッキングできる。
	// ウィンドウの外へ出すこともできる（マルチビューポート）。
	// 2 回目以降の起動では、imgui.ini に保存された位置と大きさが使われる。
	//--------------------------------------------------------------------------
	void BeginPanelWindow(const char* title, float x, float y, float w, float h)
	{
		const ImGuiViewport* vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + x, vp->WorkPos.y + y), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_FirstUseEver);
		ImGui::Begin(title);
	}



} // namespace

MymodelScene::MymodelScene()
{}

void MymodelScene::init()
{
	// カメラ(3D)の初期化
	m_camera.Init();
	m_camera.SetPosition(Vector3(0, 50, -300));
	m_camera.SetLookat(Vector3(0, 0, 0));
	m_camera.SetUP(Vector3(0, 1, 0));

	// ワールド軸表示用線分の初期化（X, Y, Z）
	m_segments[0] = std::make_unique<Segment>(Vector3(0, 0, 0), Vector3(100, 0, 0));
	m_segments[1] = std::make_unique<Segment>(Vector3(0, 0, 0), Vector3(0, 100, 0));
	m_segments[2] = std::make_unique<Segment>(Vector3(0, 0, 0), Vector3(0, 0, 100));

	// 関節描画の初期化
	//   球 = 関節、線 = 骨。どちらも専用のシェーダを持つので、
	//   このシーンで使う前に必ず初期化しておく。
	SphereDrawerInit();
	LineDrawerInit();

	// シェーダを生成して登録
	if (!ShaderManager::Contains(SHADER_KEY)) {
		auto shader = std::make_unique<CShader>();
		shader->Create(
			"shader/vertexLightingVS.hlsl",		// 頂点シェーダー
			"shader/vertexLightingPS.hlsl"		// ピクセルシェーダー
		);
		ShaderManager::Register<CShader>(SHADER_KEY, std::move(shader));
	}

	// PBR 用シェーダ（頂点ではライティングせず、ピクセル側で Cook-Torrance。
	// 直接光のみの授業用簡略版。IBL・環境マップ・法線マップは使わない）
	if (!ShaderManager::Contains(SHADER_KEY_PBR)) {
		auto shader = std::make_unique<CShader>();
		shader->Create(
			"shader/pbrVS.hlsl",				// 頂点シェーダー（ワールド座標と法線を渡すだけ）
			"shader/pbrPS.hlsl"					// ピクセルシェーダー（Cook-Torrance 直接光のみ）
		);
		ShaderManager::Register<CShader>(SHADER_KEY_PBR, std::move(shader));
	}

	// PBR パス用のカメラ・露出（b7/b9 の定数バッファ）を生成
	m_env.Init();

	// 平行光源を ImGui の初期値で Renderer（b4）と同期させておく
	ApplyLight();

	// 最初のモデルを読み込む
	LoadModel(MODEL_PRESETS[0]);
}

//------------------------------------------------------------------------------
// .gmdl の読み込み
//------------------------------------------------------------------------------
bool MymodelScene::LoadModel(const std::string& path)
{
	auto mesh = std::make_unique<CGmdlMesh>();

	// テクスチャディレクトリを省略すると .gmdl と同じ階層を探す。
	// コンバータはテクスチャ名を元ファイルからの相対パスで保存しているので、
	// モデルとテクスチャが同じフォルダにある限りこれで解決できる。
	if (!mesh->Load(path)) {
		m_loadError = mesh->GetLastError();
		return false;								// 直前のモデルはそのまま残す
	}

	auto renderer = std::make_unique<CGmdlMeshRenderer>();
	renderer->Init(*mesh);

	m_mesh      = std::move(mesh);
	m_renderer  = std::move(renderer);
	m_modelPath = path;
	m_loadError.clear();
	m_pbrSaveMessage.clear();
	m_visibleSubset = -1;
	m_renderer->SetVisibleSubset(m_visibleSubset);

	// ノード階層から関節を組み立てる（バインドポーズで初期化される）
	m_skeleton.Build(m_mesh->GetModel());
	m_jointDraw.selected = CGmdlSkeleton::kNoSelection;

	FitToModel();
	return true;
}

//------------------------------------------------------------------------------
// AABB からカメラ距離と表示スケールを決める
//------------------------------------------------------------------------------
void MymodelScene::FitToModel()
{
	const std::vector<VERTEX_3D>& vertices = m_mesh->GetVertices();
	if (vertices.empty()) {
		return;
	}

	constexpr float kBig = std::numeric_limits<float>::max();
	m_boundsMin = Vector3(kBig, kBig, kBig);
	m_boundsMax = Vector3(-kBig, -kBig, -kBig);

	for (const VERTEX_3D& v : vertices) {
		m_boundsMin = Vector3(std::min(m_boundsMin.x, v.Position.x),
							  std::min(m_boundsMin.y, v.Position.y),
							  std::min(m_boundsMin.z, v.Position.z));
		m_boundsMax = Vector3(std::max(m_boundsMax.x, v.Position.x),
							  std::max(m_boundsMax.y, v.Position.y),
							  std::max(m_boundsMax.z, v.Position.z));
	}

	const Vector3 size   = m_boundsMax - m_boundsMin;
	const Vector3 center = (m_boundsMax + m_boundsMin) * 0.5f;
	const float   extent = std::max({ size.x, size.y, size.z });

	// モデルの単位はソースによって桁が違う（obj は 1、x は 100、pmx は 20 など）。
	// おおよそ 100 単位の高さに収まるよう自動でスケールを決めておく。
	m_scale    = (extent > 1e-6f) ? (100.0f / extent) : 1.0f;
	m_position = -center * m_scale;					// 原点に中心を持ってくる
	m_rotation = Vector3(0.0f, 0.0f, 0.0f);

	// カメラも収まる位置へ
	m_camera.SetLookat(Vector3(0, 0, 0));
	m_camera.SetPosition(Vector3(0.0f, 60.0f, -220.0f));
	m_camera.SetUP(Vector3(0, 1, 0));

	// 関節の球はワールド単位で描く。モデルは上で約 100 単位に正規化されるので、
	// その 1.5% くらいが「小さすぎず、骨を隠しすぎない」ちょうどよい大きさ。
	m_jointDraw.jointRadius = 1.5f;
	m_jointDraw.axisLength  = 8.0f;
}

//------------------------------------------------------------------------------
Matrix4x4 MymodelScene::BuildWorldMatrix() const
{
	SRT srt{};
	srt.scale = Vector3(m_scale, m_scale, m_scale);
	srt.rot = m_rotation;
	srt.pos = m_position;

	return srt.GetMatrix();
}

//------------------------------------------------------------------------------
void MymodelScene::update(uint64_t deltatime)
{
}

//------------------------------------------------------------------------------
void MymodelScene::draw(uint64_t deltatime)
{
	// カメラ位置はフリーカメラの設定値から決める（Debug / Release 共通）
	ApplyFreeCamera();
	m_camera.Draw();

	// ワールド軸（原点・黒）。デバッグ用の描画なので Release では描かない
	if (USE_DEBUG_UI && m_showAxis) {
		const Matrix4x4 identity = Matrix4x4::Identity;
		for (std::size_t i = 0; i < m_segments.size(); ++i) {
			m_segments[i]->SetWidth(2);
			m_segments[i]->Draw(identity, WORLD_AXIS_COLORS[i]);
		}
	}

	if (!m_renderer) {
		return;
	}

	const Matrix4x4 world = BuildWorldMatrix();

	// ---- メッシュ ----------------------------------------------------------
	if (m_showMesh) {
		// 描画ステート
		Renderer::DisableCulling(m_disableCulling);
		Renderer::SetFillMode(m_wireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID);

		// シェーダとワールド行列
		if (CShader* shader = ShaderManager::Get<CShader>(m_usePbr ? SHADER_KEY_PBR : SHADER_KEY)) {
			shader->SetGPU();
		}

		Matrix4x4 worldForGPU = world;
		Renderer::SetWorldMatrix(&worldForGPU);

		if (m_usePbr) {
			// PBR パス: カメラ（b7）と露出（b9）を更新して GPU へ張ってから描く
			m_env.Update(m_camera);
			m_env.Bind();
			m_renderer->DrawPbr();
		} else {
			m_renderer->Draw();
		}

		// 他のシーンや線分描画に影響しないよう既定へ戻しておく
		Renderer::SetFillMode(D3D11_FILL_SOLID);
		Renderer::DisableCulling(false);
	}

	// ---- 関節 --------------------------------------------------------------
	// 関節パネルのカットに合わせて表示も止めてある。戻すときはコメントを外し、
	// debugui() に DebugJoint() を足すこと。
	// m_skeleton.Draw(world, m_jointDraw);
}

//------------------------------------------------------------------------------
void MymodelScene::dispose()
{}

//------------------------------------------------------------------------------
// Debug の ImGui のパネル（ウィンドウの中身として表示中のときだけ呼ばれる）
//   各パネルは初回だけ次の位置に置き、あとは自由に動かせる。
//   左上: モデル読み込み / 左下: フリーカメラ / 右: マテリアル編集
//   （関節パネルは使いづらいためカット。戻すなら DebugJoint() を足す）
//------------------------------------------------------------------------------
void MymodelScene::debugui()
{
	DebugModel();
	DebugFreeCamera();
	DebugMaterial();
}

//------------------------------------------------------------------------------
// 隠れていた後にまた表示されるとき
//   光源は Renderer が全体で 1 つだけ持つので、隠れている間に他の中身が
//   変えていてもよいように、自分の設定を送り直す
//------------------------------------------------------------------------------
void MymodelScene::resume()
{
	ApplyLight();
}

//------------------------------------------------------------------------------
// モデル操作パネル
//------------------------------------------------------------------------------
void MymodelScene::DebugModel()
{
	// 初回は画面左上に置く。下のフリーカメラパネルとの間に 10px の隙間を空ける。
	const float H = static_cast<float>(Application::GetHeight());
	BeginPanelWindow("Model Load", 10.0f, 10.0f, 400.0f, H - 250.0f);

	// ---- モデル選択 --------------------------------------------------------
	static int selected = 0;
	if (ImGui::Combo("Preset", &selected, MODEL_PRESETS.data(), MODEL_PRESET_COUNT)) {
		LoadModel(MODEL_PRESETS[selected]);
	}
	if (ImGui::Button("Reload")) {
		LoadModel(m_modelPath);
	}

	if (!m_loadError.empty()) {
		ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "load error:");
		ImGui::TextWrapped("%s", m_loadError.c_str());
	}

	// ---- 読み込んだ内容 ----------------------------------------------------
	if (m_mesh) {
		const gm31::model::Model& model = m_mesh->GetModel();

		ImGui::SeparatorText("Model info");
		ImGui::Text("file      : %s", m_modelPath.c_str());
		ImGui::Text("vertices  : %d", static_cast<int>(m_mesh->GetVertices().size()));
		ImGui::Text("triangles : %d", static_cast<int>(m_mesh->GetIndices().size() / 3));
		ImGui::Text("subsets   : %d", static_cast<int>(m_mesh->GetSubsets().size()));
		ImGui::Text("materials : %d", static_cast<int>(m_mesh->GetMaterials().size()));
		ImGui::Text("nodes     : %d", static_cast<int>(model.nodes.size()));
		ImGui::Text("bones     : %d", static_cast<int>(model.bones.size()));
		ImGui::Text("animations: %d", static_cast<int>(model.animations.size()));
		ImGui::Text("bounds min: %.2f %.2f %.2f", m_boundsMin.x, m_boundsMin.y, m_boundsMin.z);
		ImGui::Text("bounds max: %.2f %.2f %.2f", m_boundsMax.x, m_boundsMax.y, m_boundsMax.z);

		// ---- サブセット一覧 ------------------------------------------------
		ImGui::SeparatorText("Subsets");
		if (ImGui::SliderInt("Show only", &m_visibleSubset, -1,
							 static_cast<int>(m_mesh->GetSubsets().size()) - 1)) {
			if (m_renderer) {
				m_renderer->SetVisibleSubset(m_visibleSubset);
			}
		}
		ImGui::SameLine();
		ImGui::TextDisabled("(-1 = all)");

		if (ImGui::TreeNode("subset list")) {
			const std::vector<SUBSET>&      subsets  = m_mesh->GetSubsets();
			const std::vector<std::string>& texnames = m_mesh->GetDiffuseTextureNames();
			for (std::size_t i = 0; i < subsets.size(); ++i) {
				const SUBSET& s = subsets[i];

				const char*   tex = (s.MaterialIdx < texnames.size() && !texnames[s.MaterialIdx].empty())
					? texnames[s.MaterialIdx].c_str()
					 : "(none)";

				ImGui::Text("[%2d] tris=%-6u mtrl=%-2u %-20s tex=%s",
							static_cast<int>(i), s.IndexNum / 3, s.MaterialIdx,
							s.MtrlName.c_str(), tex);
			}
			ImGui::TreePop();
		}
	}

	// ---- 表示設定 ----------------------------------------------------------
	ImGui::SeparatorText("Transform");
	ImGui::DragFloat("Scale", &m_scale, 0.001f, 0.0001f, 100.0f, "%.4f");
	ImGui::DragFloat3("Position", &m_position.x, 1.0f, -1000.0f, 1000.0f);
	ImGui::SliderAngle("Rotate X", &m_rotation.x);
	ImGui::SliderAngle("Rotate Y", &m_rotation.y);
	ImGui::SliderAngle("Rotate Z", &m_rotation.z);
	if (ImGui::Button("Fit to model")) {
		if (m_mesh) FitToModel();
	}

	ImGui::SeparatorText("Render");
	ImGui::Checkbox("World axis", &m_showAxis);
	ImGui::Checkbox("Mesh", &m_showMesh);
	ImGui::Checkbox("Wireframe", &m_wireframe);
	ImGui::Checkbox("Disable culling", &m_disableCulling);

	ImGui::End();
}

//------------------------------------------------------------------------------
// マテリアル編集パネル（初回は画面右に置く）
//
//  マテリアル単位で PBR パラメータを修正し、.gmdl へ保存できる。
//------------------------------------------------------------------------------
void MymodelScene::DebugMaterial()
{
	const float W = static_cast<float>(Application::GetWidth());
	const float H = static_cast<float>(Application::GetHeight());
	BeginPanelWindow("Material (PBR)", W - 370.0f, 10.0f, 360.0f, H - 20.0f);

	ImGui::Checkbox("Use PBR shader", &m_usePbr);
	if (m_renderer) {
		ImGui::SameLine();
		ImGui::TextDisabled(m_renderer->HasPbrData()
							? "(PBRM chunk: yes)"
							: "(PBRM chunk: no -> approximated)");
	}

	// ---- 平行光源（1 本。方向を変えられる）-----------------------------------
	// ここで変えた値は Renderer の LightBuffer（b4）へ送られるので、
	// PBR シェーダにも従来の頂点ライティングにも同じ光が当たる。
	ImGui::SeparatorText("Directional Light");
	bool lightChanged = false;
	lightChanged |= ImGui::Checkbox("Light enable", &m_lightEnable);
	lightChanged |= ImGui::SliderFloat3("Direction", &m_lightDirection.x, -1.0f, 1.0f);
	ImGui::TextDisabled("(direction the light travels; normalized on apply)");
	lightChanged |= ImGui::ColorEdit3("Light color", &m_lightColor.x);
	lightChanged |= ImGui::SliderFloat("Intensity", &m_lightIntensity, 0.0f, 5.0f);
	lightChanged |= ImGui::SliderFloat("Ambient", &m_lightAmbient, 0.0f, 1.0f);
	if (lightChanged) {
		ApplyLight();
	}

	{
		// ---- 表示（露出。トーンマップの前に掛ける）----------------------------
		CEnvironmentCube::Settings& env = m_env.EditSettings();
		ImGui::SeparatorText("Display");
		ImGui::SliderFloat("Exposure [EV]", &env.exposure, -4.0f, 4.0f);

		// ---- マテリアル単位の編集（CPbrMaterial::Params をそのままいじる）----
		ImGui::SeparatorText("Materials");
		if (m_renderer && m_renderer->GetPbrMaterialCount() > 0) {
			const int count = m_renderer->GetPbrMaterialCount();
			m_pbrMaterialIndex = std::clamp(m_pbrMaterialIndex, 0, count - 1);

			// マテリアルは「[番号] 名前」で選ぶ。名前は .gmdl の MTRL チャンク由来。
			const gm31::model::Model* gm = m_mesh ? &m_mesh->GetModel() : nullptr;
			const auto materialLabel = [gm](int index) -> std::string {
				std::string name;
				if (gm != nullptr && index >= 0
					&& index < static_cast<int>(gm->materials.size())) {
					name = gm->materials[static_cast<std::size_t>(index)].name;
				}
				if (name.empty()) name = "(no name)";
				return "[" + std::to_string(index) + "] " + name;
			};

			if (ImGui::BeginCombo("Edit material", materialLabel(m_pbrMaterialIndex).c_str())) {
				for (int i = 0; i < count; ++i) {
					const bool selected = (i == m_pbrMaterialIndex);
					if (ImGui::Selectable(materialLabel(i).c_str(), selected)) {
						m_pbrMaterialIndex = i;
					}
					if (selected) {
						ImGui::SetItemDefaultFocus();
					}
				}
				ImGui::EndCombo();
			}

			if (CPbrMaterial* pbr = m_renderer->GetPbrMaterial(m_pbrMaterialIndex)) {
				CPbrMaterial::Params& p = pbr->EditParams();

				ImGui::ColorEdit3("Albedo", &p.albedo.x);
				ImGui::SliderFloat("Metallic", &p.metallic, 0.0f, 1.0f);
				ImGui::SliderFloat("Roughness", &p.roughness, 0.0f, 1.0f);
				ImGui::SliderFloat("AO", &p.ao, 0.0f, 1.0f);

				ImGui::Checkbox("F0 manual", &p.f0Manual);
				if (p.f0Manual) {
					ImGui::ColorEdit3("F0", &p.f0.x);
				} else {
					const DirectX::XMFLOAT3 f0 = CPbrMaterial::AutoF0(p);
					ImGui::TextDisabled("F0 (auto) = %.3f %.3f %.3f", f0.x, f0.y, f0.z);
				}

				ImGui::Checkbox("Use albedo texture", &p.useAlbedoTexture);
				ImGui::SameLine();
				ImGui::Checkbox("Use material color", &p.useMaterialColor);

				// ---- このマテリアルの値を全マテリアルへ ---------------------
				if (ImGui::Button("Apply this material to ALL")) {
					for (int i = 0; i < count; ++i) {
						if (i == m_pbrMaterialIndex) continue;
						if (CPbrMaterial* other = m_renderer->GetPbrMaterial(i)) {
							CPbrMaterial::Params copied = p;
							// 法線マップ設定は描画には使わないが .gmdl へ保存される。
							// マテリアル毎の値を潰さないよう維持する
							copied.useNormalMap = other->GetParams().useNormalMap;
							other->SetParams(copied);
						}
					}
				}
			}

			// ---- 編集結果を .gmdl へ保存 -------------------------------------
			// 読み込み中のファイルの PBRM チャンクを書き換える（形状などは無傷）。
			// PBRM の無い無印 .gmdl に保存すると PBRM が追加され PBR 対応になる。
			ImGui::SeparatorText("Save PBR materials");
			if (ImGui::Button("Save to .gmdl (overwrite)")) {
				SavePbrMaterials();
			}
			ImGui::SameLine();
			ImGui::TextDisabled("Reload discards unsaved edits");
			if (!m_pbrSaveMessage.empty()) {
				ImGui::TextColored(m_pbrSaveOk ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f)
											   : ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
								   "%s", m_pbrSaveMessage.c_str());
			}
		} else {
			ImGui::TextDisabled("no model / no materials.");
		}
	}

	ImGui::End();
}

//------------------------------------------------------------------------------
// 関節パネル
//
//  ・上半分 : 表示設定
//  ・下半分 : ノード階層のツリー ＋ 選択した関節の情報／ポーズ編集
//------------------------------------------------------------------------------
void MymodelScene::DebugJoint()
{
	ImGui::Begin("Joints");

	// ImGui のフォントは ASCII しか持っていないので、UI 文字列は英数字で書く。
	// 日本語はコメントだけにとどめる。
	if (!m_skeleton.IsValid()) {
		ImGui::TextDisabled("this model has no node hierarchy.");
		ImGui::End();
		return;
	}

	const int nodeCount = m_skeleton.GetNodeCount();

	ImGui::Text("nodes : %d   (bones : %d)", nodeCount, m_skeleton.GetBoneCount());
	ImGui::TextDisabled("orange = skinning bone / cyan = other node");

	// ---- バインドポーズ補正 ------------------------------------------------
	// ノード階層と offsetMatrix がずれているモデル（halchan1 / halchan2）が
	// あるので、検出したときだけ内訳を出す。チェックを外すと素のずれが見える。
	if (m_skeleton.HasBindCorrection()) {
		const Vector3 t = m_skeleton.GetBindCorrectionTranslation();
		ImGui::SeparatorText("Bind pose fix");
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f),
						   "node hierarchy was off by %.3f %.3f %.3f", -t.x, -t.y, -t.z);
		ImGui::TextDisabled("%d / %d bones disagreed (IK helpers)",
							m_skeleton.GetBindCorrectionOutlierCount(), m_skeleton.GetBoneCount());

		bool fix = m_skeleton.IsBindCorrectionEnabled();
		if (ImGui::Checkbox("Align skeleton to bind pose", &fix)) {
			m_skeleton.SetBindCorrectionEnabled(fix);
		}
	}

	// ---- 表示設定 ----------------------------------------------------------
	ImGui::SeparatorText("Display");
	ImGui::Checkbox("Joint (sphere)", &m_jointDraw.showJoint);
	ImGui::SameLine();
	ImGui::Checkbox("Bone (line)", &m_jointDraw.showBone);
	ImGui::Checkbox("Local axis", &m_jointDraw.showAxis);
	ImGui::SameLine();
	ImGui::Checkbox("Always on top", &m_jointDraw.alwaysOnTop);
	ImGui::Checkbox("Bone nodes only", &m_jointDraw.boneNodesOnly);

	ImGui::DragFloat("Joint radius", &m_jointDraw.jointRadius, 0.05f, 0.05f, 30.0f, "%.2f");
	ImGui::DragFloat("Axis length",  &m_jointDraw.axisLength,  0.10f, 0.10f, 100.0f, "%.2f");
	ImGui::DragFloat("Bone width",   &m_jointDraw.boneWidth,   0.10f, 0.50f, 20.0f,  "%.2f");

	// ---- 階層ツリー --------------------------------------------------------
	ImGui::SeparatorText("Hierarchy");
	if (ImGui::Button("Clear selection")) {
		m_jointDraw.selected = CGmdlSkeleton::kNoSelection;
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset all pose")) {
		m_skeleton.ResetPose();
	}

	if (ImGui::BeginChild("joint_tree", ImVec2(0.0f, 220.0f), true)) {
		for (int root : m_skeleton.GetRoots()) {
			DrawJointTreeNode(root);
		}
	}
	ImGui::EndChild();

	// ---- 選択した関節 ------------------------------------------------------
	const int sel = m_jointDraw.selected;
	if (sel >= 0 && sel < nodeCount) {
		ImGui::SeparatorText("Selected joint");

		const int parent = m_skeleton.GetNodeParent(sel);
		ImGui::Text("index : %d", sel);
		ImGui::Text("name  : %s", m_skeleton.GetNodeName(sel).c_str());
		ImGui::Text("parent: %s",
					(parent >= 0) ? m_skeleton.GetNodeName(parent).c_str() : "(root)");
		ImGui::Text("bone  : %s", m_skeleton.IsBoneNode(sel) ? "yes" : "no");

		const Vector3 wp = m_skeleton.GetNodeWorldPosition(sel, BuildWorldMatrix());
		ImGui::Text("world : %.2f %.2f %.2f", wp.x, wp.y, wp.z);

		// ---- ポーズ編集 ----------------------------------------------------
		// ここが次の段階（ポーザー）の入口。今は骨と関節だけが動く。
		// メッシュは頂点がバインド空間のままなので、まだ追従しない。
		ImGui::SeparatorText("Pose (delta from bind pose)");
		ImGui::TextDisabled("bones only for now - mesh skinning comes next.");

		bool changed = false;
		Vector3& rot = m_skeleton.JointRotation(sel);
		changed |= ImGui::SliderAngle("Joint rot X", &rot.x);
		changed |= ImGui::SliderAngle("Joint rot Y", &rot.y);
		changed |= ImGui::SliderAngle("Joint rot Z", &rot.z);

		Vector3& offset = m_skeleton.JointTranslation(sel);
		changed |= ImGui::DragFloat3("Joint offset", &offset.x, 0.01f);

		if (ImGui::Button("Reset this joint")) {
			rot    = Vector3(0.0f, 0.0f, 0.0f);
			offset = Vector3(0.0f, 0.0f, 0.0f);
			changed = true;
		}

		// 触ったときだけ再計算する。毎フレーム回す必要は無い。
		if (changed) {
			m_skeleton.Update();
		}
	}

	ImGui::End();
}

//------------------------------------------------------------------------------
// 関節ツリーを 1 ノードぶん描く
//------------------------------------------------------------------------------
void MymodelScene::DrawJointTreeNode(int nodeIndex)
{
	const std::vector<int>& children = m_skeleton.GetChildren(nodeIndex);
	const bool              isBone   = m_skeleton.IsBoneNode(nodeIndex);

	// DefaultOpen は付けない。pmx 系はノードが数百あるので、
	// 全部開いた状態だとツリーが実用にならない。
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow
							 | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (children.empty()) {
		// 葉には三角形を出さない。NoTreePushOnOpen を付けたので TreePop は不要。
		flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
	}
	if (m_jointDraw.selected == nodeIndex) {
		flags |= ImGuiTreeNodeFlags_Selected;
	}

	// スキニングに使われる関節だけ色を変えると、階層のどこが「骨」なのか一目で分かる
	if (isBone) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.72f, 0.30f, 1.0f));
	}

	const bool opened = ImGui::TreeNodeEx(
		reinterpret_cast<void*>(static_cast<std::intptr_t>(nodeIndex)),
		flags,
		"[%d] %s", nodeIndex, m_skeleton.GetNodeName(nodeIndex).c_str());

	if (isBone) {
		ImGui::PopStyleColor();
	}

	if (ImGui::IsItemClicked()) {
		m_jointDraw.selected = nodeIndex;
	}

	if (opened && !children.empty()) {
		for (int child : children) {
			DrawJointTreeNode(child);
		}
		ImGui::TreePop();
	}
}

//------------------------------------------------------------------------------
// ImGui の平行光源設定を Renderer（b4 の LightBuffer）へ送る
//
//  Direction は「光が進む」方向。シェーダ側では L = -Direction（光が来る方向）
//  として使われる。ゼロベクトルで渡すと NaN になるので正規化前に弾く。
//------------------------------------------------------------------------------
void MymodelScene::ApplyLight()
{
	Vector3 dir = m_lightDirection;
	const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
	if (len < 1e-4f) {
		dir = Vector3(0.0f, -1.0f, 0.0f);	// 全部 0 にされたら真下向きの光にしておく
	} else {
		dir = Vector3(dir.x / len, dir.y / len, dir.z / len);
	}

	LIGHT light{};
	light.Enable    = m_lightEnable ? TRUE : FALSE;
	light.Direction = Vector4(dir.x, dir.y, dir.z, 0.0f);
	light.Diffuse   = Color(m_lightColor.x * m_lightIntensity,
							m_lightColor.y * m_lightIntensity,
							m_lightColor.z * m_lightIntensity, 1.0f);
	light.Ambient   = Color(m_lightAmbient, m_lightAmbient, m_lightAmbient, 1.0f);

	Renderer::SetLight(light);
}

//------------------------------------------------------------------------------
// 編集した PBR マテリアルを .gmdl（PBRM チャンク）へ書き戻す
//
//  描画用に持っている Model は読み込み時に頂点・インデックスを捨てているので、
//  ファイルを読み直して pbrMaterials だけ差し替える。形状・ボーン・
//  アニメーション・テクスチャ参照には一切触らない。
//  PBRM チャンクを持たない無印 .gmdl へ保存した場合は PBRM が追加されて
//  PBR 対応ファイルになる（チャンク方式なので既存のローダーでもそのまま読める）。
//------------------------------------------------------------------------------
bool MymodelScene::SavePbrMaterials()
{
	const auto fail = [this](const std::string& message) {
		m_pbrSaveOk      = false;
		m_pbrSaveMessage = message;
		return false;
	};

	if (!m_renderer || m_modelPath.empty()) {
		return fail("no model loaded");
	}

	// UTF-8 の std::string から fs::path を作る（CGmdlMesh::Load と同じ理由。
	// 直接渡すと Windows では ANSI 扱いになり日本語パスで開けない）。
	const std::filesystem::path path(
		std::u8string(reinterpret_cast<const char8_t*>(m_modelPath.data()), m_modelPath.size()));

	gm31::model::Model model;
	std::string        error;
	if (!gm31::model::ReadFromFile(model, path, &error)) {
		return fail("read error: " + error);
	}

	if (model.materials.empty()) {
		return fail("this .gmdl has no materials");
	}
	if (static_cast<int>(model.materials.size()) != m_renderer->GetPbrMaterialCount()) {
		return fail("material count mismatch (file was changed after load?)");
	}

	// 編集中の値（b8 へ送っているのと同じ Params）を PBRM チャンクへ詰め替える
	model.pbrMaterials.resize(model.materials.size());
	for (std::size_t i = 0; i < model.pbrMaterials.size(); ++i) {
		const CPbrMaterial* pbr = m_renderer->GetPbrMaterial(static_cast<int>(i));
		if (pbr == nullptr) {
			continue;
		}
		const CPbrMaterial::Params& p = pbr->GetParams();

		gm31::model::PbrMaterial& dst = model.pbrMaterials[i];
		dst.albedo           = { p.albedo.x, p.albedo.y, p.albedo.z };
		dst.metallic         = p.metallic;
		dst.roughness        = p.roughness;
		dst.ao               = p.ao;
		dst.f0               = { p.f0.x, p.f0.y, p.f0.z };
		dst.f0Manual         = p.f0Manual;
		dst.normalStrength   = p.normalStrength;
		dst.useNormalMap     = p.useNormalMap;
		dst.flipGreenChannel = p.flipGreenChannel;
		dst.useAlbedoTexture = p.useAlbedoTexture;
		dst.useMaterialColor = p.useMaterialColor;
	}

	if (!gm31::model::WriteToFile(model, path, &error)) {
		return fail("write error: " + error);
	}

	m_pbrSaveOk      = true;
	m_pbrSaveMessage = "saved: " + m_modelPath;
	return true;
}

//------------------------------------------------------------------------------
void MymodelScene::DebugFreeCamera()
{
	// 初回は画面左下に置く。
	const float H = static_cast<float>(Application::GetHeight());
	BeginPanelWindow("Free Camera", 10.0f, H - 230.0f, 340.0f, 220.0f);

	// UIの描画と入力受付（値を変えるだけ。カメラへの反映は draw() の ApplyFreeCamera() で行う）
	ImGui::SliderFloat("Radius", &m_freeCam.radius, 1.0f, 1000.0f);
	ImGui::SliderFloat("Elevation", &m_freeCam.elevation, -PI, PI);
	ImGui::SliderFloat("Azimuth", &m_freeCam.azimuth, -PI, PI);
	ImGui::SliderFloat3("Lookat", &m_freeCam.lookat.x, -200.0f, 200.0f);

	ImGui::End();
}

//------------------------------------------------------------------------------
// フリーカメラの設定値をカメラへ反映（Debug / Release 共通。毎フレーム draw() から呼ぶ）
//------------------------------------------------------------------------------
void MymodelScene::ApplyFreeCamera()
{
	// 極座標 → デカルト座標へ変換してカメラへ反映
	const CPolor3D polar(m_freeCam.radius, m_freeCam.elevation, m_freeCam.azimuth);
	const Vector3 target = m_freeCam.lookat;

	m_camera.SetPosition(polar.ToCartesian() + target);
	m_camera.SetLookat(target);

	const CPolor3D up(m_freeCam.radius, m_freeCam.elevation + PI / 2.0f, m_freeCam.azimuth);
	m_camera.SetUP(up.ToCartesian());
}
