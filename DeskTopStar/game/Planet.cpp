#include "Planet.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include "GameAssets.h"
#include "GameRender.h"
#include "ModelCache.h"
#include "PlanetMesh.h"
#include "PlanetSurface.h"
#include "PlanetSettings.h"
#include "CurveEditor.h"
#include "../system/camera.h"
#include "../system/CEnvironmentCube.h"
#include "../system/CGmdlMeshRenderer.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CMeshRenderer.h"
#include "../system/CMaterial.h"
#include "../system/imgui/imgui.h"

namespace
{
    PlanetTerrain  g_sharedTerrain;   // 全体で共有する地形の値。
    PlanetGrowth   g_sharedGrowth;    // 全体で共有する進み具合の目標。
    PlanetRimLight g_rimLight;        // 全体で共有する輪郭の光の値。
    constexpr int  kShellSubdivision = 4;   // 輪郭の光の球の分割回数（頂点 2,562。なめらかに見えれば十分）。
    Curve          g_treeCurve({ { 0.0f, 0.2f }, { 0.6f, 0.6f }, { 1.0f, 1.0f } });   // 木の量のカーブ（初期値：低い所 0.2 → 高い所 1.0）。
    int            g_treeCurveRevision = 0;   // カーブを変えるたびに増やす。

    /// 整数をかき混ぜる（木ごとの向き・Debug の Random seed に使う）。
    uint32_t Hash(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU;
        x ^= x >> 15; x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }

