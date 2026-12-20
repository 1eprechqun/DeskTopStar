#pragma once
//==============================================================================
// IdleProgress.h
//
//  時間で進む「放置の要素」（自分の星・ロケットの派遣・技術の開放・素材の投入など）の共通の形と、
//  それをまとめて進める IdleProgressManager。
//  要素は IIdleProgress を継承し、IdleProgressManager::Register で登録する。登録すると次の 3 つがそろう。
//    ・毎フレームの更新    ：IdleProgressManager::Update → Advance
//    ・閉じていた間の進み  ：IdleProgressManager::AdvanceOffline → BeginOffline / AdvanceOffline（10 秒ずつ）/ EndOffline
//                            全部の要素が IsFinished になったら、区切って進めるのを打ち切る。
//    ・セーブ              ：GetSaveKey が空でなければ SaveData に登録する（WriteSave / ReadSave。
//                            セーブに値がなければ StartNew）
//  新しい放置の要素を足すときは、IIdleProgress を継承したクラスを作って Register するだけでよい。
//
//  使い方
//    IdleProgressManager::Register(PlanetProgress::Get());   // gameinit（SaveData::Load の後）
//    IdleProgressManager::Update(deltaTime);                  // gameupdate で毎フレーム 1 回
//    IdleProgressManager::AdvanceOffline(seconds);            // 閉じていた間（SaveData::ApplyOfflineProgress から）
//==============================================================================

#include <cstdint>
#include <string>
#include "../system/external/nlohmann/json.hpp"

/**
 * @brief 時間で進む放置の要素の共通の形です。
 */
class IIdleProgress
{
public:
    virtual ~IIdleProgress() = default;

    /// 名前（Debug の一覧に出す）。
    virtual const char* GetName() const = 0;
    /// 毎フレーム、seconds 秒進める（IdleProgressManager が 0.1 秒までに抑えて渡す）。
    virtual void Advance(float seconds) = 0;

    // ---- 閉じていた間の進み ----------------------------------------------------------
    /// 進める前に 1 回呼ばれる。totalSeconds は進める合計（計算 1 回で進められるものは、ここで進めてよい）。
    virtual void BeginOffline(float /*totalSeconds*/) {}
    /// 区切った時間（最大 10 秒）ぶん進める。初期値は Advance と同じ。重い処理は EndOffline まで後回しにしてよい。
    virtual void AdvanceOffline(float seconds) { Advance(seconds); }
    /// 進めた後に 1 回呼ばれる（後回しにした重い処理をここで行う）。
    virtual void EndOffline() {}
    /// これ以上進めても変わらないか（全部の要素が true になったら、区切って進めるのを打ち切る）。
    virtual bool IsFinished() const { return false; }

    // ---- セーブ（キーが空ならセーブしない）-------------------------------------------
    /// SaveData のキー（"planet" など）。
    virtual std::string GetSaveKey() const { return {}; }
    /// 自分の値を section（空のオブジェクト）へ書く。
    virtual void WriteSave(nlohmann::json& /*section*/) const {}
    /// section から自分の値を読む。
    virtual void ReadSave(const nlohmann::json& /*section*/) {}
    /// セーブに値がなかったとき（新しく始めるとき）に呼ばれる。
    virtual void StartNew() {}
};

namespace IdleProgressManager
{
    /// 登録する（要素の持ち主は登録した側。全体で 1 つのものを、起動時に 1 回登録する）。
    /// セーブのキーがあれば SaveData にも登録し、セーブに値があれば ReadSave、なければ StartNew を呼ぶ。
    void Register(IIdleProgress& progress);
    /// 全部の要素を進める（gameupdate で毎フレーム 1 回。deltaTime は [us]、0.1 秒までに抑える）。
    void Update(uint64_t deltaTime);
    /// 閉じていた間の seconds 秒を 10 秒ずつ区切って、全部の要素に配る（全部終わったら打ち切る）。
    void AdvanceOffline(float seconds);
    /// Debug の ImGui パネル「Idle Progress」（登録された要素の名前・セーブのキー・終わっているか）。
    void DrawDebugUI();
}
