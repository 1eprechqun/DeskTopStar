#pragma once
//==============================================================================
// RocketFleet.h
//
//  小型ロケット（全体で 1 つ。放置の要素 IIdleProgress）。
//  ・持っている機数は、マスターデータの「初めの機数」（GameMaster の rockets.startRockets）。
//    増やすのはステーションの強化（後の手順）。ロケットごとの性能の差はない。
//  ・1 機ごとに 待機中 → 派遣中（行き先の星・残り時間）→ 帰還待ち（受け取りを待つ）→ 待機中 と移る。
//      派遣：Dispatch（待機中のロケットから自動で 1 機選ぶ。時間は星の dispatchMinutes）。
//      受け取り：Collect（その星で帰還待ちのロケットを 1 機、待機中に戻す。素材を抽選して Inventory に足す）。
//  ・素材の抽選：素材の個数（星の materialMin〜Max）を決めてから、1 個ずつ星の Tier の出やすさで Tier を決め、
//    その Tier の素材（ギアでないもの）から 1 つ選ぶ。ギアも同じように個数（gearMin〜Max）を決め、1 個ずつ Tier を決める。
//  ・IdleProgressManager に登録するので、毎フレームの進み・閉じていた間の進み・セーブ（キー "rockets"）がそろう。
//
//    "rockets": {
//      "list": [ { "state": "traveling", "star": "star_1", "remaining": 812.5, "total": 900.0 } ]
//    }
//
//  使い方
//    IdleProgressManager::Register(RocketFleet::Get());   // gameinit（GameMaster::Load の後）
//    RocketFleet::Get().Dispatch("star_1");
//==============================================================================

#include <random>
#include <string>
#include <vector>
#include "IdleProgress.h"
#include "Inventory.h"

/// ロケットの状態。
enum class RocketState
{
    Idle,        ///< 待機中（派遣できる）
    Traveling,   ///< 派遣中（星へ行って素材を集めている）
    Arrived,     ///< 帰還待ち（派遣が終わり、受け取りを待っている）
};

/// ロケット 1 機。
struct Rocket
{
    RocketState state            = RocketState::Idle;
    std::string starId;                 ///< 行き先の星（GameMaster の StarDef::id）。待機中は空。
    float       remainingSeconds = 0.0f;   ///< 派遣の残り時間 [s]
    float       totalSeconds     = 0.0f;   ///< 派遣にかかる時間 [s]

    /// 進んだ割合（0〜1）。帰還待ちは 1。
    float GetProgress() const;
};

class RocketFleet : public IIdleProgress
{
public:
    /// 全体で 1 つのロケットの一覧。
    static RocketFleet& Get();

    /// ロケットの一覧。
    const std::vector<Rocket>& GetRockets() const { return m_Rockets; }
    /// 待機中のロケットの数。
    int CountIdle() const;
    /// ロケットの強化の段階（星へ行けるかを決める）。強化はステーションの強化（後の手順）で作るので、今は 0。
    int GetLevel() const { return 0; }

    /// 待機中のロケットを 1 機、星へ派遣する。待機中がない・星がない・強化が足りないときは false。
    bool Dispatch(const std::string& starId);
    /// その星で帰還待ちのロケットを 1 機受け取り、待機中に戻す。帰還待ちがなければ false。
    /// 素材を抽選して Inventory に足す。受け取った素材は outItems にも入れる（いらなければ nullptr）。
    bool Collect(const std::string& starId, std::vector<ItemCount>* outItems = nullptr);

    // ---- IIdleProgress ----
    const char* GetName() const override { return "Rockets"; }
    void Advance(float seconds) override;
    bool IsFinished() const override;   // 派遣中のロケットがない

    std::string GetSaveKey() const override { return "rockets"; }
    void WriteSave(nlohmann::json& section) const override;
    void ReadSave(const nlohmann::json& section) override;
    void StartNew() override;           // 初めの機数の待機中のロケット

private:
    /// 機数が「初めの機数」より少なければ、待機中のロケットを足す。
    void EnsureStartCount();

    std::vector<Rocket> m_Rockets;
    std::mt19937        m_Random { std::random_device{}() };   ///< 素材の抽選に使う乱数
};
