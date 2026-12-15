#include "GameRender.h"

#include <cmath>
#include <memory>
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/MeshManager.h"

namespace
{
    // ShaderManager の登録名。MymodelScene と同じシェーダを使うため、同じ名前にしている。
    constexpr const char* kVertexLightingKey = "Shader3D";
    constexpr const char* kPbrKey            = "Shader3D_PBR";
    constexpr const char* kUnlitKey          = "Shader3D_Unlit";

    /// key がまだ登録されていなければ vs / ps から作って登録し、登録されているシェーダを返す。
    CShader* GetOrCreate(const char* key, const char* vs, const char* ps)
    {
        if (!ShaderManager::Contains(key))
        {
            auto shader = std::make_unique<CShader>();
            shader->Create(vs, ps);
            ShaderManager::Register<CShader>(key, std::move(shader));
        }
        return ShaderManager::Get<CShader>(key);
    }
}

CShader* GameRender::GetVertexLightingShader()
{
    return GetOrCreate(kVertexLightingKey, "shader/vertexLightingVS.hlsl", "shader/vertexLightingPS.hlsl");
}

CShader* GameRender::GetPbrShader()
{
    return GetOrCreate(kPbrKey, "shader/pbrVS.hlsl", "shader/pbrPS.hlsl");
}

CShader* GameRender::GetUnlitShader()
{
    return GetOrCreate(kUnlitKey, "shader/unlitTextureVS.hlsl", "shader/unlitTexturePS.hlsl");
}

void GameRender::ApplySunLight(float sunAzimuth, float sunElevation, float intensity, float ambient, const Color& color)
{
    // 方位・仰角から恒星のある方向の単位ベクトルを求める。
    const float cosElevation = std::cos(sunElevation);
    const Vector3 toSun(cosElevation * std::sin(sunAzimuth),
                        std::sin(sunElevation),
                        cosElevation * std::cos(sunAzimuth));
    ApplySunLightDirection(toSun, intensity, ambient, color);
}

void GameRender::ApplySunLightDirection(const Vector3& toSunInput, float intensity, float ambient, const Color& color)
{
    // 光が進む向きは、恒星のある方向の反対。
    Vector3 toSun = toSunInput;
    if (toSun.LengthSquared() < 1e-12f)
    {
        toSun = Vector3(0.0f, 1.0f, 0.0f);   // 向きがないときは真上から照らす
    }
    toSun.Normalize();

    LIGHT light{};
    light.Enable    = TRUE;
    light.Direction = Vector4(-toSun.x, -toSun.y, -toSun.z, 0.0f);
    light.Diffuse   = Color(color.R() * intensity, color.G() * intensity, color.B() * intensity, 1.0f);
    light.Ambient   = Color(ambient, ambient, ambient, 1.0f);
    Renderer::SetLight(light);
}
