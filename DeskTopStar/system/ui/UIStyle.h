#pragma once
//==============================================================================
// UIStyle.h
//
//  UI の見た目の共通設定（画像・大きさ・色）。
//  各 UIElement はここの値を初期値として使い、必要なら UIElement ごとに変更する。
//==============================================================================

#include "../commontypes.h"

namespace UIStyle
{
    // ---- 板の画像（角丸の四角） ----------------------------------------------------
    /// ボタン・パネル・スライダーの板に使う画像（白い角丸の四角）
    inline constexpr const char* kBoxTexture = "assets/texture/BoxTex.png";
    /// BoxTex.png の角の丸みが収まる大きさ（画像のピクセル）。9 分割で描くときの角の切り取り幅
    inline constexpr float kBoxTextureCorner = 80.0f;

    // ---- ボタン ----------------------------------------------------------------
    inline constexpr float kButtonSize    = 32.0f;   ///< ボタンの大きさ（正方形）
    inline constexpr float kButtonCorner  = 8.0f;    ///< ボタンの角の丸み（画面のピクセル）
    inline constexpr float kButtonPadding = 5.0f;    ///< ボタンの縁からアイコンまでの余白

    inline const Color kButtonNormal   = Color(1.00f, 1.00f, 1.00f, 0.80f);  ///< 通常
    inline const Color kButtonHover    = Color(1.00f, 1.00f, 1.00f, 0.95f);  ///< カーソルが乗っている
    inline const Color kButtonPressed  = Color(0.78f, 0.78f, 0.78f, 0.95f);  ///< 押している
    inline const Color kButtonDisabled = Color(1.00f, 1.00f, 1.00f, 0.35f);  ///< 無効
    inline const Color kToggleOn       = Color(0.55f, 0.80f, 1.00f, 0.95f);  ///< 切り替えボタンがオン
    inline const Color kIconColor      = Color(1.00f, 1.00f, 1.00f, 1.00f);  ///< アイコン（画像の色のまま）
    inline const Color kIconDisabled   = Color(1.00f, 1.00f, 1.00f, 0.40f);  ///< 無効のときのアイコン

    inline constexpr float kButtonFontSize = 14.0f;                          ///< ボタンの文字の大きさ
    inline const Color kButtonText         = Color(0.15f, 0.15f, 0.18f, 1.00f);  ///< ボタンの文字（白い板の上で読める色）
    inline const Color kButtonTextDisabled = Color(0.15f, 0.15f, 0.18f, 0.40f);  ///< 無効のときのボタンの文字

    // ---- パネル ----------------------------------------------------------------
    inline constexpr float kPanelCorner = 10.0f;                              ///< パネルの角の丸み
    inline const Color kPanelColor      = Color(0.10f, 0.10f, 0.14f, 0.60f);  ///< パネルの色

    // ---- スライダー --------------------------------------------------------------
    inline const Color kSliderTrack = Color(1.00f, 1.00f, 1.00f, 0.35f);  ///< 溝
    inline const Color kSliderFill  = Color(0.55f, 0.80f, 1.00f, 0.95f);  ///< 溝の値まで塗る部分
    inline const Color kSliderKnob  = Color(1.00f, 1.00f, 1.00f, 1.00f);  ///< つまみ

    // ---- 色の調整 ----------------------------------------------------------------
    /// 調整色の初期値（白 = 元の色のまま）
    inline const Color kTintDefault = Color(1.00f, 1.00f, 1.00f, 1.00f);

    /// 色の掛け算（元の色 × 調整色）。調整色が白なら元の色のまま、白い画像なら調整色がそのまま出る
    inline Color Multiply(const Color& base, const Color& tint)
    {
        return Color(base.R() * tint.R(), base.G() * tint.G(), base.B() * tint.B(), base.A() * tint.A());
    }
}
