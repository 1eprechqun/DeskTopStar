#include "Planet.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include "GameRender.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CSphereMesh.h"
#include "../system/CMeshRenderer.h"
#include "../system/CMaterial.h"

namespace
{
    constexpr int kDivisionX = 64;   // 経度方向の分割数。
    constexpr int kDivisionY = 32;   // 緯度方向の分割数。

    const Color kOceanColor = Color(0.16f, 0.36f, 0.72f, 1.0f);
    const Color kLandColor  = Color(0.32f, 0.58f, 0.30f, 1.0f);

    /// 球面上の位置から海か陸かの色を決める。経度・緯度の sin を重ねただけの簡単な模様（回っているのを見るため）。
    Color PatternColor(const Vector3& position)
    {
        const float longitude = std::atan2(position.z, position.x);
        const float latitude  = std::asin(std::clamp(position.y, -1.0f, 1.0f));
        const float land      = std::sin(longitude * 3.0f) * std::cos(latitude * 2.0f) + 0.35f * std::sin(longitude * 7.0f + latitude * 5.0f);
        return (land > 0.35f) ? kLandColor : kOceanColor;
    }
}

Planet::Planet() = default;

Planet::~Planet()
{
    Dispose();
}

void Planet::Init()
{
    Dispose();

    // 半径 1 の球を作り、頂点カラーに模様を入れてから頂点バッファを作る。
    m_Mesh = std::make_unique<CSphereMesh>();
    m_Mesh->Init(1.0f, Color(1.0f, 1.0f, 1.0f, 1.0f), kDivisionX, kDivisionY);

    std::vector<VERTEX_3D> vertices = m_Mesh->GetVertices();
    for (VERTEX_3D& v : vertices)
    {
        v.Diffuse = PatternColor(Vector3(v.Position.x, v.Position.y, v.Position.z));
    }
    m_Mesh->SetVertices(vertices);

    m_Renderer = std::make_unique<CMeshRenderer>();
    m_Renderer->Init(*m_Mesh);

    // 色は頂点カラーで決めるので MATERIAL は白。vertexLightingVS は環境光にも頂点カラー × Ambient を使うので、Ambient も白にする。
    MATERIAL material{};
    material.Ambient       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Specular      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.Emission      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.TextureEnable = FALSE;
    m_Material = std::make_unique<CMaterial>();
    m_Material->Create(material);
}

void Planet::Dispose()
{
    m_Material.reset();
    m_Renderer.reset();
    m_Mesh.reset();
}

void Planet::Draw(const Matrix4x4& world)
{
    if (!m_Renderer || !m_Material)
    {
        return;
    }
    CShader* shader = GameRender::GetVertexLightingShader();
    if (shader == nullptr)
    {
        return;
    }

    Matrix4x4 worldForGPU = world;   // Renderer::SetWorldMatrix は const でないポインタを受け取るので、コピーして渡す。
    Renderer::SetWorldMatrix(&worldForGPU);
    shader->SetGPU();
    m_Material->SetGPU();
    m_Renderer->Draw();
}
