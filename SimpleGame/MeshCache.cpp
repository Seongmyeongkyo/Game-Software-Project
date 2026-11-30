#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "MeshCache.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    constexpr uint32_t Magic = 0x4D484345; // ECHM
    // Increment when geometry, constants, or binary layout change.
    constexpr uint32_t Version = 1;
    constexpr float Pi = 3.14159265358979323846f;

    struct Header
    {
        uint32_t magic;
        uint32_t version;
        uint32_t bytes;
        uint32_t checksum;
    };

    uint32_t Checksum(const mesh::Catalog& catalog)
    {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&catalog);
        uint32_t hash = 2166136261u;
        for (size_t index = 0; index < sizeof(catalog); ++index)
        {
            hash = (hash ^ bytes[index]) * 16777619u;
        }
        return hash;
    }

    void Generate(mesh::Catalog& catalog)
    {
        using namespace mesh;
        catalog = {};
        for (unsigned segments = 16; segments <= ArcSegments; ++segments)
        {
            for (unsigned index = 0; index <= segments; ++index)
            {
                const float angle = index * (2 * Pi / segments);
                catalog.arcs[segments][index] = {std::cos(angle), std::sin(angle)};
            }
        }
        for (int corner = 0; corner < 4; ++corner)
        {
            for (int step = 0; step <= 8; ++step)
            {
                const float angle = -Pi * .5f + corner * Pi * .5f + step * Pi / 16.0f;
                catalog.corners[corner * 9 + step] = {std::cos(angle), std::sin(angle)};
            }
        }
        for (unsigned flags = 0; flags < TileVariants; ++flags)
        {
            auto* vertex = catalog.tiles.data() + flags * TileVertices;
            auto triangle = [&](Point a, Point b, Point c, unsigned rgb, float alpha)
            {
                for (Point p : {a, b, c})
                {
                    *vertex++ = {p.x,
                                 p.y,
                                 0,
                                 0,
                                 ((rgb >> 16) & 255) / 255.f,
                                 ((rgb >> 8) & 255) / 255.f,
                                 (rgb & 255) / 255.f,
                                 alpha};
                }
            };
            auto quad = [&](Point a, Point b, Point c, Point d, unsigned rgb, float alpha)
            {
                triangle(a, b, c, rgb, alpha);
                triangle(a, c, d, rgb, alpha);
            };
            const bool lumia = (flags & Lumia) != 0;
            const bool road = (flags & Road) != 0;
            unsigned tile = road ? 0x26364A : ((flags & Lot) ? 0x465164 : 0x3A495C);
            if (lumia)
            {
                tile = road ? 0x304C59 : ((flags & Alternate) ? 0x24464B : 0x203E44);
            }
            quad({0, -23.5f}, {47.3f, 0}, {0, 23.5f}, {-47.3f, 0}, tile, 1);
            if (flags & Plaza)
            {
                quad({0, -22}, {45, 0}, {0, 22}, {-45, 0}, lumia ? 0x315D61 : 0x46566A, 1);
            }
            if (flags & Marking)
            {
                const float x = .23f * 48;
                const float y = .23f * 24;
                const float length = std::hypot(x, y);
                const float nx = -y / length;
                const float ny = x / length;
                quad({-x + nx, -y + ny},
                     {x + nx, y + ny},
                     {x - nx, y - ny},
                     {-x - nx, -y - ny},
                     lumia ? 0x7FD5BB : 0xB7A68B,
                     .45f);
            }
            if (flags & Sparkle)
            {
                for (unsigned index = 0; index < 16; ++index)
                {
                    const Point a = catalog.arcs[16][index];
                    const Point b = catalog.arcs[16][index + 1];
                    triangle({}, {2 * a.x, 2 * a.y}, {2 * b.x, 2 * b.y}, 0x8DE2B8, .5f);
                }
            }
        }
    }

    std::filesystem::path CacheDirectory()
    {
        wchar_t executable[32768];
        const DWORD length = GetModuleFileNameW(nullptr, executable, _countof(executable));
        if (!length || length >= _countof(executable))
        {
            return {};
        }
        return std::filesystem::path(executable).parent_path() / L"Cache";
    }
} // namespace

namespace mesh
{
    Source Load(Catalog& catalog)
    {
        const auto directory = CacheDirectory();
        if (!directory.empty())
        {
            const auto file = directory / L"meshes.bin";
            {
                std::ifstream input(file, std::ios::binary);
                Header header{};
                if (input.read(reinterpret_cast<char*>(&header), sizeof(header))
                    && header.magic == Magic && header.version == Version
                    && header.bytes == sizeof(catalog)
                    && input.read(reinterpret_cast<char*>(&catalog), sizeof(catalog))
                    && input.peek() == std::ios::traits_type::eof()
                    && Checksum(catalog) == header.checksum)
                {
                    return Source::Disk;
                }
            }
            Generate(catalog);
            std::error_code error;
            std::filesystem::create_directories(directory, error);
            if (!error)
            {
                const auto temporary =
                    directory / (L"meshes." + std::to_wstring(GetCurrentProcessId()) + L".tmp");
                const Header header{Magic, Version, sizeof(catalog), Checksum(catalog)};
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                output.write(reinterpret_cast<const char*>(&header), sizeof(header));
                output.write(reinterpret_cast<const char*>(&catalog), sizeof(catalog));
                output.close();
                if (output
                    && MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING))
                {
                    return Source::GeneratedAndSaved;
                }
                std::filesystem::remove(temporary, error);
            }
        }
        else
        {
            Generate(catalog);
        }
        return Source::GeneratedInMemory;
    }

    const char* SourceName(Source source)
    {
        switch (source)
        {
        case Source::Disk:
            return "disk";
        case Source::GeneratedAndSaved:
            return "generated_saved";
        default:
            return "generated_memory";
        }
    }
} // namespace mesh
