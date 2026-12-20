#pragma once
//==============================================================================
// GameMaster.h
//
//  ゲームのマスターデータ（開発者が決める値）。同梱する assets/config/game_master.json に保存する。
//  ・星（自分の星）：進み具合が目標へ近づく速さ・木が育つ時間・閉じていた間の上限・自動保存の間隔。
//  ・素材：Tier（6 段階）ごとに素材 4 種類と、ギア素材 1 種類。
//  ・星系の星：距離・派遣にかかる時間・必要なロケットの強化段階・Tier ごとの出やすさ・拾える素材とギアの数。
//  ・ロケット：最大の機数・初めに持っている機数。
//  値はどれも仮。Debug の ImGui パネル「Game Master」で編集し、Save でファイルへ書く（Revert で読み直す）。
//  ファイルにない値はコードの初期値のまま使う。星の値は読んだとき・編集したときにゲームへ入れる（ApplyToGame）。
//  素材・星系・ロケットの値を使うのは、星系マップ・インベントリ・ステーションの強化を作るとき。
//
//  使い方
//    GameMaster::Load();                                // gameinit（SaveData::Load より前）
//    const GameMasterData& master = GameMaster::Get();  // 値を読む
//==============================================================================

#include <array>
#include <string>
#include <vector>

/// 素材の Tier（低い順）。
enum class MaterialTier
{
    Common,
    Uncommon,
    Rare,
    SuperRare,
    Legend,
    Immortal,
    Count,
};

/// Tier の数。
inline constexpr int kMaterialTierCount = static_cast<int>(MaterialTier::Count);

/// 素材 1 種類。
struct MaterialDef
{
    std::string  id;                            ///< セーブなどで使う名前（英数字。変えないこと）。
    std::string  name;                          ///< 表示名（UTF-8）。
    MaterialTier tier = MaterialTier::Common;
    bool         gear = false;                  ///< ギア素材か（ロケットの技術解放・強化に使う）。
};

/// 星系の星 1 つ。
struct StarDef
{
    std::string id;                             ///< セーブなどで使う名前（英数字。変えないこと）。
    std::string name;                           ///< 表示名（UTF-8）。
    int         distance            = 1;        ///< 自分の星からの距離（1 が一番近い）。
    float       dispatchMinutes     = 15.0f;    ///< 派遣にかかる時間 [分]。
    int         requiredRocketLevel = 0;        ///< 派遣に必要なロケットの強化段階。
    std::array<float, kMaterialTierCount> tierWeights{};   ///< Tier ごとの出やすさ（合計で割って確率にする）。
    int         materialMin = 3;                ///< 1 回の派遣で拾える素材の数（最小〜最大）。
    int         materialMax = 5;
    int         gearMin     = 0;                ///< 1 回の派遣で拾えるギア素材の数（最小〜最大）。
    int         gearMax     = 1;
};

/// 自分の星の値。
struct PlanetMaster
{
    float growthSpeed     = 0.05f;   ///< 水・緑・木の今の量が目標の量へ近づく速さ（1 秒あたり。0→1 で 20 秒）。
    float treeGrowSeconds = 300.0f;  ///< 新しく生えた木が最大の大きさになるまでの時間 [s]。
    float maxOfflineHours = 8.0f;    ///< 閉じていた間を進める時間の上限 [時間]。
    float autoSaveMinutes = 15.0f;   ///< 自動保存の間隔 [分]。
};

/// ロケットの値。
struct RocketMaster
{
    int maxRockets   = 3;   ///< 最大の機数（技術解放で増える）。
    int startRockets = 1;   ///< 初めに持っている機数。
};

/// マスターデータ全体。
struct GameMasterData
{
    PlanetMaster             planet;
    std::vector<MaterialDef> materials;
    std::vector<StarDef>     stars;
    RocketMaster             rockets;
};

namespace GameMaster
{
    /// ファイルを読む（ない・読めないときはコードの初期値）。読んだ値の星の値をゲームへ入れる。
    bool Load();
    /// 今の値をファイルへ書く。
    bool Save();
    /// 今の値。
    const GameMasterData& Get();
    /// 星の値をゲームへ入れる（PlanetSurface の速さ・SaveData の上限と自動保存の間隔）。
    void ApplyToGame();

    /// Tier の名前（ファイルに書く名前。"common" など）。
    const char* GetTierKey(MaterialTier tier);
    /// Tier の表示名（Debug 用。"Common" など）。
    const char* GetTierLabel(MaterialTier tier);
    /// Tier の名前（ゲームの画面に出す日本語。UTF-8。"コモン" など）。
    std::string GetTierName(MaterialTier tier);

    /// Debug の ImGui パネル「Game Master」（Planet／Materials／Stars／Rockets のタブ）。
    void DrawDebugUI();
}
