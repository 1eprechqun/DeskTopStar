#include "StationContent.h"

#include <algorithm>
#include <cmath>
#include "GameAssets.h"
#include "GameRender.h"
#include "GameNavigation.h"
#include "../system/CWindow.h"
#include "PlanetMotion.h"
#include "SaveData.h"
#include "PlanetProgress.h"
#include "IdleProgress.h"
#include "GameMaster.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CGmdlMeshRenderer.h"
#include "../system/CPbrMaterial.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    /// 見た目の値。Debug の「Station View」で変える（実行中だけ持ち、ファイルには保存しない）。
    struct StationView
    {
        // カメラ（動かさない）。
        Vector3 cameraPosition { 0.0f, 109.0f, -272.0f };
        Vector3 cameraLookat   { 0.0f, -7.0f, 0.0f };
        // ISS：AABB の中心を原点に置き、一番長い辺を stationSize の大きさにする。
        float   stationSize    = 193.0f;
        Vector3 stationRotation{ -25.0f, 10.0f, -9.0f };    // [deg] x: ピッチ / y: ヨー / z: ロール。
        float   stationMetallic  = 0.6f;                    // 金属らしさ（0〜1。大きいほど恒星の光を強く・恒星の色のまま反射する）。
        float   stationRoughness = 0.45f;                    // 表面の粗さ（0〜1。小さいほど反射が小さく鋭くなる）。
        // Planet：後ろの下側に置く。自転の速さ・軸の傾きは自分の星の画面と共有するので、PlanetMotion に持つ。
        float   planetRadius   = 830.0f;
        Vector3 planetPosition { 0.0f, -1085.0f, 1175.0f };
        // 恒星（平行光源）。ISS と星をぐるっと囲む縦の円（YZ 平面）の上を、上 → 手前 → 下 → 奥 の順に回る。
        // 回る速さと今の角度は PlanetMotion の公転、見た目（色・大きさ・にじみ）は Sun::GetSharedLook() に持つ
        // （どちらも自分の星の画面と共有）。
        float   sunPlaneYaw    = 0.0f;                      // [deg] 回る円の面を Y 軸まわりに回す角度。0 で YZ 平面。
        Vector3 sunOrbitCenter { 0.0f, -542.0f, 587.0f };   // 恒星が回る円の中心（ISS と星の中間）。
        float   sunOrbitRadius = 3000.0f;                   // 恒星が回る円の半径。
        float   lightIntensity = 1.15f;
        float   ambient        = 0.36f;
    };

    StationView g_view;
}

StationContent::StationContent() = default;
StationContent::~StationContent() = default;

void StationContent::OnAttach(CWindow& window)
{
    m_Window = &window;
    m_Camera.Init();
    m_Env.Init();
    m_Planet.Init();
    m_Sun.Init();
    m_Background.Init(GameTextures::kSpaceBackground);

    // ISS は ModelCache から借りる（タイトル画面の間に先読みしてあれば、すぐに返ってくる）。
    m_Station = ModelCache::Get(GameModels::kStation, &m_LoadError);

    GameNavigation::ShowScreen(GameNavigation::Screen::Station);
}

void StationContent::OnDetach()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Station);

    m_Station.reset();   // 借りるのをやめるだけ。モデルは ModelCache が持ち続ける。
    m_Planet.Dispose();
    m_Sun.Dispose();
    m_Background.Dispose();
    m_Window = nullptr;
}

void StationContent::OnSuspend()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Station);
}

void StationContent::OnResume()
{
    GameNavigation::ShowScreen(GameNavigation::Screen::Station);
}

void StationContent::Update(uint64_t deltaTime)
{
    // deltaTime は [us]。読み込みなどで 1 フレームが長くかかったときに進み具合が飛ばないよう、0.1 秒までに抑える。
    // 自転と公転の角度・星の進み具合は、game.cpp で IdleProgressManager::Update が進める。
    const float seconds = (std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f);

    m_Planet.Update(seconds);   // 星の中身（PlanetSurface）の変化を頂点バッファへ反映する
}

