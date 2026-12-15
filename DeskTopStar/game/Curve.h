#pragma once
//==============================================================================
// Curve.h
//
//  0〜1 の範囲の点を結んだカーブ（横軸 x・縦軸 y とも 0〜1）。
//  点と点の間は単調な 3 次補間（Fritsch–Carlson）でつなぐ。
//  普通のスプライン（Catmull-Rom など）と違い、点の間で値が点より上・下にはみ出さないので、
//  「確率」や「割合」のように 0〜1 からはみ出してほしくない値に使える。
//
//  ・点は x の小さい順に並べて持つ。両端（x = 0 と x = 1）には必ず点がある
//  ・Evaluate の範囲の外（x < 0、x > 1）は、端の点の値を返す
//  ・点を変えたら SetPoints で渡し直す（傾きを計算し直すため）
//==============================================================================

#include <vector>

/// カーブの点。
struct CurvePoint
{
    float x = 0.0f;   ///< 横軸（0〜1）。
    float y = 0.0f;   ///< 縦軸（0〜1）。
};

class Curve
{
public:
    Curve();
    explicit Curve(const std::vector<CurvePoint>& points);

    /// 点を設定する。x で並べ替え、0〜1 に収め、両端の点がなければ足してから傾きを計算する。
    void SetPoints(const std::vector<CurvePoint>& points);
    const std::vector<CurvePoint>& GetPoints() const { return m_Points; }

    /// x での値（0〜1）。
    float Evaluate(float x) const;

private:
    /// 各点での傾きを計算する（Fritsch–Carlson：山や谷の点では傾きを 0 にし、はみ出さないように傾きを抑える）。
    void ComputeTangents();

    std::vector<CurvePoint> m_Points;
    std::vector<float>      m_Tangents;   // 点ごとの傾き（dy/dx）。
};
