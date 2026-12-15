#include "Sun.h"

#include <cmath>
#include <vector>
#include "GameRender.h"
#include "PlanetMesh.h"
#include "../system/renderer.h"
#include "../system/camera.h"
#include "../system/CShader.h"
#include "../system/CMesh.h"
#include "../system/CMeshRenderer.h"
#include "../system/CMaterial.h"

namespace
{
    constexpr int   kBodySubdivision = 3;    // 本体の球の分割回数（遠くて小さいので粗くてよい）。
    constexpr int   kGlowSegments    = 48;   // にじみの円盤の周りの分け方。
    constexpr float kPi              = 3.14159265358979f;

    /// にじみの円盤の明るさ（中心からの距離の割合 → 明るさ）。外へ向かって早めに暗くなるよう、輪を 3 つ置く。
    struct GlowRing { float radius; float brightness; };
    constexpr GlowRing kGlowRings[] = {
        { 0.25f, 0.45f },
        { 0.55f, 0.15f },
        { 1.00f, 0.00f },
    };

    /// にじみの円盤（中心 1 点と、まわりの輪）のメッシュ。
    class GlowDiscMesh : public CMesh
    {
    public:
        void Build()
        {
            m_vertices.clear();
            m_indices.clear();

            VERTEX_3D center{};
            center.Position = Vector3(0.0f, 0.0f, 0.0f);
            center.Normal   = Vector3(0.0f, 0.0f, -1.0f);
            center.Diffuse  = Color(1.0f, 1.0f, 1.0f, 1.0f);
            m_vertices.push_back(center);

            // 輪ごとに kGlowSegments 個の頂点を並べる（明るさは頂点カラーに入れる。透明度は 1 のまま）。
            for (const GlowRing& ring : kGlowRings)
            {
                for (int s = 0; s < kGlowSegments; ++s)
                {
                    const float angle = 2.0f * kPi * static_cast<float>(s) / static_cast<float>(kGlowSegments);
                    VERTEX_3D v{};
                    v.Position = Vector3(std::cos(angle) * ring.radius, std::sin(angle) * ring.radius, 0.0f);
                    v.Normal   = Vector3(0.0f, 0.0f, -1.0f);
                    v.Diffuse  = Color(ring.brightness, ring.brightness, ring.brightness, 1.0f);
                    m_vertices.push_back(v);
                }
            }

            // 中心と 1 つ目の輪を扇形でつなぐ。
            for (int s = 0; s < kGlowSegments; ++s)
            {
                const uint32_t a = 1 + s;
                const uint32_t b = 1 + (s + 1) % kGlowSegments;
                m_indices.insert(m_indices.end(), { 0u, a, b });
            }
            // 輪どうしを四角形（三角形 2 つ）でつなぐ。
            const int ringCount = static_cast<int>(sizeof(kGlowRings) / sizeof(kGlowRings[0]));
            for (int r = 0; r + 1 < ringCount; ++r)
            {
                const uint32_t inner = 1 + r * kGlowSegments;
                const uint32_t outer = 1 + (r + 1) * kGlowSegments;
                for (int s = 0; s < kGlowSegments; ++s)
                {
                    const uint32_t i0 = inner + s;
                    const uint32_t i1 = inner + (s + 1) % kGlowSegments;
                    const uint32_t o0 = outer + s;
                    const uint32_t o1 = outer + (s + 1) % kGlowSegments;
                    m_indices.insert(m_indices.end(), { i0, o0, o1,   i0, o1, i1 });
                }
            }
        }
    };
}

SunLook& Sun::GetSharedLook()
{
    // 関数の中の static 変数にして、初めて呼ばれたときに作る（グローバル変数の初期化順の問題を避けるため）。
    static SunLook s_look;
    return s_look;
}

Sun::Sun() = default;

Sun::~Sun()
{
    Dispose();
}

void Sun::Init()
{
    Dispose();

    m_BodyMesh = std::make_unique<PlanetMesh>();
    m_BodyMesh->Build(kBodySubdivision);
    m_BodyRenderer = std::make_unique<CMeshRenderer>();
    m_BodyRenderer->Init(*m_BodyMesh);

    auto glow = std::make_unique<GlowDiscMesh>();
    glow->Build();
    m_GlowRenderer = std::make_unique<CMeshRenderer>();
    m_GlowRenderer->Init(*glow);
    m_GlowMesh = std::move(glow);

    MATERIAL material{};
    material.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.TextureEnable = FALSE;
    m_Material = std::make_unique<CMaterial>();
    m_Material->Create(material);
}

void Sun::Dispose()
{
    m_Material.reset();
    m_GlowRenderer.reset();
    m_GlowMesh.reset();
    m_BodyRenderer.reset();
    m_BodyMesh.reset();
}

void Sun::Draw(const Vector3& position, const Camera& camera, const SunLook& look)
{
    if (!m_BodyRenderer || !m_GlowRenderer || !m_Material)
    {
        return;
    }
    CShader* shader = GameRender::GetUnlitShader();
    if (shader == nullptr)
    {
        return;
    }

    // どの物よりも奥にあるので、深度テストを切って先に描く（後から描く星・ISS が上から隠す）。
    Renderer::SetDepthEnable(false);
    Renderer::DisableCulling(false);   // 名前と逆で、false が D3D11_CULL_NONE（裏面も描く）
    shader->SetGPU();

    // ---- にじみ：カメラのほうを向けた円盤を、加算合成で重ねる ----
    //   ビュー行列の回転を逆にした行列を掛けると、円盤（XY 平面）がいつもカメラのほうを向く。
    Matrix4x4 billboard = camera.GetViewMatrix();
    billboard._41 = 0.0f; billboard._42 = 0.0f; billboard._43 = 0.0f;
    billboard = billboard.Transpose();   // 回転だけの行列の逆は、転置と同じ
    Matrix4x4 glowWorld = Matrix4x4::CreateScale(look.glowSize) * billboard * Matrix4x4::CreateTranslation(position);
    Renderer::SetWorldMatrix(&glowWorld);
    m_Material->SetDiffuse(Color(look.color.R() * look.glowStrength, look.color.G() * look.glowStrength,
                                 look.color.B() * look.glowStrength, 1.0f));
    m_Material->Update();
    m_Material->SetGPU();
    Renderer::SetBlendState(BS_ADDITIVE);
    m_GlowRenderer->Draw();

    // ---- 本体：エミッシブカラーのまま（光の向きに関係なく、いつも同じ明るさ）----
    Matrix4x4 bodyWorld = Matrix4x4::CreateScale(look.size) * Matrix4x4::CreateTranslation(position);
    Renderer::SetWorldMatrix(&bodyWorld);
    m_Material->SetDiffuse(look.color);
    m_Material->Update();
    m_Material->SetGPU();
    Renderer::SetBlendState(BS_ALPHABLEND);
    m_BodyRenderer->Draw();

    Renderer::SetDepthEnable(true);
}
