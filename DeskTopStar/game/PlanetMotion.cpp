#include "PlanetMotion.h"

#include <algorithm>
#include <cmath>
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    // 始めの角度 [deg]。公転 45 度は、ステーションの画面で恒星が手前寄りの斜め上に見える位置。
    constexpr float kStartSpinAngle  = 0.0f;
    constexpr float kStartOrbitAngle = 45.0f;

    PlanetMotionSettings g_settings;
    float                g_spinAngle  = kStartSpinAngle;
    float                g_orbitAngle = kStartOrbitAngle;

    /// 0〜360 の範囲に収める。足し続けて値が大きくなると float の精度が落ちるため。
    float WrapDegrees(float degrees)
    {
        degrees = std::fmod(degrees, 360.0f);
        return (degrees < 0.0f) ? degrees + 360.0f : degrees;
    }
}

PlanetMotionSettings& PlanetMotion::GetSettings()
{
    return g_settings;
}

void PlanetMotion::Update(uint64_t deltaTime)
{
    // deltaTime は [us]。読み込みなどで 1 フレームが長くかかったときに角度が飛ばないよう、0.1 秒までに抑える。
    Advance((std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f));
}

void PlanetMotion::Advance(float seconds)
{
    g_spinAngle  = WrapDegrees(g_spinAngle  + g_settings.spinSpeed  * seconds);
    g_orbitAngle = WrapDegrees(g_orbitAngle + g_settings.orbitSpeed * seconds);
}

float PlanetMotion::GetSpinAngle()
{
    return g_spinAngle;
}

float PlanetMotion::GetOrbitAngle()
{
    return g_orbitAngle;
}

void PlanetMotion::SetSpinAngle(float degrees)
{
    g_spinAngle = WrapDegrees(degrees);
}

void PlanetMotion::SetOrbitAngle(float degrees)
{
    g_orbitAngle = WrapDegrees(degrees);
}

void PlanetMotion::ResetAngles()
{
    g_spinAngle  = kStartSpinAngle;
    g_orbitAngle = kStartOrbitAngle;
}

Matrix4x4 PlanetMotion::GetBodyRotation()
{
    // 行ベクトルなので、左の行列から順に掛かる（先に Y 軸まわりの自転、次に軸を傾ける）。
    return Matrix4x4::CreateRotationY(g_spinAngle * kDegToRad) *
           Matrix4x4::CreateRotationZ(g_settings.axisTilt * kDegToRad);
}

Vector3 PlanetMotion::GetToSun()
{
    const float phi = g_orbitAngle * kDegToRad;
    return Vector3(std::sin(phi), 0.0f, std::cos(phi));
}

void PlanetMotion::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(320.0f, 210.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Planet Motion"))
    {
        ImGui::TextDisabled("Shared by station and planet screens");
        ImGui::DragFloat("Spin (deg/s)", &g_settings.spinSpeed, 0.05f, -90.0f, 90.0f);
        ImGui::DragFloat("Orbit (deg/s)", &g_settings.orbitSpeed, 0.05f, -30.0f, 30.0f);
        ImGui::DragFloat("Axis tilt (deg)", &g_settings.axisTilt, 0.5f, -90.0f, 90.0f);
        ImGui::SliderFloat("Spin angle (deg)", &g_spinAngle, 0.0f, 360.0f);
        ImGui::SliderFloat("Orbit angle (deg)", &g_orbitAngle, 0.0f, 360.0f);   // ステーションの画面では 0：真上 / 90：手前 / 180：真下 / 270：奥
        if (ImGui::Button("Reset motion"))
        {
            g_settings   = PlanetMotionSettings{};
            g_spinAngle  = kStartSpinAngle;
            g_orbitAngle = kStartOrbitAngle;
        }
    }
    ImGui::End();
}
