#pragma once
//==============================================================================
// PlanetContent.h
//
//  自分の星の画面（メインウィンドウの中身。今は仮）。
//  星を中央に置き、自転させる。恒星の向きをゆっくり回して、恒星のまわりを公転している様子を表す。
//  テラフォーミングの操作などは、自分の星の画面を作るときにここへ足す。
//  回る速さなどは、Debug の ImGui のパネル「Planet View」で変えられる（値は実行中だけ）。
//==============================================================================

#include <cstdint>
#include "Planet.h"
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
    Camera m_Camera;
    Planet m_Planet;
};