void StationContent::Draw(uint64_t /*deltaTime*/)
{
    // ---- 背景の星空（2D の行列に切り替えるので、カメラの Draw より前に描く）----
    m_Background.Draw(m_Window != nullptr ? m_Window->GetScale() : 1.0f);

    // カメラは固定。
    m_Camera.SetPosition(g_view.cameraPosition);
    m_Camera.SetLookat(g_view.cameraLookat);
    m_Camera.SetUP(Vector3(0.0f, 1.0f, 0.0f));
    m_Camera.Draw();

    // 公転の座標（PlanetMotion）→ この画面 への回転。
    //   公転の座標の +Y（公転の軸）を -X に、+Z を +Y に、+X を -Z に置き換えると、恒星は YZ 平面の円の上を
    //   上 → 手前 → 下 → 奥 の順に回る（公転の角度 0：真上 / 90：手前 / 180：真下 / 270：奥）。
    //   その後、円の面の傾き（Y 軸まわり）だけ回す。星の行列にも同じ回転を掛けるので、自分の星の画面と昼の側がそろう。
    const Matrix4x4 orbitToWorld =
        Matrix4x4::CreateRotationZ(90.0f * kDegToRad) *
        Matrix4x4::CreateRotationX(-90.0f * kDegToRad) *
        Matrix4x4::CreateRotationY(g_view.sunPlaneYaw * kDegToRad);

    // 恒星の向き。平行光源の向きはこれだけで決まる。恒星そのものは、円の中心からこの向きに半径ぶん離れた所に描く。
    const Vector3 toSun = Vector3::TransformNormal(PlanetMotion::GetToSun(), orbitToWorld);
    const SunLook& sunLook = Sun::GetSharedLook();   // 光源の色・恒星・星の輪郭の光は、すべてこの色にそろえる
    GameRender::ApplySunLightDirection(toSun, g_view.lightIntensity, g_view.ambient, sunLook.color);

    // ---- 恒星（どの物よりも奥にあるので、深度テストを切って最初に描く）----
    //   手前（カメラ側）に回ったときはカメラの後ろに入るので、見えなくなる。
    m_Sun.Draw(g_view.sunOrbitCenter + toSun * g_view.sunOrbitRadius, m_Camera, sunLook);

    // ISS の太陽電池パネルは片面だけのポリゴンなので、カリングを切って裏面も描く。
    // 注意：Renderer::DisableCulling は名前と逆で、false が D3D11_CULL_NONE。
    Renderer::DisableCulling(false);

    // ---- Planet ----
    //   S × 星の向き（自転・軸の傾き）× 公転の座標 → この画面 × T。
    const Matrix4x4 planetWorld =
        Matrix4x4::CreateScale(g_view.planetRadius) *
        PlanetMotion::GetBodyRotation() *
        orbitToWorld *
        Matrix4x4::CreateTranslation(g_view.planetPosition);
    m_Planet.Draw(planetWorld, m_Camera, sunLook.color);

    // ---- ISS ----
    if (m_Station)
    {
        if (CShader* shader = GameRender::GetPbrShader())
        {
            shader->SetGPU();
        }
        Matrix4x4 stationWorld =
            m_Station->GetFitMatrix(g_view.stationSize) *
            Matrix4x4::CreateFromYawPitchRoll(g_view.stationRotation.y * kDegToRad,
                                              g_view.stationRotation.x * kDegToRad,
                                              g_view.stationRotation.z * kDegToRad);
        Renderer::SetWorldMatrix(&stationWorld);

        m_Env.Update(m_Camera);
        m_Env.Bind();
        // ISS の PBR マテリアルに、金属らしさと粗さを入れる（gmdl の値は金属でない材質で、反射がほとんど見えないため）。
        //   ISS を使うのはこの画面だけなので、ModelCache が持つマテリアルを直接書き換えてよい。
        for (int i = 0; i < m_Station->renderer->GetPbrMaterialCount(); ++i)
        {
            if (CPbrMaterial* material = m_Station->renderer->GetPbrMaterial(i))
            {
                CPbrMaterial::Params params = material->GetParams();
                params.metallic  = g_view.stationMetallic;
                params.roughness = g_view.stationRoughness;
                material->SetParams(params);
            }
        }
        m_Station->renderer->DrawPbr();
    }
}

void StationContent::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(360.0f, 420.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Station View"))
    {
        if (!m_LoadError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "load error:");
            ImGui::TextWrapped("%s", m_LoadError.c_str());
        }

        ImGui::SeparatorText("Camera");
        ImGui::DragFloat3("Position", &g_view.cameraPosition.x, 1.0f);
        ImGui::DragFloat3("Look at", &g_view.cameraLookat.x, 1.0f);

        ImGui::SeparatorText("Station");
        ImGui::DragFloat("Size", &g_view.stationSize, 1.0f, 1.0f, 1000.0f);
        ImGui::DragFloat3("Rotation (deg)", &g_view.stationRotation.x, 0.5f);
        ImGui::SliderFloat("Metallic", &g_view.stationMetallic, 0.0f, 1.0f);
        ImGui::SliderFloat("Roughness", &g_view.stationRoughness, 0.0f, 1.0f);

        ImGui::SeparatorText("Planet");
        ImGui::DragFloat("Radius", &g_view.planetRadius, 5.0f, 1.0f, 5000.0f);
        ImGui::DragFloat3("Center", &g_view.planetPosition.x, 5.0f);

        ImGui::SeparatorText("Sun");
        ImGui::DragFloat("Plane yaw (deg)", &g_view.sunPlaneYaw, 0.5f, -180.0f, 180.0f);
        ImGui::DragFloat("Intensity", &g_view.lightIntensity, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("Ambient", &g_view.ambient, 0.005f, 0.0f, 1.0f);
        ImGui::DragFloat3("Orbit center", &g_view.sunOrbitCenter.x, 5.0f);
        ImGui::DragFloat("Orbit radius", &g_view.sunOrbitRadius, 10.0f, 100.0f, 9000.0f);
        SunLook& sunLook = Sun::GetSharedLook();   // 自分の星の画面と共有している値を変える
        ImGui::ColorEdit3("Sun color", &sunLook.color.x);
        ImGui::DragFloat("Sun size", &sunLook.size, 1.0f, 1.0f, 2000.0f);
        ImGui::DragFloat("Glow size", &sunLook.glowSize, 5.0f, 1.0f, 5000.0f);
        ImGui::DragFloat("Glow strength", &sunLook.glowStrength, 0.01f, 0.0f, 5.0f);
        ImGui::SliderFloat("Exposure [EV]", &m_Env.EditSettings().exposure, -4.0f, 4.0f);

        if (ImGui::Button("Reset view"))
        {
            g_view = StationView{};
            Sun::GetSharedLook() = SunLook{};   // 恒星の見た目も初期値に戻す
        }
    }
    ImGui::End();

    PlanetMotion::DrawDebugUI();   // 自転・公転の速さと角度（自分の星の画面と共有）
    SaveData::DrawDebugUI();       // セーブの保存先・自動保存までの時間・今すぐ保存
    PlanetProgress::Get().DrawDebugUI();   // 同じパネルに、新しい星で始め直すボタン
    IdleProgressManager::DrawDebugUI();    // 時間で進む要素の一覧
    GameMaster::DrawDebugUI();     // マスターデータ（星・素材・星系・ロケットの値）
    m_Planet.DrawDebugUI();
}
