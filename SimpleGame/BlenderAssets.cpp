#include "stdafx.h"
#include "BlenderAssets.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace art
{
    namespace
    {
        constexpr unsigned MaxBones = 256;
        constexpr std::streamoff MaxPackBytes = 64 * 1024 * 1024;
        constexpr std::string_view Signature = "ECHOAS01";
        static_assert(sizeof(float) == 4 && sizeof(Point) == 12 && sizeof(Vertex) == 36
                      && sizeof(Triangle) == 16 && sizeof(Material) == 20);

        class Reader
        {
        public:
            explicit Reader(const std::vector<char>& bytes)
                : m_Next(bytes.data()),
                  m_Remaining(bytes.size())
            {
            }

            template <typename T> T Read()
            {
                T value{};
                ReadBytes(&value, sizeof(T));
                return value;
            }

            template <typename T> std::vector<T> List(size_t count)
            {
                if (count > m_Remaining / sizeof(T))
                {
                    throw std::runtime_error("Truncated model data");
                }
                std::vector<T> values(count);
                ReadBytes(values.data(), count * sizeof(T));
                return values;
            }

            std::string Key()
            {
                const size_t size = Count(255);
                const auto key = List<char>(size);
                if (key.empty()
                    || std::any_of(key.begin(),
                                   key.end(),
                                   [](unsigned char c)
                                   {
                                       return c < 0x21 || c > 0x7e;
                                   }))
                {
                    throw std::runtime_error("Invalid asset key");
                }
                return {key.begin(), key.end()};
            }

            uint32_t Count(uint32_t maximum)
            {
                const auto count = Read<uint32_t>();
                if (count > maximum)
                {
                    throw std::runtime_error("Asset count exceeds the supported limit");
                }
                return count;
            }

            bool Empty() const
            {
                return m_Remaining == 0;
            }

        private:
            void ReadBytes(void* destination, size_t bytes)
            {
                if (bytes > m_Remaining)
                {
                    throw std::runtime_error("Truncated model data");
                }
                if (bytes != 0)
                {
                    std::memcpy(destination, m_Next, bytes);
                    m_Next += bytes;
                    m_Remaining -= bytes;
                }
            }

            const char* m_Next;
            size_t m_Remaining;
        };

        bool ValidNumber(float value)
        {
            return std::isfinite(value) && std::abs(value) <= 100000.0f;
        }

        bool ValidPoint(const Point& point)
        {
            return ValidNumber(point.x) && ValidNumber(point.y) && ValidNumber(point.z);
        }

        bool Unit(float value)
        {
            return value >= 0 && value <= 1;
        }

        void ValidateGeometry(const Model& model)
        {
            for (const auto& material : model.materials)
            {
                if (!Unit(material.red) || !Unit(material.green) || !Unit(material.blue)
                    || !Unit(material.opacity)
                    || !(material.emission >= 0 && material.emission <= 8))
                {
                    throw std::runtime_error("Invalid material");
                }
            }
            for (const auto& vertex : model.vertices)
            {
                float weightSum = 0;
                for (size_t i = 0; i < vertex.weights.size(); ++i)
                {
                    const float weight = vertex.weights[i];
                    if (!Unit(weight) || (weight > 0 && vertex.joints[i] >= model.boneCount))
                    {
                        throw std::runtime_error("Invalid joint influence");
                    }
                    weightSum += weight;
                }
                const float expected = model.boneCount ? 1.f : 0.f;
                if (!ValidPoint(vertex.position) || std::abs(weightSum - expected) > .001f)
                {
                    throw std::runtime_error("Invalid vertex data");
                }
            }
            for (const auto& triangle : model.triangles)
            {
                if (triangle.material >= model.materials.size()
                    || std::any_of(triangle.vertices.begin(),
                                   triangle.vertices.end(),
                                   [&](uint32_t i)
                                   {
                                       return i >= model.vertices.size();
                                   }))
                {
                    throw std::runtime_error("Invalid indexed triangle");
                }
            }
        }

        Model ReadModel(Reader& reader, std::string id)
        {
            Model model;
            model.id = std::move(id);
            const uint32_t materials = reader.Count(4096);
            const uint32_t vertices = reader.Count(500000);
            const uint32_t triangles = reader.Count(500000);
            model.boneCount = reader.Count(MaxBones);
            const uint32_t clips = reader.Count(128);
            const uint32_t parts = reader.Count(4096);
            if (!materials || !vertices || !triangles || !parts)
            {
                throw std::runtime_error("Model has no renderable geometry");
            }
            model.materials = reader.List<Material>(materials);
            model.vertices = reader.List<Vertex>(vertices);
            model.triangles = reader.List<Triangle>(triangles);
            ValidateGeometry(model);
            model.minimum = model.maximum = model.vertices.front().position;
            for (const auto& vertex : model.vertices)
            {
                const auto& p = vertex.position;
                auto& lo = model.minimum;
                auto& hi = model.maximum;
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
            for (uint32_t i = 0; i < clips; ++i)
            {
                Clip clip;
                clip.name = reader.Key();
                clip.sampleCount = reader.Count(4096);
                clip.framesPerSecond = reader.Read<float>();
                clip.flags = reader.Read<uint32_t>();
                clip.turnDegrees = reader.Read<float>();
                if (!model.boneCount || !clip.sampleCount
                    || !(clip.framesPerSecond > 0 && clip.framesPerSecond <= 240)
                    || (clip.flags & ~7u) || !ValidNumber(clip.turnDegrees)
                    || model.FindClip(clip.name))
                {
                    throw std::runtime_error("Invalid animation clip");
                }
                clip.samples =
                    reader.List<BoneTransform>(size_t(clip.sampleCount) * model.boneCount);
                for (const auto& matrix : clip.samples)
                {
                    if (!std::all_of(matrix.begin(), matrix.end(), ValidNumber))
                    {
                        throw std::runtime_error("Invalid bone transform");
                    }
                }
                model.clips.push_back(std::move(clip));
            }
            uint32_t covered = 0;
            for (uint32_t i = 0; i < parts; ++i)
            {
                Part part{reader.Key(),
                          reader.Read<uint32_t>(),
                          reader.Read<uint32_t>(),
                          reader.Read<Point>()};
                if (part.firstTriangle != covered || part.triangleCount > triangles - covered
                    || !ValidPoint(part.pivot))
                {
                    throw std::runtime_error("Invalid mesh part");
                }
                covered += part.triangleCount;
                part.rotor = part.mesh.find("_rotor_front_") != std::string::npos
                             || part.mesh.find("_rotor_rear_") != std::string::npos
                             || part.mesh.find("_impeller") != std::string::npos;
                if (part.rotor && part.triangleCount)
                {
                    uint32_t first = vertices;
                    uint32_t last = 0;
                    for (uint32_t face = part.firstTriangle; face < covered; ++face)
                    {
                        for (const auto index : model.triangles[face].vertices)
                        {
                            first = std::min(first, index);
                            last = std::max(last, index);
                        }
                    }
                    part.firstVertex = first;
                    part.vertexCount = last - first + 1;
                }
                model.parts.push_back(std::move(part));
            }
            if (covered != triangles)
            {
                throw std::runtime_error("Part ranges do not cover the model");
            }
            return model;
        }
    } // namespace

    const Clip* Model::FindClip(std::string_view name) const
    {
        const auto clip = std::find_if(clips.begin(),
                                       clips.end(),
                                       [=](const Clip& entry)
                                       {
                                           return entry.name == name;
                                       });
        return clip == clips.end() ? nullptr : &*clip;
    }

    void Model::SamplePose(std::string_view clipName,
                           double seconds,
                           std::vector<Point>& positions) const
    {
        positions.resize(vertices.size());
        const Clip* clip = FindClip(clipName);
        if (!clip)
        {
            std::transform(vertices.begin(),
                           vertices.end(),
                           positions.begin(),
                           [](const Vertex& vertex)
                           {
                               return vertex.position;
                           });
            return;
        }
        const double duration = (clip->sampleCount - 1) / double(clip->framesPerSecond);
        const double elapsed = std::isfinite(seconds) ? std::max(0., seconds) : 0.;
        const double local = clip->Loops() && duration > 0 ? std::fmod(elapsed, duration)
                                                           : std::min(elapsed, duration);
        const double sample =
            std::min(local * clip->framesPerSecond, double(clip->sampleCount - 1));
        const size_t first = static_cast<size_t>(sample);
        const size_t next = std::min(first + 1, size_t(clip->sampleCount - 1));
        const float fraction = float(sample - first);
        std::array<BoneTransform, MaxBones> pose;
        for (size_t i = 0; i < boneCount; ++i)
        {
            const auto& a = clip->samples[first * boneCount + i];
            const auto& b = clip->samples[next * boneCount + i];
            for (size_t component = 0; component < a.size(); ++component)
            {
                pose[i][component] = a[component] + (b[component] - a[component]) * fraction;
            }
        }
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            const auto& vertex = vertices[i];
            const auto& p = vertex.position;
            Point result{};
            for (size_t w = 0; w < vertex.weights.size(); ++w)
            {
                const float weight = vertex.weights[w];
                if (weight > 0)
                {
                    const auto& m = pose[vertex.joints[w]];
                    result.x += (m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3]) * weight;
                    result.y += (m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7]) * weight;
                    result.z += (m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]) * weight;
                }
            }
            positions[i] = result;
        }
    }

    bool Library::Load(const std::filesystem::path& path, std::string& error)
    {
        try
        {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto size = input.tellg();
            if (size < 12 || size > MaxPackBytes)
            {
                throw std::runtime_error("Model pack missing or invalid file size");
            }
            std::vector<char> bytes(static_cast<size_t>(size));
            input.seekg(0);
            if (!input.read(bytes.data(), static_cast<std::streamsize>(size)))
            {
                throw std::runtime_error("Could not read the model pack");
            }
            Reader reader(bytes);
            const auto signature = reader.List<char>(Signature.size());
            if (std::string_view(signature.data(), signature.size()) != Signature)
            {
                throw std::runtime_error("Unsupported model pack version");
            }
            const auto count = reader.Count(2048);
            Library staged;
            staged.m_Models.reserve(count);
            for (uint32_t i = 0; i < count; ++i)
            {
                auto id = reader.Key();
                auto addKey = [&](std::string key)
                {
                    if (!staged.m_Ids.emplace(std::move(key), i).second)
                    {
                        throw std::runtime_error("Duplicate model ID or alias");
                    }
                };
                addKey(id);
                const auto aliases = reader.Count(128);
                for (uint32_t a = 0; a < aliases; ++a)
                {
                    addKey(reader.Key());
                }
                staged.m_Models.push_back(ReadModel(reader, std::move(id)));
            }
            if (!count || !reader.Empty())
            {
                throw std::runtime_error("Invalid end of model pack");
            }
            *this = std::move(staged);
            error.clear();
            return true;
        }
        catch (const std::exception& failure)
        {
            error = failure.what();
            return false;
        }
    }

    const Model* Library::Find(const std::string& key) const
    {
        const auto found = m_Ids.find(key);
        return found == m_Ids.end() ? nullptr : &m_Models[found->second];
    }
} // namespace art
