#include "Curve.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr float kMinGap = 1e-4f;   // 隣の点との x の最小の差（0 で割らないため）。
}

Curve::Curve()
    : Curve({ { 0.0f, 0.0f }, { 1.0f, 1.0f } })
{
}

Curve::Curve(const std::vector<CurvePoint>& points)
{
    SetPoints(points);
}

void Curve::SetPoints(const std::vector<CurvePoint>& points)
{
    m_Points = points;
    for (CurvePoint& p : m_Points)
    {
        p.x = std::clamp(p.x, 0.0f, 1.0f);
        p.y = std::clamp(p.y, 0.0f, 1.0f);
    }
    std::sort(m_Points.begin(), m_Points.end(), [](const CurvePoint& a, const CurvePoint& b) { return a.x < b.x; });

    // 両端の点がなければ、いちばん近い点の値で足す（空なら 0〜1 の直線）。
    if (m_Points.empty())
    {
        m_Points = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
    }
    if (m_Points.front().x > 0.0f)
    {
        m_Points.insert(m_Points.begin(), CurvePoint{ 0.0f, m_Points.front().y });
    }
    if (m_Points.back().x < 1.0f)
    {
        m_Points.push_back(CurvePoint{ 1.0f, m_Points.back().y });
    }

    // 同じ x の点が並ぶと傾きが求められないので、少しだけずらす（端の点は動かさない）。
    for (size_t i = 1; i + 1 < m_Points.size(); ++i)
    {
        m_Points[i].x = std::clamp(m_Points[i].x, m_Points[i - 1].x + kMinGap, 1.0f - kMinGap);
    }

    ComputeTangents();
}

void Curve::ComputeTangents()
{
    const size_t n = m_Points.size();
    m_Tangents.assign(n, 0.0f);
    if (n < 2)
    {
        return;
    }

    // 区間ごとの傾き（直線で結んだときの傾き）。
    std::vector<float> secants(n - 1);
    for (size_t i = 0; i + 1 < n; ++i)
    {
        const float dx = (std::max)(m_Points[i + 1].x - m_Points[i].x, kMinGap);
        secants[i] = (m_Points[i + 1].y - m_Points[i].y) / dx;
    }

    // 点の傾き：端は隣の区間の傾き、間は両側の区間の平均。ただし両側で上り下りが変わる点（山・谷）は 0。
    m_Tangents[0]     = secants[0];
    m_Tangents[n - 1] = secants[n - 2];
    for (size_t i = 1; i + 1 < n; ++i)
    {
        m_Tangents[i] = (secants[i - 1] * secants[i] <= 0.0f) ? 0.0f : (secants[i - 1] + secants[i]) * 0.5f;
    }

    // はみ出さないよう、傾きが区間の傾きの 3 倍を超えないように抑える（Fritsch–Carlson の条件）。
    for (size_t i = 0; i + 1 < n; ++i)
    {
        if (std::fabs(secants[i]) < 1e-6f)
        {
            m_Tangents[i]     = 0.0f;   // 平らな区間は、両端の傾きも 0 にして平らなままにする
            m_Tangents[i + 1] = 0.0f;
            continue;
        }
        const float a = m_Tangents[i] / secants[i];
        const float b = m_Tangents[i + 1] / secants[i];
        const float s = a * a + b * b;
        if (s > 9.0f)
        {
            const float t = 3.0f / std::sqrt(s);
            m_Tangents[i]     = t * a * secants[i];
            m_Tangents[i + 1] = t * b * secants[i];
        }
    }
}

float Curve::Evaluate(float x) const
{
    if (m_Points.empty())
    {
        return 0.0f;
    }
    if (x <= m_Points.front().x)
    {
        return m_Points.front().y;
    }
    if (x >= m_Points.back().x)
    {
        return m_Points.back().y;
    }

    // x が入っている区間を探す（点の数は少ないので前から順に見る）。
    size_t i = 0;
    while (i + 2 < m_Points.size() && x > m_Points[i + 1].x)
    {
        ++i;
    }
    const CurvePoint& p0 = m_Points[i];
    const CurvePoint& p1 = m_Points[i + 1];
    const float h = (std::max)(p1.x - p0.x, kMinGap);
    const float t = (x - p0.x) / h;

    // 3 次エルミート補間（両端の値と傾きから、間をなめらかにつなぐ）。
    const float t2  = t * t;
    const float t3  = t2 * t;
    const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
    const float h10 = t3 - 2.0f * t2 + t;
    const float h01 = -2.0f * t3 + 3.0f * t2;
    const float h11 = t3 - t2;
    const float y   = h00 * p0.y + h10 * h * m_Tangents[i] + h01 * p1.y + h11 * h * m_Tangents[i + 1];
    return std::clamp(y, 0.0f, 1.0f);
}
