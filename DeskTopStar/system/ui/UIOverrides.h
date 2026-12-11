#pragma once
//==============================================================================
// UIOverrides.h
//
//  UIElement の調整（基準位置・ずらし量・大きさ・調整色、UIText の文字・文字の大きさ・揃え方）を、
//  UIElement の名前ごとに持つ。
//  ・開発者用の設定ファイル（DeveloperSettings）から読んで表に入れる
//  ・UI を組み立て終わった後に Attach すると、名前の合う UIElement へ表の値を入れる
//    （そのとき、各 UIElement にコードで決めた値を覚えさせる。Reset で戻すため）
//  ・Debug の UI Editor で変えた値は、保存の前に CollectFromCanvases で表へ集める
//    （コードで決めた値と違う項目だけを持つ）
//  名前（SetName）のない UIElement は対象外。
//  同じ名前の UIElement が複数あるとき（ウィンドウごとに作る簡易設定 UI など）は、1 つの UIElement の写しとして扱う。
//  UI Editor で 1 つを変えると、同じ名前の全 UIElement へすぐ同じ値が入る（ウィンドウごとに値を変えたい UIElement は、別の名前にする）。
//==============================================================================

#include <array>
#include <map>
#include <optional>
#include <string>
#include "UIElement.h"
#include "UIText.h"

class UICanvas;

/**
 * @brief UIElement 1 つぶんの調整です（書かれている項目だけを上書きする）。
 */
struct UIElementOverride
{
    std::optional<UIAnchor>             anchor;   ///< 基準位置
    std::optional<std::array<float, 2>> offset;   ///< ずらし量（x, y）
    std::optional<std::array<float, 2>> size;     ///< 大きさ（w, h）
    std::map<std::string, Color>        colors;   ///< 色の調整項目名 → 調整色
    std::optional<std::string>          text;     ///< 表示する文字（UTF-8。UIText で、書き換えを許可した UIElement だけ）
    std::optional<float>                fontSize; ///< 文字の大きさ（UIText）
    std::optional<UIText::Align>        align;    ///< 揃え方（UIText）

    bool IsEmpty() const
    {
        return !anchor && !offset && !size && colors.empty() && !text && !fontSize && !align;
    }
};

namespace UIOverrides
{
    using Table = std::map<std::string, UIElementOverride>;

    /// 調整の表（UIElement の名前 → 調整）
    Table& GetTable();

    /// 組み立て終わった UI に表の値を入れ、保存・戻しの対象として登録する
    void Attach(UICanvas& canvas);
    /// 登録を外す（UICanvas を破棄する前に呼ぶ）
    void Detach(UICanvas& canvas);

    /// UI Editor で UIElement の値を変えたときに呼ぶ。同じ名前の UIElement（ほかのウィンドウの簡易設定 UI など）へ
    /// すぐ同じ値を写し、表も更新する（この後に開いたウィンドウにも同じ値が入るように）
    void OnElementEdited(UIElement& element);

    /// 登録された UI の今の値を表へ集める（保存の前に呼ぶ。ここにない UIElement の値は表に残す）。
    /// 同じ名前の UIElement が複数あるときは、1 つでもコードの値から変わっていれば、その値を残す
    void CollectFromCanvases();
    /// 登録された UI を、コードで決めた値に戻してから表の値を入れ直す（表を読み直した後に呼ぶ）
    void ReapplyToCanvases();

    /// この名前の調整を開発者用の設定ファイルへ保存するか。
    /// 登録された UI で、保存しない印（UIElement::SetSavedToFile(false)）の付いた UIElement の名前なら false
    /// （表には残すので、実行中は今まで通り同じ名前の UIElement へ入る）
    bool IsSavedToFile(const std::string& name);

    /// 基準位置の名前（"TopLeft" など）
    const char* AnchorToString(UIAnchor anchor);
    /// 名前から基準位置を求める。知らない名前なら false
    bool AnchorFromString(const std::string& text, UIAnchor& anchor);
    /// 基準位置の名前の一覧（UIAnchor の順。9 個）
    const char* const* GetAnchorNames();
}
