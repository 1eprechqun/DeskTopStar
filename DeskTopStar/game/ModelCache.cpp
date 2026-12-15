#include "ModelCache.h"

#include <Windows.h>
#include <algorithm>
#include <limits>
#include <unordered_map>
#include <vector>
#include "../system/CGmdlMesh.h"
#include "../system/CGmdlMeshRenderer.h"

namespace
{
    std::unordered_map<std::string, std::shared_ptr<CachedModel>> g_models;   // パス → 読み込んだモデル。
}

CachedModel::CachedModel() = default;
CachedModel::~CachedModel() = default;

Matrix4x4 CachedModel::GetFitMatrix(float size) const
{
    const float scale = (extent > 1e-6f) ? (size / extent) : size;
    return Matrix4x4::CreateTranslation(-center) * Matrix4x4::CreateScale(scale);
}

std::shared_ptr<const CachedModel> ModelCache::Get(const std::string& path, std::string* error)
{
    if (auto it = g_models.find(path); it != g_models.end())
    {
        return it->second;
    }

    auto model  = std::make_shared<CachedModel>();
    model->mesh = std::make_unique<CGmdlMesh>();
    if (!model->mesh->Load(path))
    {
        const std::string reason = model->mesh->GetLastError();
        OutputDebugStringA(("[ModelCache] " + path + " : " + reason + "\n").c_str());
        if (error != nullptr)
        {
            *error = reason;
        }
        return nullptr;
    }

    // AABB を読み込んだときに 1 回だけ求めておく（GetFitMatrix のたびに頂点を調べないため）。
    const std::vector<VERTEX_3D>& vertices = model->mesh->GetVertices();
    if (!vertices.empty())
    {
        constexpr float kBig = (std::numeric_limits<float>::max)();
        Vector3 minimum(kBig, kBig, kBig);
        Vector3 maximum(-kBig, -kBig, -kBig);
        for (const VERTEX_3D& v : vertices)
        {
            minimum = Vector3((std::min)(minimum.x, v.Position.x), (std::min)(minimum.y, v.Position.y), (std::min)(minimum.z, v.Position.z));
            maximum = Vector3((std::max)(maximum.x, v.Position.x), (std::max)(maximum.y, v.Position.y), (std::max)(maximum.z, v.Position.z));
        }
        const Vector3 size = maximum - minimum;
        model->boundsMin = minimum;
        model->boundsMax = maximum;
        model->center = (minimum + maximum) * 0.5f;
        model->extent = (std::max)({ size.x, size.y, size.z });
    }

    model->renderer = std::make_unique<CGmdlMeshRenderer>();
    model->renderer->Init(*model->mesh);

    if (error != nullptr)
    {
        error->clear();
    }
    g_models.emplace(path, model);
    return model;
}

void ModelCache::Preload(const std::string& path)
{
    Get(path);
}

void ModelCache::Clear()
{
    g_models.clear();
}
