#pragma once
//==============================================================================
// StationContent.h
//
//  宇宙ステーションの画面（メインウィンドウの IWindowContent）。
//  ・ISS とカメラは動かさない。後ろの下側の Planet を回して、星の軌道を回っている様子を表す。
//  ・恒星を、ISS と星を囲む縦の円の上で回し、昼と夜が移っていくようにする。
//    恒星そのもの（Sun）も光源と同じ向きに描き、光源の色は恒星のエミッシブカラーに合わせる。
//  ・背景は星空の画像を並べて敷く（SpaceBackground。不透明なので、この画面ではウィンドウ全体が不透明になる）。
//  見た目の値は Debug の ImGui パネル「Station View」で調整できる。
//  値は .cpp のグローバル変数に持つので、画面を切り替えても実行中は残る（ファイルには保存しない）。
//==============================================================================

#include <cstdint>
#include <memory>
#include <string>
#include "Planet.h"
#include "ModelCache.h"
#include "Sun.h"
#include "SpaceBackground.h"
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
    Sun                                m_Sun;
    SpaceBackground                    m_Background;         // 後ろに敷く星空。
    CWindow*                           m_Window = nullptr;   // 表示しているウィンドウ（表示スケールを読むため）。OnAttach〜OnDetach の間だけ持つ。
};
