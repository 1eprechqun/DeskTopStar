#pragma once
//==============================================================================
// PlanetSaveData.h
//
//  自分の星の値をセーブデータ（SaveData のキー "planet"）に登録する。
//  ・保存する値：シード・進み具合の目標（Planet::GetSharedGrowth）・今の進み具合と木の一覧（PlanetSurface）・
//    自転と公転の角度（PlanetMotion）。地形のほかの値や、速さなどは開発者が決める値なので保存しない。
//  ・起動したときは、保存した今の状態の続きから始める（木も育ち途中なら育ち途中のまま）。
//    木は、今の地形の候補にある頂点だけ残す（PlanetSurface::SetState）。
//  ・セーブに星の値がないとき（新しく始めるとき）は、ランダムなシードの新しい星にする。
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
//    SaveData::Load();
//    PlanetSaveData::Register();   // gameinit で 1 回（IWindowContent が Planet を作る前。ここで PlanetSurface の地形を作る）
//==============================================================================

namespace PlanetSaveData
{
    /// 自分の星の値を SaveData に登録し、PlanetSurface の地形を作る。セーブに星の値がなければ、新しい星にする。
    void Register();
    /// 新しい星にする（ランダムなシード・進み具合と木はなし・角度は初めの値）。
    void StartNew();
    /// Debug の ImGui パネル「Save Data」に、新しい星で始め直すボタンを足す。
    void DrawDebugUI();
}
