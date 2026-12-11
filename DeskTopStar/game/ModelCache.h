#pragma once
//==============================================================================
// ModelCache.h
//
//  読み込んだモデル（gmdl）を取っておく仕組み（全体で 1 つ）。
//  ・同じパスは 1 回だけ読み込み、2 回目からは取っておいたものを返す
//    （画面を切り替えるたびに読み直さないようにする）
//  ・読み込んだときに頂点の範囲（中心と一番長い辺）を測っておき、
//    モデルの原点や単位に左右されずに、中心を原点に置いて決めた大きさで描けるようにする
//  ・中身は shared_ptr で借りるだけ。Clear の後も、借りている中身が離すまでは消えない
//
//  使い方
//    auto model = ModelCache::Get("assets/model/xxx.gmdl");
//    Matrix4x4 world = model->GetFitMatrix(100.0f) * rotation * translation;
//    model->renderer->DrawPbr();
//==============================================================================

#include <memory>
#include <string>
#include "../system/commontypes.h"

class CGmdlMesh;
class CGmdlMeshRenderer;

/// 読み込んだモデル 1 つ
struct CachedModel
{
    CachedModel();
    ~CachedModel();

    CachedModel(const CachedModel&) = delete;
    CachedModel& operator=(const CachedModel&) = delete;

    std::unique_ptr<CGmdlMesh>         mesh;
    std::unique_ptr<CGmdlMeshRenderer> renderer;
    Vector3 center{};          ///< 頂点の範囲の中心（モデルの座標）
    float   extent = 1.0f;     ///< 頂点の範囲の、一番長い辺の長さ

    /// 中心を原点に移し、一番長い辺を size にする行列（この後に回転・移動を掛ける）
    Matrix4x4 GetFitMatrix(float size) const;
};

namespace ModelCache
{
    /// モデルを返す（初めてなら読み込む）。読めなければ nullptr を返し、理由を error に入れる
    /// （読めなかったものは取っておかないので、直してから呼べば読み直す）
    std::shared_ptr<const CachedModel> Get(const std::string& path, std::string* error = nullptr);
    /// 先に読み込んでおく（画面を開いたときに読み込みで止まらないように）
    void Preload(const std::string& path);
    /// 取っておいたモデルをすべて捨てる（Renderer::Dispose の前に呼ぶ）
    void Clear();
}