    float Smoothstep(float edge0, float edge1, float x)
    {
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// 木の育ち具合（0〜1）から大きさの倍率を求める。最初に速く伸び、最後はゆっくり止まる（ease-out）。
    float TreeGrowScale(float progress)
    {
        const float t = 1.0f - std::clamp(progress, 0.0f, 1.0f);
        return 1.0f - t * t * t;
    }

    /// Y 軸を up に向ける回転行列（up のまわりの向きは yaw で決める）。
    Matrix4x4 AlignUp(const Vector3& up, float yaw)
    {
        // up とほぼ平行にならない軸を選んで、up に直交する 2 本の軸を作る。
        const Vector3 helper = (std::fabs(up.y) < 0.99f) ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
        Vector3 right = helper.Cross(up);
        right.Normalize();
        Vector3 forward = right.Cross(up);
        forward.Normalize();

        // 行ベクトル（SimpleMath）の回転行列は、各行がローカルの X・Y・Z 軸になる。
        Matrix4x4 basis = Matrix4x4::Identity;
        basis._11 = right.x;   basis._12 = right.y;   basis._13 = right.z;
        basis._21 = up.x;      basis._22 = up.y;      basis._23 = up.z;
        basis._31 = forward.x; basis._32 = forward.y; basis._33 = forward.z;
        return Matrix4x4::CreateRotationY(yaw) * basis;
    }
}

Planet::Planet() = default;

Planet::~Planet()
{
    Dispose();
}

PlanetTerrain& Planet::GetSharedTerrain()
{
    return g_sharedTerrain;
}

PlanetGrowth& Planet::GetSharedGrowth()
{
    return g_sharedGrowth;
}

Curve& Planet::GetSharedTreeCurve()
{
    return g_treeCurve;
}

void Planet::NotifyTreeCurveChanged()
{
    ++g_treeCurveRevision;
}

int Planet::GetTreeCurveRevision()
{
    return g_treeCurveRevision;
}

PlanetRimLight& Planet::GetSharedRimLight()
{
    return g_rimLight;
}

void Planet::Init()
{
    Dispose();

    // 地形の計算は PlanetSurface が全体で 1 回だけ行う（ふつうは起動時に PlanetProgress が作っている）。
    PlanetSurface& surface = PlanetSurface::Get();
    if (!surface.IsBuilt())
    {
        surface.Build(g_sharedTerrain, false);
    }
    CreateBodyRenderer(surface);

    // 色は頂点カラーで決めるので MATERIAL は白。vertexLightingVS は環境光にも頂点カラー × Ambient を使うので、Ambient も白にする。
    MATERIAL material{};
    material.Ambient       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Specular      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.Emission      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.TextureEnable = FALSE;
    m_Material = std::make_unique<CMaterial>();
    m_Material->Create(material);

    m_Env = std::make_unique<CEnvironmentCube>();
    m_Env->Init();

    // 輪郭の光の球。色は毎フレーム頂点カラーで決めるので、マテリアルは白。
    m_ShellMesh = std::make_unique<PlanetMesh>();
    m_ShellMesh->Build(kShellSubdivision);
    m_ShellRenderer = std::make_unique<CMeshRenderer>();
    m_ShellRenderer->Init(*m_ShellMesh);
    MATERIAL shellMaterial{};
    shellMaterial.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    shellMaterial.TextureEnable = FALSE;
    m_ShellMaterial = std::make_unique<CMaterial>();
    m_ShellMaterial->Create(shellMaterial);
}

void Planet::Dispose()
{
    m_ShellMaterial.reset();
    m_ShellRenderer.reset();
    m_ShellMesh.reset();
    m_Env.reset();
    m_Material.reset();
    m_Renderer.reset();
    m_Revision      = -1;
    m_BuildRevision = -1;
}

void Planet::CreateBodyRenderer(PlanetSurface& surface)
{
    m_Renderer.reset();
    if (PlanetMesh* mesh = surface.GetMesh())
    {
        m_Renderer = std::make_unique<CMeshRenderer>();
        m_Renderer->Init(*mesh);   // 今の頂点（位置・色・法線）で頂点バッファを作る
    }
    m_Revision      = surface.GetRevision();
    m_BuildRevision = surface.GetBuildRevision();
}

void Planet::SyncWithSurface()
{
    PlanetSurface& surface = PlanetSurface::Get();
    if (m_BuildRevision != surface.GetBuildRevision())
    {
        CreateBodyRenderer(surface);   // 地形を作り直した（頂点の数が変わることがある）
    }
    else if (m_Revision != surface.GetRevision() && m_Renderer)
    {
        m_Renderer->Modify(surface.GetVertices());   // 書き写すだけ（計算は PlanetSurface が済ませている）
        m_Revision = surface.GetRevision();
    }
}

void Planet::Update(float /*seconds*/)
{
    if (!m_Material)
    {
        return;   // Init の前
    }
    SyncWithSurface();
}

void Planet::Draw(const Matrix4x4& world, const Camera& camera, const Color& sunColor)
{
    if (!m_Material)
    {
        return;
    }
    SyncWithSurface();   // Update を呼ばずに描いたときのため（版が同じなら何もしない）
    if (!m_Renderer)
    {
        return;
    }
    CShader* shader = GameRender::GetVertexLightingShader();
    if (shader == nullptr)
    {
        return;
    }

    // 輪郭の光を先に描く（深度テストを切って描くので、この後の本体が真ん中を上書きし、輪郭の外側だけが残る）。
    DrawRimLight(world, camera, sunColor);

    Matrix4x4 worldForGPU = world;   // Renderer::SetWorldMatrix は const でないポインタを受け取るので、コピーして渡す。
    Renderer::SetWorldMatrix(&worldForGPU);
    shader->SetGPU();
    m_Material->SetGPU();
    m_Renderer->Draw();

    DrawTrees(world, camera);
}

void Planet::DrawRimLight(const Matrix4x4& world, const Camera& camera, const Color& sunColor)
{
    if (!m_ShellRenderer || !m_ShellMaterial)
    {
        return;
    }
    CShader* shader = GameRender::GetUnlitShader();
    if (shader == nullptr)
    {
        return;
    }
    const PlanetRimLight& rim = g_rimLight;

    // ---- 逆光の度合い：カメラから星への向き・星から恒星への向きの内積（1 で恒星が星の真後ろ）----
    //   恒星の向きは、平行光源（光が進む向き）の逆。
    const LIGHT   light  = Renderer::GetLight();
    Vector3       toSun  = -Vector3(light.Direction.x, light.Direction.y, light.Direction.z);
    toSun.Normalize();
    const Vector3 center = world.Translation();
    Vector3       toPlanet = center - camera.GetPosition();
    toPlanet.Normalize();
    const float   backlight = Smoothstep(rim.threshold, 1.0f, toPlanet.Dot(toSun));
    if (backlight <= 0.001f)
    {
        return;   // 恒星がカメラ側や横にある：輪郭から光は漏れないので描かない
    }

    // ---- 星の座標（半径 1 の球が星の大きさ）へ、カメラの位置と恒星の向きを直す ----
    Matrix4x4 inverse;
    world.Invert(inverse);
    const Vector3 cameraLocal = Vector3::Transform(camera.GetPosition(), inverse);
    Vector3       sunLocal    = Vector3::TransformNormal(toSun, inverse);
    sunLocal.Normalize();

    // ---- シェルの頂点の明るさ ----
    //   画面上で星の中心からどれだけ離れて見えるか（s）を、シェルの半径 rs で求め、
    //   星の輪郭（半径 1）で一番明るく、シェルの縁（半径 rs）で 0 になるように弱める。
    const float shellRadius = 1.0f + PlanetSurface::Get().GetTerrain().heightScale + rim.thickness;
    std::vector<VERTEX_3D>&     vertices   = m_ShellMesh->EditVertices();
    const std::vector<Vector3>& directions = m_ShellMesh->GetDirections();
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const Vector3& n        = directions[i];
        Vector3        toCamera = cameraLocal - n * shellRadius;
        toCamera.Normalize();
        const float facing = std::fabs(n.Dot(toCamera));                           // 1：カメラに正面を向いている、0：輪郭
        const float s      = std::sqrt((std::max)(0.0f, 1.0f - facing * facing)) * shellRadius;
        const float t      = std::clamp((shellRadius - s) / (shellRadius - 1.0f), 0.0f, 1.0f);
        const float glow   = std::pow(t, rim.falloff);
        const float side   = std::pow(std::clamp(0.5f + 0.5f * n.Dot(sunLocal), 0.0f, 1.0f), rim.sunSide);
        const float k      = glow * side * backlight * rim.strength;
        vertices[i].Position = n;   // 大きさはワールド行列で広げる
        vertices[i].Diffuse  = Color(sunColor.R() * k, sunColor.G() * k, sunColor.B() * k, 1.0f);   // 恒星の色で光らせる
    }
    m_ShellRenderer->Modify(vertices);

