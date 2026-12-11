#pragma once
//==============================================================================
// StationContent.h
//
//  宇宙ステーションの画面（メインウィンドウの IWindowContent）。
//  ・ISS とカメラは動かさない。後ろの下側の Planet を回して、星の軌道を回っている様子を表す。
//  ・恒星の方位を時間で回して、昼と夜が移っていくようにする。
//  ・背景はクリアした色のまま（DirectComposition で透過する）。
//  見た目の値は Debug の ImGui パネル「Station View」で調整できる。
//  値は .cpp のグローバル変数に持つので、画面を切り替えても実行中は残る（ファイルには保存しない）。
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
    CEnvironmentCube                   m_Env;       // PBR で描くときの定数バッファ（b7 カメラ・b9 露出）。
    std::shared_ptr<const CachedModel> m_Station;   // ISS。ModelCache から借りる。
    std::string                        m_LoadError;
    Planet                             m_Planet;
};
