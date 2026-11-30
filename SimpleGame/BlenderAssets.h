#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace art
{
    struct Point
    {
        float x, y, z;
    };

    struct Vertex
    {
        Point position;
        std::array<uint16_t, 4> joints;
        std::array<float, 4> weights;
    };

    struct Triangle
    {
        std::array<uint32_t, 3> vertices;
        uint32_t material;
    };

    struct Material
    {
        float red, green, blue, opacity, emission;
    };

    struct Part
    {
        std::string mesh;
        uint32_t firstTriangle;
        uint32_t triangleCount;
        Point pivot;
        uint32_t firstVertex = 0;
        uint32_t vertexCount = 0;
        bool rotor = false;
    };

    using BoneTransform = std::array<float, 12>;

    struct Clip
    {
        std::string name;
        uint32_t sampleCount;
        float framesPerSecond;
        uint32_t flags;
        float turnDegrees;
        std::vector<BoneTransform> samples;

        bool Loops() const
        {
            return (flags & 1) != 0;
        }

        bool PlanarRootMotion() const
        {
            return (flags & 2) != 0;
        }

        bool VerticalRootMotion() const
        {
            return (flags & 4) != 0;
        }
    };

    struct Model
    {
        std::string id;
        uint32_t boneCount = 0;
        Point minimum{};
        Point maximum{};
        std::vector<Material> materials;
        std::vector<Vertex> vertices;
        std::vector<Triangle> triangles;
        std::vector<Clip> clips;
        std::vector<Part> parts;

        const Clip* FindClip(std::string_view name) const;
        void SamplePose(std::string_view clipName,
                        double seconds,
                        std::vector<Point>& positions) const;
    };

    class Library
    {
    public:
        bool Load(const std::filesystem::path& path, std::string& error);
        const Model* Find(const std::string& key) const;

        size_t Size() const
        {
            return m_Models.size();
        }

    private:
        std::vector<Model> m_Models;
        std::unordered_map<std::string, size_t> m_Ids;
    };
} // namespace art
