#pragma once
//==============================================================================
// StationContent.h
//
//  宇宙ステーションの画面（メインウィンドウの中身）。
//  ・ISS のモデルを中央に置く（ISS とカメラは動かさない）
//  ・後ろの下側に自分の星を置き、ゆっくり回して、星の軌道を回っている様子を表す
//  ・恒星の向き（平行光源）をゆっくり回し、昼と夜が移るようにする
//  ・背景は透過のまま（描いたものだけが不透明になる）
//  回る速さ・大きさ・位置などは、Debug の ImGui のパネル「Station View」で変えられる
//  （値は実行中だけ。画面を切り替えても残る）。
//==============================================================================

#include <cstdint>
#include <memory>
#include <string>
#include "Planet.h"
#include "ModelCache.h"
#include "../system/IWindowContent.h"
#include "../system/camera.h"
#include "../system/CEnvironmentCube.h"

class StationContent : public IWindowContent
{
public:
    StationContent();
    ~StationContent() override;

    void OnAttach(CWindow& window) override;
    void OnDetach() override;
    void OnSuspend() override;
    void OnResume() override;

    void Update(uint64_t deltaTime) override;
    void Draw(uint64_t deltaTime) override;
    void DrawDebugUI() override;

    const char* GetContentName() const override { return "Station"; }

private:
    Camera                             m_Camera;
    CEnvironmentCube                   m_Env;       // PBR 用のカメラ・露出の定数バッファ
    std::shared_ptr<const CachedModel> m_Station;   // ISS（ModelCache から借りる）
    std::string                        m_LoadError;
    Planet                             m_Planet;
};
