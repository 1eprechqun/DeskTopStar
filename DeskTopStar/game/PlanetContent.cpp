#include "PlanetContent.h"

#include <algorithm>
#include <cmath>
#include "GameRender.h"
#include "GameNavigation.h"
#include "../system/renderer.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    /// 見た目の調整値（Debug の「Planet View」で変える。実行中だけ持つ）
    struct PlanetView
    {
        Vector3 cameraPosition { 31.0f, 3.0f, -377.0f };
        float   planetRadius   = 100.0f;
        float   axisTilt       = -54.5f;   // 自転の軸の傾き（度）
        float   spinSpeed      = 6.0f;     // 自転の速さ（度/秒）
        float   orbitSpeed     = -6.0f;    // 公転の速さ（恒星の向きが回る速さ。度/秒）
        float   sunElevation   = -19.0f;   // 恒星の高さ（度）
        float   lightIntensity = 1.5f;
        float   ambient        = 0.10f;
    };

    PlanetView g_view;
    float      g_spinAngle  = 0.0f;    // 自転の角度（度）。画面を切り替えても続きから回る
    float      g_orbitAngle = 60.0f;   // 公転の角度（恒星の方位。度）

    float WrapDegrees(float degrees)
    {
        degrees = std::fmod(degrees, 360.0f);
        return (degrees < 0.0f) ? degrees + 360.0f : degrees;
    }
}

void PlanetContent::OnAttach(CWindow& /*window*/)
{
    m_Camera.Init();
    m_Planet.Init();
    GameNavigation::ShowScreen(GameNavigation::Screen::Planet);
}

void PlanetContent::OnDetach()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Planet);
    m_Planet.Dispose();
}

void PlanetContent::OnSuspend()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Planet);
}

void PlanetContent::OnResume()
{
    GameNavigation::ShowScreen(GameNavigation::Screen::Planet);
}

void PlanetContent::Update(uint64_t deltaTime)
{
    const float seconds = (std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f);
    g_spinAngle  = WrapDegrees(g_spinAngle + g_view.spinSpeed * seconds);
    g_orbitAngle = WrapDegrees(g_orbitAngle + g_view.orbitSpeed * seconds);
}

void PlanetContent::Draw(uint64_t /*deltaTime*/)
{
    m_Camera.SetPosition(g_view.cameraPosition);
    m_Camera.SetLookat(Vector3(0.0f, 0.0f, 0.0f));
    m_Camera.SetUP(Vector3(0.0f, 1.0f, 0.0f));
    m_Camera.Draw();

    // 公転：恒星の向きを星のまわりで回す（星は中央から動かさない）
    GameRender::ApplySunLight(g_orbitAngle * kDegToRad, g_view.sunElevation * kDegToRad,
                              g_view.lightIntensity, g_view.ambient);

    // 自転：傾けた軸のまわりで回す
    Renderer::DisableCulling(false);   // 名前と逆で false が CULL_NONE（裏面も描く）
    const Matrix4x4 world =
        Matrix4x4::CreateScale(g_view.planetRadius) *
        Matrix4x4::CreateRotationY(g_spinAngle * kDegToRad) *
        Matrix4x4::CreateRotationZ(g_view.axisTilt * kDegToRad);
    m_Planet.Draw(world);
}

void PlanetContent::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(340.0f, 280.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Planet View"))
    {
        ImGui::TextDisabled("Temporary planet screen");
        ImGui::DragFloat3("Camera", &g_view.cameraPosition.x, 1.0f);
        ImGui::DragFloat("Radius", &g_view.planetRadius, 1.0f, 1.0f, 1000.0f);
        ImGui::DragFloat("Axis tilt (deg)", &g_view.axisTilt, 0.5f, -90.0f, 90.0f);
        ImGui::DragFloat("Spin (deg/s)", &g_view.spinSpeed, 0.1f, -90.0f, 90.0f);
        ImGui::DragFloat("Orbit (deg/s)", &g_view.orbitSpeed, 0.05f, -30.0f, 30.0f);
        ImGui::DragFloat("Sun elevation (deg)", &g_view.sunElevation, 0.5f, -89.0f, 89.0f);
        ImGui::DragFloat("Intensity", &g_view.lightIntensity, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("Ambient", &g_view.ambient, 0.005f, 0.0f, 1.0f);
        if (ImGui::Button("Reset view"))
        {
            g_view = PlanetView{};
        }
    }
    ImGui::End();
}