    // ---- 描く：深度テストなし・加算合成（色だけ足し、透明度は変えない）・裏面も描く ----
    Matrix4x4 shellWorld = Matrix4x4::CreateScale(shellRadius) * world;
    Renderer::SetWorldMatrix(&shellWorld);
    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_ADDITIVE);
    Renderer::DisableCulling(false);   // 名前と逆で、false が D3D11_CULL_NONE（裏面も描く）
    shader->SetGPU();
    m_ShellMaterial->SetGPU();
    m_ShellRenderer->Draw();
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::SetDepthEnable(true);
}

void Planet::DrawTrees(const Matrix4x4& world, const Camera& camera)
{
    const PlanetSurface&           surface = PlanetSurface::Get();
    const std::vector<PlanetTree>& trees   = surface.GetTrees();
    if (trees.empty() || !m_Env)
    {
        return;
    }
    const std::shared_ptr<const CachedModel> tree = ModelCache::Get(GameModels::kTree);
    CShader* shader = GameRender::GetPbrShader();
    if (!tree || shader == nullptr)
    {
        return;
    }

    // 木のモデルの根元（AABB の底面の中心）を原点に移し、一番長い辺（高さ）を kTreeHeight にする。
    const float     scale = (tree->extent > 1e-6f) ? (kTreeHeight / tree->extent) : kTreeHeight;
    const Matrix4x4 fit   = Matrix4x4::CreateTranslation(-tree->center.x, -tree->boundsMin.y, -tree->center.z) *
                            Matrix4x4::CreateScale(scale);

    shader->SetGPU();
    m_Env->Update(camera);
    m_Env->Bind();

    const std::vector<VERTEX_3D>& vertices = surface.GetVertices();
    for (const PlanetTree& planted : trees)
    {
        const uint32_t v    = planted.vertex;
        const float    grow = TreeGrowScale(planted.progress);
        if (grow <= 0.001f)
        {
            continue;   // 生えたばかりで、まだ見えないほど小さい
        }

        // 星の中心から外向き（頂点の向き）を木の上にして、地面の位置に立てる。
        //   木ごとの向きは、頂点の番号から決めた角度で回す（毎フレーム同じ向きになる）。
        const Vector3& up  = surface.GetDirection(v);
        const float    yaw = static_cast<float>(Hash(v) % 6283u) * 0.001f;   // 0〜2π
        Matrix4x4 treeWorld = fit * Matrix4x4::CreateScale(grow) * AlignUp(up, yaw) *
                              Matrix4x4::CreateTranslation(vertices[v].Position) * world;
        Renderer::SetWorldMatrix(&treeWorld);
        tree->renderer->DrawPbr();
    }
}

