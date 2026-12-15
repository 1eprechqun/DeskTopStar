#pragma once
//==============================================================================
// ModelCache.h
//
//  読み込んだ gmdl をパスごとに取っておく（ゲーム全体で 1 つ）。
//  ・初めての Get で読み込み、2 回目からは同じものを返す。IWindowContent を切り替えるたびに
//    読み直す（ファイル読み込み・テクスチャのデコード・バッファ作成）のを避けるため。
//  ・読み込んだときに頂点を 1 回だけ調べて AABB を求め、中心と一番長い辺を覚えておく。
//    モデルごとに原点や大きさの単位が違っても、GetFitMatrix で中心と大きさをそろえて置ける。
//  ・使う側は shared_ptr<const CachedModel> で持つ。Clear した後も、使っている所があるうちは消えない。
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

/// 取っておいたモデル 1 つ。
struct CachedModel
{
    // CGmdlMesh などは前方宣言だけなので、ヘッダーでは破棄の仕方が分からない。
    // そのためコンストラクタ・デストラクタは .cpp に書いている。
    CachedModel();
    ~CachedModel();

    CachedModel(const CachedModel&) = delete;
    CachedModel& operator=(const CachedModel&) = delete;

    std::unique_ptr<CGmdlMesh>         mesh;
    std::unique_ptr<CGmdlMeshRenderer> renderer;
    Vector3 boundsMin{};       ///< AABB の最小の角（モデルの座標）。
    Vector3 boundsMax{};       ///< AABB の最大の角（モデルの座標）。
    Vector3 center{};          ///< AABB の中心（モデルの座標）。
    float   extent = 1.0f;     ///< AABB の一番長い辺の長さ（モデルの座標）。

    /// AABB の中心を原点へ動かし、一番長い辺が size になるよう拡大縮小する行列。回転・移動はこの後に掛ける。
    Matrix4x4 GetFitMatrix(float size) const;
};

namespace ModelCache
{
    /**
     * @brief モデルを返します（まだ読み込んでいなければ読み込んで取っておく）。
     * @param path  gmdl のパス（UTF-8。作業フォルダからの相対パスでよい）。
     * @param error 失敗したときの理由を入れる（nullptr でもよい）。成功したら空にする。
     * @return 失敗したら nullptr。失敗したものは取っておかないので、ファイルを直せば次の Get で読み直す。
     */
    std::shared_ptr<const CachedModel> Get(const std::string& path, std::string* error = nullptr);
    /// 先に読み込んでおく。画面を初めて開いたときに、読み込みで一瞬止まらないようにするため。
    void Preload(const std::string& path);
    /// 取っておいたモデルをすべて捨てる。Renderer::Dispose より前に呼ぶこと。
    void Clear();
}
