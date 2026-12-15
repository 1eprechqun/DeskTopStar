#pragma once
//==============================================================================
// PlanetContent.h
//
//  自分の星の画面（メインウィンドウの IWindowContent。仮）。
//  Planet を原点に置いて傾いた軸で自転させ、恒星の方位を回して公転を表す（Planet 自体は動かさない）。
//  テラフォーミングの操作などは、本物の画面を作るときに足す。
//  見た目の値は Debug の ImGui パネル「Planet View」で調整できる（実行中だけ持つ）。
//==============================================================================

#include <cstdint>
#include "Planet.h"
#include "SpaceBackground.h"
#include "../system/IWindowContent.h"
#include "../system/camera.h"

class PlanetContent : public IWindowContent
{
public:
    void OnAttach(CWindow& window) override;
    void OnDetach() override;
    void OnSuspend() override;
    void OnResume() override;

    void Update(uint64_t deltaTime) override;
    void Draw(uint64_t deltaTime) override;
    void DrawDebugUI() override;

    const char* GetContentName() const override { return "Planet"; }

private:
    Camera          m_Camera;
    Planet          m_Planet;
    SpaceBackground m_Background;         // 後ろに敷く星空。
    CWindow*        m_Window = nullptr;   // 表示しているウィンドウ（表示スケールを読むため）。OnAttach〜OnDetach の間だけ持つ。
};
