#include "stdafx.h"
#include "Renderer.h"
#include <algorithm>
#include <cmath>

namespace
{
    bool OutsideViewport(const art::Model& model, const ModelPose& pose, Vec2 foot, Vec2 offset)
    {
        const auto& lo = model.minimum;
        const auto& hi = model.maximum;
        const auto extent = [](float low, float high)
        {
            return std::max(std::abs(low), std::abs(high));
        };
        const float xy = 1.42f
                         * (extent(lo.x, hi.x) * std::abs(pose.scale.x)
                            + extent(lo.y, hi.y) * std::abs(pose.scale.y));
        const float z = extent(lo.z - pose.ground, hi.z - pose.ground) * std::abs(pose.scale.z);
        // Leave room for the clip pose to extend beyond the bind-pose bounds.
        const float horizontal = 48 * xy + 64;
        const float vertical = 24 * xy + 48 * z + 64;
        const float x = foot.x + offset.x;
        const float y = foot.y + offset.y;
        return x < -horizontal || x > 1440 + horizontal || y < -vertical || y > 900 + vertical;
    }
} // namespace

bool Renderer::LoadModels(const std::filesystem::path& path, std::string& error)
{
    if (!m_Models.Load(path, error))
    {
        return false;
    }
    m_StaticModels.clear();
    return true;
}

const art::Library& Renderer::Models() const
{
    return m_Models;
}

bool Renderer::DrawModel(const art::Model* model, Vec2 foot, const ModelPose& pose)
{
    if (!model)
    {
        return false;
    }
    if (OutsideViewport(*model, pose, foot, m_DrawOffset))
    {
        return true;
    }
    ProjectModel(*model, pose, m_AnimatedModel);
    SubmitModel(m_AnimatedModel, foot, pose.opacity);
    return true;
}

bool Renderer::DrawFittedModel(const std::string& key,
                               Vec2 foot,
                               art::Point size,
                               double yaw,
                               float opacity)
{
    const auto* model = m_Models.Find(key);
    if (!model)
    {
        return false;
    }
    const auto lo = model->minimum;
    const auto hi = model->maximum;
    ModelPose pose;
    pose.scale = {size.x / std::max(.001f, 2 * std::max(-lo.x, hi.x)),
                  size.y / std::max(.001f, 2 * std::max(-lo.y, hi.y)),
                  size.z / std::max(.001f, hi.z - lo.z)};
    pose.yaw = yaw;
    pose.ground = lo.z;
    if (OutsideViewport(*model, pose, foot, m_DrawOffset))
    {
        return true;
    }
    const auto fit = std::make_tuple(model, size.x, size.y, size.z, yaw);
    auto entry = m_StaticModels.find(fit);
    if (entry == m_StaticModels.end())
    {
        if (m_StaticModels.size() >= 256)
        {
            m_StaticModels.clear();
        }
        entry = m_StaticModels.emplace(fit, std::vector<ModelFace>()).first;
        ProjectModel(*model, pose, entry->second);
    }
    SubmitModel(entry->second, foot, opacity);
    return true;
}

