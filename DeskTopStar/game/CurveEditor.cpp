#include "CurveEditor.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kPointRadius = 5.0f;    // 点を描く半径（ピクセル）。
    constexpr float kPickRadius  = 8.0f;    // 点をつかめる距離（ピクセル）。
    constexpr int   kSegments    = 64;      // カーブを描くときの区切りの数。
    constexpr int   kGridLines   = 4;       // 格子の区切り（4 で 0.25 ごと）。

    // 編集中の状態（ID ごとに 1 つ。同時に操作できるのは 1 つだけなので、つかんでいる点の ID と番号を覚えておく）。
    ImGuiID g_dragId       = 0;
    int     g_dragIndex    = -1;
    ImGuiID g_selectedId   = 0;
    int     g_selectedIndex = -1;
}

bool CurveEditor::Draw(const char* id, Curve& curve, float width, float height)
{
    ImGui::PushID(id);
    const ImGuiID myId = ImGui::GetID("curve");

    if (width <= 0.0f)
    {
        width = ImGui::GetContentRegionAvail().x;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(width, height);
    ImGui::InvisibleButton("canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();

    // カーブの座標（0〜1。上が 1）と、画面の座標の変換。
    auto toScreen = [&](float x, float y) { return ImVec2(origin.x + x * size.x, origin.y + (1.0f - y) * size.y); };
    auto toCurve  = [&](const ImVec2& p)
    {
        return CurvePoint{ std::clamp((p.x - origin.x) / size.x, 0.0f, 1.0f),
                           std::clamp(1.0f - (p.y - origin.y) / size.y, 0.0f, 1.0f) };
    };

    std::vector<CurvePoint> points = curve.GetPoints();
    bool changed = false;

    // ---- マウスの操作 ----
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    int hoveredPoint = -1;
    for (int i = 0; i < static_cast<int>(points.size()); ++i)
    {
        const ImVec2 p  = toScreen(points[i].x, points[i].y);
        const float  dx = p.x - mouse.x;
        const float  dy = p.y - mouse.y;
        if (dx * dx + dy * dy <= kPickRadius * kPickRadius)
        {
            hoveredPoint = i;
        }
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hoveredPoint >= 0)
    {
        g_dragId = myId;           // 点をつかむ
        g_dragIndex = hoveredPoint;
        g_selectedId = myId;
        g_selectedIndex = hoveredPoint;
    }
    if (g_dragId == myId && g_dragIndex >= 0 && g_dragIndex < static_cast<int>(points.size()))
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            // 両端の点は x を動かさない。間の点は、隣の点を追い越さない範囲で動かす。
            CurvePoint next = toCurve(mouse);
            const int last = static_cast<int>(points.size()) - 1;
            if (g_dragIndex == 0)         { next.x = 0.0f; }
            else if (g_dragIndex == last) { next.x = 1.0f; }
            else { next.x = std::clamp(next.x, points[g_dragIndex - 1].x + 0.01f, points[g_dragIndex + 1].x - 0.01f); }
            if (next.x != points[g_dragIndex].x || next.y != points[g_dragIndex].y)
            {
                points[g_dragIndex] = next;
                changed = true;
            }
        }
        else
        {
            g_dragId = 0;          // 離した
            g_dragIndex = -1;
        }
    }
    else if (hovered && hoveredPoint < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        // 点を足す（x の順番の位置へ入れる）
        const CurvePoint added = toCurve(mouse);
        auto it = std::upper_bound(points.begin(), points.end(), added.x, [](float x, const CurvePoint& p) { return x < p.x; });
        g_selectedIndex = static_cast<int>(it - points.begin());
        g_selectedId = myId;
        points.insert(it, added);
        changed = true;
    }
    else if (hovered && hoveredPoint > 0 && hoveredPoint < static_cast<int>(points.size()) - 1 &&
             ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        points.erase(points.begin() + hoveredPoint);   // 点を消す（両端は消さない）
        if (g_selectedId == myId)
        {
            g_selectedIndex = -1;
        }
        changed = true;
    }

    if (changed)
    {
        curve.SetPoints(points);
        points = curve.GetPoints();
    }

    // ---- 描画：背景・格子・カーブ・点 ----
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(30, 30, 36, 255));
    for (int i = 1; i < kGridLines; ++i)
    {
        const float f = static_cast<float>(i) / static_cast<float>(kGridLines);
        draw->AddLine(toScreen(f, 0.0f), toScreen(f, 1.0f), IM_COL32(70, 70, 80, 255));
        draw->AddLine(toScreen(0.0f, f), toScreen(1.0f, f), IM_COL32(70, 70, 80, 255));
    }
    draw->AddRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(110, 110, 120, 255));

    ImVec2 prev = toScreen(0.0f, curve.Evaluate(0.0f));
    for (int s = 1; s <= kSegments; ++s)
    {
        const float  x   = static_cast<float>(s) / static_cast<float>(kSegments);
        const ImVec2 cur = toScreen(x, curve.Evaluate(x));
        draw->AddLine(prev, cur, IM_COL32(120, 200, 255, 255), 2.0f);
        prev = cur;
    }
    for (int i = 0; i < static_cast<int>(points.size()); ++i)
    {
        const bool  selected = (g_selectedId == myId && g_selectedIndex == i);
        const ImU32 color    = selected ? IM_COL32(255, 210, 60, 255) : (i == hoveredPoint ? IM_COL32(255, 255, 255, 255) : IM_COL32(200, 200, 200, 255));
        draw->AddCircleFilled(toScreen(points[i].x, points[i].y), kPointRadius, color);
    }

    // ---- 選んでいる点の数値の欄 ----
    if (g_selectedId == myId && g_selectedIndex >= 0 && g_selectedIndex < static_cast<int>(points.size()))
    {
        CurvePoint p = points[g_selectedIndex];
        const int last = static_cast<int>(points.size()) - 1;
        bool edited = false;
        if (g_selectedIndex == 0 || g_selectedIndex == last)
        {
            ImGui::Text("x %.3f (fixed)", p.x);
        }
        else
        {
            // 隣の点を追い越さない範囲だけ動かせる（並び順が変わって、選んでいる点が入れ替わらないように）。
            edited |= ImGui::SliderFloat("x", &p.x, points[g_selectedIndex - 1].x + 0.01f, points[g_selectedIndex + 1].x - 0.01f, "%.3f");
        }
        edited |= ImGui::SliderFloat("y", &p.y, 0.0f, 1.0f, "%.3f");
        if (edited)
        {
            points[g_selectedIndex] = p;
            curve.SetPoints(points);
            changed = true;
        }
    }
    ImGui::TextDisabled("Drag: move  Double-click: add  Right-click: remove");

    ImGui::PopID();
    return changed;
}
