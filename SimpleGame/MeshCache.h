#pragma once

#include <array>
#include <cstdint>

namespace mesh
{
    constexpr unsigned TileVariants = 128;
    constexpr unsigned TileVertices = 66;
    constexpr unsigned ArcSegments = 80;

    enum TileFlag : unsigned
    {
        Lumia = 1u << 0,
        Lot = 1u << 1,
        Plaza = 1u << 2,
        Road = 1u << 3,
        Alternate = 1u << 4,
        Marking = 1u << 5,
        Sparkle = 1u << 6
    };

    struct Point
    {
        float x = 0;
        float y = 0;
    };

    struct TileVertex
    {
        float x, y, z, w;
        float r, g, b, a;
    };

    struct Catalog
    {
        std::array<TileVertex, TileVariants * TileVertices> tiles{};
        std::array<std::array<Point, ArcSegments + 1>, ArcSegments + 1> arcs{};
        std::array<Point, 36> corners{};
    };

    enum class Source
    {
        Disk,
        GeneratedAndSaved,
        GeneratedInMemory
    };

    // The catalog is small and versioned. Failure to read or write it is harmless.
    Source Load(Catalog& catalog);
    const char* SourceName(Source source);
} // namespace mesh
