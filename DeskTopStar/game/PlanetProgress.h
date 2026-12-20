#pragma once
//==============================================================================
// PlanetProgress.h
//
//  自分の星の放置の要素（IIdleProgress）。全体で 1 つ。
//  ・毎フレーム：自転と公転の角度（PlanetMotion）と、水・緑・木の今の量・木の育ち具合（PlanetSurface）を進める。
//  ・閉じていた間：自転と公転の角度は、計算 1 回で合計の時間ぶん進める（BeginOffline）。
//    水・緑・木は 10 秒ずつ進め（頂点は計算しない）、最後に頂点を 1 回だけ計算する（EndOffline）。
//    今の量が目標に着いていて、木が全部育ちきっていれば終わり（IsFinished）。
//  ・セーブ（キー "planet"）：シード・進み具合の目標・今の進み具合と木の一覧・自転と公転の角度。
//    地形のほかの値や、速さなどは開発者が決める値なので保存しない。
//    セーブがないとき（新しく始めるとき）は、ランダムなシードの新しい星にする。
//
//    "planet": {
//      "seed": 123456789,
//      "target":  { "water": 0.5, "green": 0.3, "trees": 0.4 },
//      "current": { "water": 0.42, "green": 0.3, "trees": 0.35 },
//      "trees":   [ [1203, 1.0], [877, 0.42] ],   // [頂点の番号, 育ち具合]
//      "spinAngle": 0.0,
//      "orbitAngle": 45.0
//    }
//
//  使い方
//    IdleProgressManager::Register(PlanetProgress::Get());   // gameinit（IWindowContent が Planet を作る前。ここで PlanetSurface の地形を作る）
//==============================================================================

#include <string>
#include "IdleProgress.h"

class PlanetProgress : public IIdleProgress
{
public:
    /// 全体で 1 つの自分の星の放置の要素。
    static PlanetProgress& Get();

    const char* GetName() const override { return "Planet"; }
    void Advance(float seconds) override;

    void BeginOffline(float totalSeconds) override;
    void AdvanceOffline(float seconds) override;
    void EndOffline() override;
    bool IsFinished() const override;

    std::string GetSaveKey() const override { return "planet"; }
    void WriteSave(nlohmann::json& section) const override;
    void ReadSave(const nlohmann::json& section) override;
    /// 新しい星にする（ランダムなシード・進み具合と木はなし・角度は初めの値）。
    void StartNew() override;

    /// Debug の ImGui パネル「Save Data」に、新しい星で始め直すボタンを足す。
    void DrawDebugUI();
};
