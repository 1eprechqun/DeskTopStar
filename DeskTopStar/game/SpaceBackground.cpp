#include "SpaceBackground.h"

#include "GameRender.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CMesh.h"
#include "../system/CMeshRenderer.h"
#include "../system/CMaterial.h"
#include "../system/CTexture.h"

namespace
{
    /// 画像 1 枚を画面に並べるときの倍率（1 で画像の 1 ピクセル＝画面の 1 ピクセル。0.5 で半分の大きさ）。
    constexpr float kTileScale = 0.5f;
}

namespace SpaceBackgroundDetail
{
    /// 左上 (0,0)・右下 (1,1) の四角。ワールド行列で描画先の大きさに広げる。
    class QuadMesh : public CMesh
    {
    public:
        void Build()
        {
            m_vertices.clear();
            m_indices.clear();

            const Vector3 positions[4] = {
                Vector3(0.0f, 0.0f, 0.0f), Vector3(1.0f, 0.0f, 0.0f),
                Vector3(0.0f, 1.0f, 0.0f), Vector3(1.0f, 1.0f, 0.0f),
            };
            for (const Vector3& position : positions)
            {
                VERTEX_3D v{};
                v.Position = position;
                v.Normal   = Vector3(0.0f, 0.0f, -1.0f);
                v.Diffuse  = Color(1.0f, 1.0f, 1.0f, 1.0f);
                v.TexCoord = Vector2(0.0f, 0.0f);
                m_vertices.push_back(v);
            }
            m_indices = { 0u, 1u, 2u,   2u, 1u, 3u };
        }

        /// UV の最大値を変える（左上の UV は 0,0 のまま）。値が 1 を超えた分は、サンプラーの WRAP で画像が繰り返される。
        void SetTiling(float tileU, float tileV)
        {
            m_vertices[1].TexCoord = Vector2(tileU, 0.0f);
            m_vertices[2].TexCoord = Vector2(0.0f, tileV);
            m_vertices[3].TexCoord = Vector2(tileU, tileV);
        }
    };
}

using SpaceBackgroundDetail::QuadMesh;

SpaceBackground::SpaceBackground() = default;

SpaceBackground::~SpaceBackground()
{
    Dispose();
}

bool SpaceBackground::Init(const std::string& texturePath)
{
    Dispose();

    auto texture = std::make_unique<CTexture>();
    if (!texture->Load(texturePath))
    {
        return false;   // 読めなかったときは何も描かない（Draw は m_Texture がないと何もしない）
    }
    m_Texture = std::move(texture);

    m_Mesh = std::make_unique<QuadMesh>();
    m_Mesh->Build();
    m_Renderer = std::make_unique<CMeshRenderer>();
    m_Renderer->Init(*m_Mesh);

    MATERIAL material{};
    material.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.TextureEnable = TRUE;
    m_Material = std::make_unique<CMaterial>();
    m_Material->Create(material);

    m_TileU = 0.0f;   // 最初の Draw で必ず UV を書き換える
    m_TileV = 0.0f;
    return true;
}

void SpaceBackground::Dispose()
{
    m_Material.reset();
    m_Renderer.reset();
    m_Mesh.reset();
    m_Texture.reset();
}

void SpaceBackground::Draw(float scale)
{
    if (!m_Renderer || !m_Material || !m_Texture || m_Texture->GetWidth() <= 0 || m_Texture->GetHeight() <= 0)
    {
        return;
    }
    CShader* shader = GameRender::GetUnlitShader();
    if (shader == nullptr)
    {
        return;
    }

    const float width  = static_cast<float>(Renderer::GetTargetWidth());
    const float height = static_cast<float>(Renderer::GetTargetHeight());
    const float safeScale = (scale > 0.0f) ? scale : 1.0f;

    // 画像 1 枚が画面で何ピクセルになるか（倍率 kTileScale と、表示スケールの分の拡大）から、横・縦に何枚並ぶかを求める。
    const float tileU = width  / (static_cast<float>(m_Texture->GetWidth())  * safeScale * kTileScale);
    const float tileV = height / (static_cast<float>(m_Texture->GetHeight()) * safeScale * kTileScale);
    if (tileU != m_TileU || tileV != m_TileV)
    {
        // ウィンドウの大きさ（か表示スケール）が変わったときだけ、頂点を書き換える。
        m_Mesh->SetTiling(tileU, tileV);
        m_Renderer->Modify(m_Mesh->GetVertices());
        m_TileU = tileU;
        m_TileV = tileV;
    }

    // 左上が (0,0)、右下が (幅,高さ) の 2D の行列にして、四角を描画先いっぱいに広げる。
    Renderer::SetWorldViewProjection2D();
    Matrix4x4 world = Matrix4x4::CreateScale(width, height, 1.0f);
    Renderer::SetWorldMatrix(&world);

    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_NONE);   // 不透明で上書きする
    Renderer::DisableCulling(false);    // 名前と逆で、false が D3D11_CULL_NONE（2D は上下が反転するので、裏表を気にせず描く）
    shader->SetGPU();
    m_Material->SetGPU();
    m_Texture->SetGPU();
    m_Renderer->Draw();

    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::SetDepthEnable(true);
}
