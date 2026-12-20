#include "PlanetContent.h"

#include <algorithm>
#include <cmath>
#include "GameRender.h"
#include "GameAssets.h"
#include "GameNavigation.h"
#include "PlanetMotion.h"
#include "SaveData.h"
#include "PlanetProgress.h"
#include "IdleProgress.h"
#include "GameMaster.h"
#include "Inventory.h"
#include "Sun.h"
#include "../system/renderer.h"
#include "../system/CWindow.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;

    /// 見た目の値。Debug の「Planet View」で変える（実行中だけ持ち、ファイルには保存しない）。
    struct PlanetView
    {
        Vector3 cameraPosition { 31.0f, 3.0f, -377.0f };
        float   planetRadius   = 100.0f;
        // 公転の面の向き（この画面での見せ方だけ。自転・公転の速さと角度は PlanetMotion でステーションの画面と共有）。
        float   orbitPitch     = 0.0f;     // 公転の面を X 軸まわりに傾ける角度 [deg]。0 で水平（恒星が星の横を回る）。
        float   orbitYaw       = 0.0f;     // 公転の面を Y 軸まわりに回す角度 [deg]。
        float   lightIntensity = 1.5f;
        float   ambient        = 0.10f;
    };

    PlanetView g_view;
}

void PlanetContent::OnAttach(CWindow& window)
{
    m_Window = &window;
    m_Camera.Init();
    m_Planet.Init();
    m_Background.Init(GameTextures::kSpaceBackground);
    GameNavigation::ShowScreen(GameNavigation::Screen::Planet);
}

void PlanetContent::OnDetach()
{
    GameNavigation::HideScreen(GameNavigation::Screen::Planet);
    m_Planet.Dispose();
    m_Background.Dispose();
    m_Window = nullptr;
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
    // deltaTime は [us]。1 フレームが長くかかったときに進み具合が飛ばないよう、0.1 秒までに抑える。
    // 自転と公転の角度・星の進み具合は、game.cpp で IdleProgressManager::Update が進める。
    const float seconds = (std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f);

    m_Planet.Update(seconds);   // 星の中身（PlanetSurface）の変化を頂点バッファへ反映する
}

void PlanetContent::Draw(uint64_t /*deltaTime*/)
{
    // ---- 背景の星空（2D の行列に切り替えるので、カメラの Draw より前に描く）----
    m_Background.Draw(m_Window != nullptr ? m_Window->GetScale() : 1.0f);

    m_Camera.SetPosition(g_view.cameraPosition);
    m_Camera.SetLookat(Vector3(0.0f, 0.0f, 0.0f));
    m_Camera.SetUP(Vector3(0.0f, 1.0f, 0.0f));
    m_Camera.Draw();

    // 公転の座標（PlanetMotion）→ この画面 への回転（公転の面を傾けてから、向きを回す）。
    //   星の行列と恒星の向きの両方に掛けるので、ステーションの画面と昼の側がそろう。
    const Matrix4x4 orbitToWorld =
        Matrix4x4::CreateRotationX(g_view.orbitPitch * kDegToRad) *
        Matrix4x4::CreateRotationY(g_view.orbitYaw * kDegToRad);

    // 公転は Planet を動かさず、恒星の向きを回して表す。
    // 光の色は、ステーションの画面と同じ恒星の色（Sun::GetSharedLook）にする。
    const Color   sunColor = Sun::GetSharedLook().color;
    const Vector3 toSun    = Vector3::TransformNormal(PlanetMotion::GetToSun(), orbitToWorld);
    GameRender::ApplySunLightDirection(toSun, g_view.lightIntensity, g_view.ambient, sunColor);

    // S × 星の向き（自転・軸の傾き）× 公転の座標 → この画面。
    Renderer::DisableCulling(false);   // 名前と逆で、false が D3D11_CULL_NONE（裏面も描く）。
    const Matrix4x4 world =
        Matrix4x4::CreateScale(g_view.planetRadius) *
        PlanetMotion::GetBodyRotation() *
        orbitToWorld;
    m_Planet.Draw(world, m_Camera, sunColor);
}

void PlanetContent::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(340.0f, 280.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Planet View"))
    {
        ImGui::TextDisabled("Temporary planet screen");
        ImGui::DragFloat3("Camera", &g_view.cameraPosition.x, 1.0f);
        ImGui::DragFloat("Radius", &g_view.planetRadius, 1.0f, 1.0f, 1000.0f);
        ImGui::DragFloat("Orbit pitch (deg)", &g_view.orbitPitch, 0.5f, -90.0f, 90.0f);
        ImGui::DragFloat("Orbit yaw (deg)", &g_view.orbitYaw, 0.5f, -180.0f, 180.0f);
        ImGui::DragFloat("Intensity", &g_view.lightIntensity, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("Ambient", &g_view.ambient, 0.005f, 0.0f, 1.0f);
        if (ImGui::Button("Reset view"))
        {
            g_view = PlanetView{};
        }
    }
    ImGui::End();

    PlanetMotion::DrawDebugUI();   // 自転・公転の速さと角度（ステーションの画面と共有）
    SaveData::DrawDebugUI();       // セーブの保存先・自動保存までの時間・今すぐ保存
    PlanetProgress::Get().DrawDebugUI();   // 同じパネルに、新しい星で始め直すボタン
    IdleProgressManager::DrawDebugUI();    // 時間で進む要素の一覧
    GameMaster::DrawDebugUI();     // マスターデータ（星・素材・星系・ロケットの値）
    Inventory::Get().DrawDebugUI();   // 持ち物（素材の個数・最後に受け取った素材）
    m_Planet.DrawDebugUI();
}
