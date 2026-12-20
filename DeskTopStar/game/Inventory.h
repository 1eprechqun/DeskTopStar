#pragma once
//==============================================================================
// Inventory.h
//
//  持ち物（全体で 1 つ）。素材の種類ごとの個数と、一度でも拾ったかを持つ。
//  ・時間では進まないので IdleProgressManager には入れず、SaveData に直接登録する（キー "inventory"）。
//  ・拾ったことのある素材だけ items に入る（個数が 0 になっても残すので、入っていれば「拾ったことがある」）。
//  ・マスターデータにない素材（消した・名前を変えた）も、そのまま持っておく（表示には出さない）。
//
//    "inventory": {
//      "items": { "common_1": 3, "gear_common": 1 }
//    }
//
//  使い方
//    Inventory::Get().Register();                   // gameinit（SaveData::Load の後）
//    Inventory::Get().AddItems(items);              // ロケットから受け取ったとき（RocketFleet::Collect）
//    int count = Inventory::Get().GetCount("common_1");
//==============================================================================

#include <string>
#include <unordered_map>
#include <vector>

/// 素材 1 種類とその個数（受け取った素材の一覧などに使う）。
struct ItemCount
{
    std::string id;          ///< 素材（GameMaster の MaterialDef::id）。
    int         count = 0;
};

class Inventory
{
public:
    /// 全体で 1 つの持ち物。
    static Inventory& Get();

    /// SaveData に "inventory" を登録する（セーブに値があれば、ここで読む）。gameinit で 1 回。
    void Register();

    /// 素材を足す（拾った印も付く）。count が 0 以下なら何もしない。
    void Add(const std::string& materialId, int count);
    /// まとめて足す。Debug に出すため、最後に足した一覧として覚えておく。
    void AddItems(const std::vector<ItemCount>& items);

    /// 持っている個数（持っていなければ 0）。
    int  GetCount(const std::string& materialId) const;
    /// 一度でも拾ったことがあるか。
    bool IsDiscovered(const std::string& materialId) const;

    /// 全部なくす（Debug 用）。
    void Clear();

    /// Debug の ImGui パネル「Inventory」（Tier ごとの個数・最後に受け取った素材）。
    void DrawDebugUI();

private:
    std::unordered_map<std::string, int> m_Items;       ///< 素材の id → 個数（入っていれば拾ったことがある）
    std::vector<ItemCount>               m_LastAdded;   ///< 最後に AddItems で足した一覧（Debug の表示用）
};
