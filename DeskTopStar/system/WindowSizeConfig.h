#pragma once
//==============================================================================
// WindowSizeConfig.h
//
//  ウィンドウの大きさの設定（全体で 1 つ。static）。
//  ウィンドウの種類（種類名）ごとに、最小・最大サイズと、ユーザーが選んだ大きさ（0〜100%）を持つ。
//  大きさは最小〜最大の間を割合で決め、上端・横の中心を基準に変える。
//  最小・最大は表示スケール 100% のときの値で持ち、実際の大きさはウィンドウのあるモニターの
//  拡大率を掛けて決める（作業領域より大きくなるときは、縦横比を保って作業領域に収める）。
//
//  使い方
//    DeveloperSettings::Load();                              // ファイルの値を先に読む（DeveloperSettings.h）
//    WindowSizeConfig::RegisterType("Main", spec, 50.0f);   // コードの初期値を登録（ファイルの値があればそちらを使う）
//    WindowSizeConfig::CalcSize("Main", w, h);               // 生成時の大きさを求める
//    WindowSizeConfig::SetPercent("Main", 70.0f);            // 大きさを変える
//    WindowSizeConfig::ApplyTo(window);                      // ウィンドウへ反映する
//==============================================================================

#include <cstdint>
#include <string>
#include <vector>

class CWindow;

/**
 * @brief ウィンドウの種類ごとの大きさの範囲です（開発者が決める値）。
 */
struct WindowSizeSpec
{
    uint32_t minWidth   = 0;      ///< 最小の横幅（クライアント領域）
    uint32_t minHeight  = 0;      ///< 最小の縦幅
    uint32_t maxWidth   = 0;      ///< 最大の横幅
    uint32_t maxHeight  = 0;      ///< 最大の縦幅
    bool     keepAspect = true;   ///< Debug で編集するときに縦横比を保つか
};

class WindowSizeConfig
{
public:
    /// 大きさの下限（ピクセル）。これより小さい最小サイズは使わない
    static constexpr uint32_t kMinimumSize = 64;

    /// 種類のコードの初期値を登録する。
    /// 範囲・大きさがまだ入っていなければ初期値を入れる（ファイルから読んだ値があれば、そちらを残す）
    static void RegisterType(const std::string& typeName, const WindowSizeSpec& spec, float defaultPercent);
    /// ファイルから読んだ範囲を入れる（登録の前でもよい。値は補正してから入れる）
    static void LoadSpec(const std::string& typeName, const WindowSizeSpec& spec);
    /// ファイルから読んだ大きさ（%）を入れる（登録の前でもよい。0〜100% に収める）
    static void LoadPercent(const std::string& typeName, float percent);
    /// 範囲をコードの初期値に戻す（登録されていなければ何もしない）
    static void ResetSpecToDefault(const std::string& typeName);

    /// 開発者用の設定ファイル（Release に同梱する）へ保存するか（初期値は保存する）。
    /// Debug でだけ使う種類（確認用のウィンドウなど）は false にする
    static void SetSavedToFile(const std::string& typeName, bool saved);
    static bool IsSavedToFile(const std::string& typeName);

    /// 範囲を持っている種類か
    static bool HasType(const std::string& typeName);
    /// 範囲を持っている種類の名前の一覧（名前の順）
    static std::vector<std::string> GetTypeNames();

    /// 大きさの範囲（持っていなければ nullptr）
    static const WindowSizeSpec* GetSpec(const std::string& typeName);
    /// 大きさの範囲を変える（値は補正してから入れる）
    static void SetSpec(const std::string& typeName, const WindowSizeSpec& spec);

    /// 大きさ（0〜100%。持っていなければ 0）
    static float GetPercent(const std::string& typeName);
    /// 大きさを変える（0〜100% に収める）。ウィンドウへの反映は ApplyTo で行う
    static void SetPercent(const std::string& typeName, float percent);

    /// 範囲と割合から大きさを計算する（横・縦それぞれ 最小 +（最大 − 最小）× 割合）。表示スケール 100% のときの大きさ
    static void CalcSize(const WindowSizeSpec& spec, float percent, uint32_t& width, uint32_t& height);
    /// 種類の今の設定から大きさを計算する（表示スケール 100% のときの大きさ）。範囲を持っていなければ false
    static bool CalcSize(const std::string& typeName, uint32_t& width, uint32_t& height);

    /// 100% のときの大きさ（width・height）に拡大率を掛ける。
    /// maxWidth・maxHeight（作業領域の大きさ。0 なら制限なし）より大きくなるときは、縦横比を保って収める
    static void ScaleSize(float scale, uint32_t maxWidth, uint32_t maxHeight, uint32_t& width, uint32_t& height);
    /// 種類の今の設定から、拡大率と作業領域の大きさに合わせた大きさを計算する。範囲を持っていなければ false
    static bool CalcScaledSize(const std::string& typeName, float scale, uint32_t maxWidth, uint32_t maxHeight,
                               uint32_t& width, uint32_t& height);
    /// ウィンドウの種類の今の設定から、ウィンドウのあるモニターの拡大率・作業領域に合わせた大きさを計算する。
    /// 範囲を持っていなければ false
    static bool CalcSizeForWindow(const CWindow& window, uint32_t& width, uint32_t& height);
    /// 画面上の点（スクリーン座標）にあるモニター（なければ一番近いモニター）の拡大率と作業領域の大きさ。
    /// ウィンドウを作る前に、出す位置のモニターに合わせた大きさを求めるのに使う
    static void GetMonitorMetrics(int x, int y, float& scale, uint32_t& workWidth, uint32_t& workHeight);

    /// ウィンドウの種類の今の設定で、ウィンドウの大きさを変える（上端・横の中心を基準）。
    /// 大きさはウィンドウのあるモニターの拡大率・作業領域に合わせる（CalcSizeForWindow）。
    /// 種類の範囲を持っていなければ何もせず false
    static bool ApplyTo(CWindow& window);

    /// 範囲を補正する（下限より小さくしない・最小が最大を超えない）
    static WindowSizeSpec Sanitize(const WindowSizeSpec& spec);
};
