#pragma once
//==============================================================================
// UIOverrides.h
//
//  自前 UI の部品の調整（基準位置・ずらし量・大きさ・調整色）を、部品の名前ごとに持つ。
//  ・開発者用の設定ファイル（DeveloperSettings）から読んで表に入れる
//  ・UI を組み立て終わった後に Attach すると、名前の合う部品へ表の値を入れる
//    （そのとき、各部品にコードで決めた値を覚えさせる。Reset で戻すため）
//  ・Debug の UI Editor で変えた値は、保存の前に CollectFromCanvases で表へ集める
//    （コードで決めた値と違う項目だけを持つ）
//  名前（SetName）のない部品は対象外。名前はほかの部品と重ならないようにすること。
//==============================================================================

#include <array>
#include <map>
#include <optional>
#include <string>
#include "UIElement.h"

class UICanvas;

/**
 * @brief 部品 1 つぶんの調整です（書かれている項目だけを上書きする）。
 */
struct UIElementOverride
{
    std::optional<UIAnchor>             anchor;   ///< 基準位置
    std::optional<std::array<float, 2>> offset;   ///< ずらし量（x, y）
    std::optional<std::array<float, 2>> size;     ///< 大きさ（w, h）
    std::map<std::string, Color>        colors;   ///< 色の調整項目名 → 調整色

    bool IsEmpty() const { return !anchor && !offset && !size && colors.empty(); }
};

namespace UIOverrides
{
    using Table = std::map<std::string, UIElementOverride>;

    /// 調整の表（部品の名前 → 調整）
    Table& GetTable();

    /// 組み立て終わった UI に表の値を入れ、保存・戻しの対象として登録する
    void Attach(UICanvas& canvas);
    /// 登録を外す（UICanvas を破棄する前に呼ぶ）
    void Detach(UICanvas& canvas);

    /// 登録された UI の今の値を表へ集める（保存の前に呼ぶ。ここにない部品の値は表に残す）
    void CollectFromCanvases();
    /// 登録された UI を、コードで決めた値に戻してから表の値を入れ直す（表を読み直した後に呼ぶ）
    void ReapplyToCanvases();

    /// 基準位置の名前（"TopLeft" など）
    const char* AnchorToString(UIAnchor anchor);
    /// 名前から基準位置を求める。知らない名前なら false
    bool AnchorFromString(const std::string& text, UIAnchor& anchor);
    /// 基準位置の名前の一覧（UIAnchor の順。9 個）
    const char* const* GetAnchorNames();
}