void Renderer::ProjectModel(const art::Model& model,
                            const ModelPose& pose,
                            std::vector<ModelFace>& faces)
{
    model.SamplePose(pose.clip, pose.seconds, m_ModelPositions);
    if (pose.rotorAngle != 0)
    {
        const float c = float(std::cos(pose.rotorAngle));
        const float s = float(std::sin(pose.rotorAngle));
        for (const auto& part : model.parts)
        {
            if (!part.rotor)
            {
                continue;
            }
            for (uint32_t i = 0; i < part.vertexCount; ++i)
            {
                auto& vertex = m_ModelPositions[part.firstVertex + i];
                const float x = vertex.x - part.pivot.x;
                const float y = vertex.y - part.pivot.y;
                vertex.x = part.pivot.x + c * x - s * y;
                vertex.y = part.pivot.y + s * x + c * y;
            }
        }
    }
    m_ModelScreen.resize(m_ModelPositions.size());
    const float cosine = float(std::cos(pose.yaw));
    const float sine = float(std::sin(pose.yaw));
    for (size_t i = 0; i < m_ModelPositions.size(); ++i)
    {
        auto& p = m_ModelPositions[i];
        p.x *= pose.scale.x;
        p.y *= pose.scale.y;
        p.z = (p.z - pose.ground) * pose.scale.z;
        const float x = p.x * cosine - p.y * sine;
        p.y = p.x * sine + p.y * cosine;
        p.x = x;
        m_ModelScreen[i] = {48 * (p.x - p.y), 24 * (p.x + p.y) - 48 * p.z};
    }

    m_ModelFaces.clear();
    for (uint32_t i = 0; i < model.triangles.size(); ++i)
    {
        const auto& triangle = model.triangles[i];
        const auto& indices = triangle.vertices;
        const auto a = m_ModelScreen[indices[0]];
        const auto b = m_ModelScreen[indices[1]];
        const auto c = m_ModelScreen[indices[2]];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area > .001f && model.materials[triangle.material].opacity > 0)
        {
            float depth = 0;
            for (const auto index : indices)
            {
                const auto& p = m_ModelPositions[index];
                depth += p.x + p.y + p.z;
            }
            m_ModelFaces.emplace_back(depth, i);
        }
    }
    std::sort(m_ModelFaces.begin(), m_ModelFaces.end());
    faces.clear();
    faces.reserve(m_ModelFaces.size());
    m_ModelMaterials.clear();
    for (const auto& material : model.materials)
    {
        // Blender material inputs are linear and the world batch uses sRGB.
        m_ModelMaterials.push_back(Color(std::pow(material.red, 1.f / 2.2f),
                                         std::pow(material.green, 1.f / 2.2f),
                                         std::pow(material.blue, 1.f / 2.2f),
                                         material.opacity)
                                       .Emissive(material.emission));
    }
    for (const auto& face : m_ModelFaces)
    {
        const auto& triangle = model.triangles[face.second];
        const auto& a = m_ModelPositions[triangle.vertices[0]];
        const auto& b = m_ModelPositions[triangle.vertices[1]];
        const auto& c = m_ModelPositions[triangle.vertices[2]];
        const art::Point u{b.x - a.x, b.y - a.y, b.z - a.z};
        const art::Point v{c.x - a.x, c.y - a.y, c.z - a.z};
        const art::Point normal{u.y * v.z - u.z * v.y,
                                u.z * v.x - u.x * v.z,
                                u.x * v.y - u.y * v.x};
        const float length =
            std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
        const float shade = .65f
                            + .35f
                                  * std::clamp((.24f * normal.x + .43f * normal.y + .87f * normal.z)
                                                   / std::max(.000001f, length),
                                               0.f,
                                               1.f);
        const auto& material = m_ModelMaterials[triangle.material];
        const float light = std::pow(shade, 1.f / 2.2f);
        const auto color =
            Color(material.r * light, material.g * light, material.b * light, material.a)
                .Emissive(material.emission);
        faces.push_back({{m_ModelScreen[triangle.vertices[0]],
                          m_ModelScreen[triangle.vertices[1]],
                          m_ModelScreen[triangle.vertices[2]]},
                         color});
    }
}

void Renderer::SubmitModel(const std::vector<ModelFace>& faces, Vec2 foot, float opacity)
{
    for (const auto& face : faces)
    {
        const auto& a = face.points[0];
        const auto& b = face.points[1];
        const auto& c = face.points[2];
        auto color = face.color;
        color.a *= opacity;
        Polygon({{foot.x + a.x, foot.y + a.y},
                 {foot.x + b.x, foot.y + b.y},
                 {foot.x + c.x, foot.y + c.y}},
                color);
    }
}
