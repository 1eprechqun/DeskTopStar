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

void GameRender::ApplySunLight(float sunAzimuth, float sunElevation, float intensity, float ambient)
{
    // 方位・仰角から恒星のある方向の単位ベクトルを求める。光が進む向きはその反対。
    const float cosElevation = std::cos(sunElevation);
    const Vector3 toSun(cosElevation * std::sin(sunAzimuth),
                        std::sin(sunElevation),
                        cosElevation * std::cos(sunAzimuth));

    LIGHT light{};
    light.Enable    = TRUE;
    light.Direction = Vector4(-toSun.x, -toSun.y, -toSun.z, 0.0f);
    light.Diffuse   = Color(intensity, intensity, intensity, 1.0f);
    light.Ambient   = Color(ambient, ambient, ambient, 1.0f);
    Renderer::SetLight(light);
}
