#pragma once
//==============================================================================
// SaveData.h
//
//  ユーザーのセーブデータ（save.json）の読み書き。
//  ・保存先は settings.json と同じフォルダ（UserSettings の保存先の決まりに従う。書き込めないときは
//    ほかの場所へ逃がさず保存しない）。
//  ・セーブしたい側（星・素材・ロケットなど）が「キー・書く関数・読む関数」を RegisterSection で登録する。
//    起動時に読んだ中身は取っておき、登録された時点でその項目の読む関数を呼ぶ。
//  ・保存は終了時と、15 分ごと（実際の時刻で測る）。例外で落ちたときは保存しないので、
//    ファイルには最後の自動保存（なければ起動時のもの）が残る。
//  ・セーブがない・読めないときは、起動の最後に初期の値で保存しておく（読めなかったファイルは
//    save.broken.json へコピーしてから上書きする）。
//  ・閉じていた間の進み：時間で進むもの（星・ロケットなど）が「秒数ぶん進める関数」を RegisterOfflineAdvance で登録する。
//    起動の最後に ApplyOfflineProgress を呼ぶと、前回保存した時刻から今までの時間（最大 GetMaxOfflineSeconds）ぶん進める。
//  ・閉じていた間の上限と自動保存の間隔は、マスターデータ（GameMaster）から SetMaxOfflineSeconds・SetAutoSaveInterval で入れる。
//
//    {
//      "version": 1,
//      "savedAt": 1797318000,   // 保存した時刻（UNIX 時刻・秒）
//      "planet": { ... }        // 登録した項目（キーごと）
//    }
//
//  使い方
//    SaveData::Load();                  // gameinit（UserSettings::Initialize の後）
//    SaveData::RegisterSection(...);    // セーブしたい側が登録する
//    SaveData::SaveInitialIfNeeded();   // gameinit の最後
//    SaveData::ApplyOfflineProgress();  // gameinit の最後（全部の項目を登録した後）
//    SaveData::Update();                // gameupdate で毎フレーム（自動保存）
//    SaveData::Save();                  // gamedispose の最初
//==============================================================================

#include <cstdint>
#include <functional>
#include <string>
#include "../system/external/nlohmann/json.hpp"

namespace SaveData
{
    using WriteFunc = std::function<void(nlohmann::json& section)>;         ///< 自分の値を section（空のオブジェクト）へ書く。
    using ReadFunc  = std::function<void(const nlohmann::json& section)>;   ///< section から自分の値を読む。
    using AdvanceFunc = std::function<void(float seconds)>;                  ///< 閉じていた間の時間（秒）ぶん進める。

    /// save.json を読んで中身を取っておく（gameinit で 1 回）。ない・読めないときは false。
    bool Load();
    /// 項目を登録する。読んだ中身にこのキーがあれば、すぐに read を呼ぶ。同じキーを 2 回登録しないこと。
    void RegisterSection(const std::string& key, WriteFunc write, ReadFunc read);
    /// 起動の最後に呼ぶ（全部の項目を登録した後）。セーブがなかった・読めなかったときは、初期の値で保存する。
    void SaveInitialIfNeeded();
    /// 登録した全部の項目を書き出して保存する。失敗したら false。
    bool Save();
    /// 自動保存の時刻になっていれば保存する（gameupdate で毎フレーム）。
    void Update();

    /// 閉じていた間の時間ぶん進める関数を登録する（時間で進むものごとに 1 つ）。
    void RegisterOfflineAdvance(AdvanceFunc advance);
    /// 閉じていた間を進める時間の上限 [s]（初期値 8 時間。GameMaster から入れる）。
    void  SetMaxOfflineSeconds(float seconds);
    float GetMaxOfflineSeconds();
    /// 自動保存の間隔 [s]（初期値 15 分。GameMaster から入れる）。変えたときは、次の自動保存を今からこの間隔の後にする。
    void  SetAutoSaveInterval(float seconds);

    /// 起動の最後に呼ぶ（全部の項目を登録した後）。前回保存した時刻から今までの時間（0〜GetMaxOfflineSeconds）ぶん進める。
    /// セーブがなかった・読めなかったときは何もしない。PC の時計が戻っていて時間がマイナスのときも進めない。
    void ApplyOfflineProgress();
    /// 登録した関数で seconds 秒ぶん進める（Debug の確認用。上限なし）。
    void AdvanceOffline(float seconds);
    /// 起動時に進めた時間 [s]（Debug の表示用）。
    float GetAppliedOfflineSeconds();

    /// 起動時に読んだセーブの保存した時刻（UNIX 時刻・秒）。読めなかったときは 0。閉じていた間の進みに使う。
    int64_t GetLoadedSavedAt();
    /// 今の時刻（UNIX 時刻・秒）。
    int64_t GetNow();

    /// Debug の ImGui パネル「Save Data」。
    void DrawDebugUI();
}