void Planet::DrawDebugUI()
{
    PlanetSurface& surface = PlanetSurface::Get();

    ImGui::SetNextWindowSize(ImVec2(380.0f, 720.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Planet Terrain"))
    {
        PlanetTerrain& t = g_sharedTerrain;

        int seed = static_cast<int>(t.seed);
        if (ImGui::InputInt("Seed", &seed))
        {
            t.seed = static_cast<uint32_t>(seed);
        }
        ImGui::SliderInt("Subdivision", &t.subdivision, 0, 6);
        ImGui::DragFloat("Frequency", &t.frequency, 0.01f, 0.1f, 10.0f);
        ImGui::SliderInt("Shape octaves", &t.shapeOctaves, 1, 8);
        ImGui::SliderInt("Color octaves", &t.colorOctaves, 1, 8);
        ImGui::DragFloat("Height scale", &t.heightScale, 0.001f, 0.0f, 0.2f, "%.3f");
        ImGui::SliderInt("Smooth passes", &t.smoothPasses, 0, 8);
        ImGui::SliderFloat("Smooth amount", &t.smoothAmount, 0.0f, 1.0f);
        ImGui::Checkbox("Terrace", &t.terrace);
        ImGui::Text("Vertices : %d", static_cast<int>(surface.GetVertexCount()));

        ImGui::SeparatorText("Rim light (backlit only)");
        ImGui::DragFloat("Rim thickness", &g_rimLight.thickness, 0.001f, 0.005f, 0.5f, "%.3f");
        ImGui::DragFloat("Rim strength", &g_rimLight.strength, 0.01f, 0.0f, 10.0f);
        ImGui::DragFloat("Rim falloff", &g_rimLight.falloff, 0.05f, 0.1f, 10.0f);
        ImGui::DragFloat("Rim sun side", &g_rimLight.sunSide, 0.05f, 0.0f, 10.0f);
        ImGui::SliderFloat("Rim threshold", &g_rimLight.threshold, -1.0f, 0.99f);

        ImGui::SeparatorText("Growth (target)");
        PlanetGrowth& g = g_sharedGrowth;
        ImGui::SliderFloat("Water", &g.water, 0.0f, 1.0f);
        ImGui::SliderFloat("Green", &g.green, 0.0f, 1.0f);
        ImGui::SliderFloat("Trees", &g.trees, 0.0f, 1.0f);
        ImGui::TextDisabled("Speed / tree grow time : Game Master > Planet");
        const PlanetGrowth& shown = surface.GetCurrentGrowth();
        ImGui::Text("Shown : water %.3f  green %.3f  trees %.3f", shown.water, shown.green, shown.trees);
        ImGui::Text("Trees : %d", static_cast<int>(surface.GetTrees().size()));
        if (ImGui::Button("Jump to target"))
        {
            surface.JumpToTarget();
        }

        ImGui::SeparatorText("Tree density (color height -> density)");
        if (CurveEditor::Draw("TreeDensity", g_treeCurve, 0.0f, 140.0f))
        {
            NotifyTreeCurveChanged();
        }
        ImGui::Text("Tree candidates : %d", static_cast<int>(surface.GetCandidateCount()));
        if (ImGui::Button("Save curve"))
        {
            PlanetSettings::Save();
        }
        ImGui::SameLine();
        if (ImGui::Button("Revert curve"))
        {
            PlanetSettings::Load();
        }
        if (!PlanetSettings::GetStatusMessage().empty())
        {
            ImGui::TextDisabled("%s", PlanetSettings::GetStatusMessage().c_str());
        }

        // 地形を作り直す（同じ頂点に立っていた木の育ち具合は引き継ぎ、新しく立つ木は最大の大きさで出す）。
        ImGui::SeparatorText("Terrain");
        if (ImGui::Button("Rebuild"))
        {
            surface.Build(t, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Random seed"))
        {
            t.seed = Hash(t.seed + 0x9e3779b9U);
            surface.Build(t, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            t = PlanetTerrain{};
            surface.Build(t, true);
        }
    }
    ImGui::End();
}
