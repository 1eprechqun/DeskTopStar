#include "StationContent.h"

#include <algorithm>
#include <cmath>
#include "GameAssets.h"
#include "GameRender.h"
#include "GameNavigation.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CGmdlMeshRenderer.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    /// 見た目の値。Debug の「Station View」で変える（実行中だけ持ち、ファイルには保存しない）。
    struct StationView
    {
        // カメラ（動かさない）。
        Vector3 cameraPosition { 0.0f, 86.0f, -265.0f };
        Vector3 cameraLookat   { 0.0f, -15.0f, 0.0f };
        // ISS：AABB の中心を原点に置き、一番長い辺を stationSize の大きさにする。
        float   stationSize    = 168.0f;
        Vector3 stationRotation{ -4.0f, 16.5f, 0.0f };      // [deg] x: ピッチ / y: ヨー / z: ロール。
        // Planet：後ろの下側に置き、回して軌道を回っている様子を表す。
        float   planetRadius   = 900.0f;
        Vector3 planetPosition { 0.0f, -970.0f, 350.0f };
        float   planetSpin     = 4.65f;                     // [deg/s]
        float   planetAxisYaw  = 44.5f;                     // [deg] 回転軸（Z 軸）を Y 軸まわりに回す角度。0 だと地表が画面の左右へ流れる。
        // 恒星（平行光源）。
        float   sunSpeed       = 1.5f;                      // 方位が回る速さ [deg/s]。
        float   sunElevation   = 16.5f;                     // 仰角 [deg]。
        float   lightIntensity = 1.23f;
        float   ambient        = 0.16f;
    };

    StationView g_view;
    // 角度は .cpp のグローバル変数に持ち、画面を切り替えても続きから回るようにする。
    float       g_planetAngle = 0.0f;    // [deg]
    float       g_sunAngle    = 30.0f;   // 恒星の方位 [deg]。

    /// 0〜360 の範囲に収める。足し続けて値が大きくなると float の精度が落ちるため。
    float WrapDegrees(float degrees)
    {
        degrees = std::fmod(degrees, 360.0f);
        return (degrees < 0.0f) ? degrees + 360.0f : degrees;
    }
}

StationContent::StationContent() = default;
StationContent::~StationContent() = default;

void StationContent::OnAttach(CWindow& /*window*/)
{
    m_Camera.Init();
    m_Env.Init();
    m_Planet.Init();

    // ISS は ModelCache から借りる（タイトル画面の間に先読みしてあれば、すぐに返ってくる）。
    m_Station = ModelCache::Get(GameModels::kStation, &m_LoadError);

    GameNavigation::ShowScreen(GameNavigation::Screen::Station);
}

void StationContent::OnDetach()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Station);

    m_Station.reset();   // 借りるのをやめるだけ。モデルは ModelCache が持ち続ける。
    m_Planet.Dispose();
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
    // deltaTime は [us]。読み込みなどで 1 フレームが長くかかったときに角度が飛ばないよう、0.1 秒までに抑える。
    const float seconds = (std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f);

    g_planetAngle = WrapDegrees(g_planetAngle + g_view.planetSpin * seconds);
    g_sunAngle    = WrapDegrees(g_sunAngle + g_view.sunSpeed * seconds);
}

void StationContent::Draw(uint64_t /*deltaTime*/)
{
    // カメラは固定。
    m_Camera.SetPosition(g_view.cameraPosition);
    m_Camera.SetLookat(g_view.cameraLookat);
    m_Camera.SetUP(Vector3(0.0f, 1.0f, 0.0f));
    m_Camera.Draw();

    GameRender::ApplySunLight(g_sunAngle * kDegToRad, g_view.sunElevation * kDegToRad,
                              g_view.lightIntensity, g_view.ambient);

    // ISS の太陽電池パネルは片面だけのポリゴンなので、カリングを切って裏面も描く。
    // 注意：Renderer::DisableCulling は名前と逆で、false が D3D11_CULL_NONE。
    Renderer::DisableCulling(false);

    // ---- Planet ----
    //   S × Rz(回転) × Ry(軸の向き) × T。回転軸は Z 軸を planetAxisYaw だけ Y 軸まわりに回したもの。
    const Matrix4x4 planetWorld =
        Matrix4x4::CreateScale(g_view.planetRadius) *
        Matrix4x4::CreateRotationZ(g_planetAngle * kDegToRad) *
        Matrix4x4::CreateRotationY(g_view.planetAxisYaw * kDegToRad) *
        Matrix4x4::CreateTranslation(g_view.planetPosition);
    m_Planet.Draw(planetWorld);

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

        ImGui::SeparatorText("Planet");
        ImGui::DragFloat("Radius", &g_view.planetRadius, 5.0f, 1.0f, 5000.0f);
        ImGui::DragFloat3("Center", &g_view.planetPosition.x, 5.0f);
        ImGui::DragFloat("Spin (deg/s)", &g_view.planetSpin, 0.05f, -30.0f, 30.0f);
        ImGui::DragFloat("Axis yaw (deg)", &g_view.planetAxisYaw, 0.5f, -180.0f, 180.0f);

        ImGui::SeparatorText("Sun");
        ImGui::DragFloat("Speed (deg/s)", &g_view.sunSpeed, 0.05f, -30.0f, 30.0f);
        ImGui::DragFloat("Elevation (deg)", &g_view.sunElevation, 0.5f, -89.0f, 89.0f);
        ImGui::DragFloat("Intensity", &g_view.lightIntensity, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("Ambient", &g_view.ambient, 0.005f, 0.0f, 1.0f);
        ImGui::Text("Sun azimuth : %.1f deg", g_sunAngle);
        ImGui::SliderFloat("Exposure [EV]", &m_Env.EditSettings().exposure, -4.0f, 4.0f);

        if (ImGui::Button("Reset view"))
        {
            g_view = StationView{};
        }
    }
    ImGui::End();
}
