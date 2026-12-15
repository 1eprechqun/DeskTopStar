#pragma once
//==============================================================================
// PlanetMesh.h
//
//  星の形に使う球のメッシュ（icosphere）。
//  正二十面体の各三角形を 4 つに分ける処理を subdivision 回くり返し、頂点を半径 1 の球面へ押し出す。
//  UV 球（CSphereMesh）と違って頂点がほぼ均等に並ぶので、極だけ細かくなることがない
//  （地形のノイズや、木を置く場所の計算が場所によって偏らない）。
//
//  頂点の位置・色・法線は Planet が書き込む。このクラスは形（頂点の向き・三角形・隣の頂点）だけを作る。
//==============================================================================

#include <cstdint>
#include <vector>
#include "../system/CMesh.h"

class PlanetMesh : public CMesh
{
public:
    /**
     * @brief icosphere を作ります。
     * @param subdivision 三角形を分ける回数（0〜6）。頂点の数は 10 × 4^n + 2（5 なら 10,242）。
     * @details 作った後の頂点は、位置＝向き（半径 1）・法線＝向き・色＝白。
     */
    void Build(int subdivision);

    /// 頂点の向き（半径 1 の球面上の位置）。頂点の番号は GetVertices と同じ。
    const std::vector<Vector3>& GetDirections() const { return m_Directions; }
    /// 頂点ごとの、辺でつながっている隣の頂点の番号。
    const std::vector<std::vector<uint32_t>>& GetNeighbors() const { return m_Neighbors; }

    /// 頂点を書き換えるための参照（CMesh::m_vertices は protected なので、ここから渡す）。
    std::vector<VERTEX_3D>& EditVertices() { return m_vertices; }

private:
    std::vector<Vector3>               m_Directions;
    std::vector<std::vector<uint32_t>> m_Neighbors;
};
