#pragma once

#include "Renderer.h"
#include <cmath>
#include <cstdint>

namespace prototype
{
    namespace layout
    {
        constexpr double Pi = 3.141592653589793;
        constexpr float IsoTileX = 48.0f;
        constexpr float IsoTileY = 24.0f;
        constexpr int RoadSpacing = 6;
        constexpr int BuildingSpacing = 4;
        constexpr int LotTileRadius = 1;
        constexpr double BuildingWidth = 1.85;
        constexpr double BuildingDepth = 1.65;
        constexpr double CafeX = 2.0;
        constexpr double CafeY = -3.0;
        constexpr double CafeWidth = 2.6;
        constexpr double CafeDepth = 1.5;
        constexpr double CafeRoofWidth = 2.8;
        constexpr double CafeRoofDepth = 1.7;
        constexpr float CafeWallHeight = 70;
        constexpr float CafeRoofHeight = 77;
        constexpr double LotSize = 2 * LotTileRadius + 1;
        constexpr double PlayerClearance = .12;
        static_assert(BuildingWidth < LotSize && BuildingDepth < LotSize,
                      "Building must fit inside its lot");
        static_assert(CafeRoofWidth < LotSize && CafeRoofDepth < LotSize,
                      "Cafe roof must fit inside its lot");

        inline Vec2 Project(double x, double y, double cameraX, double cameraY, float height = 0)
        {
            const double dx = x - cameraX;
            const double dy = y - cameraY;
            return {float(710 + (dx - dy) * IsoTileX), float(485 + (dx + dy) * IsoTileY - height)};
        }

        inline Vec2 ProjectGroundRadius(double radius)
        {
            const float span = static_cast<float>(radius * std::sqrt(2.0));
            return {span * IsoTileX, span * IsoTileY};
        }

        inline Color C(unsigned rgb, float alpha = 1)
        {
            return Color(((rgb >> 16) & 255) / 255.f,
                         ((rgb >> 8) & 255) / 255.f,
                         (rgb & 255) / 255.f,
                         alpha);
        }

        inline Color Tint(Color c, float value)
        {
            return Color(c.r * value, c.g * value, c.b * value, c.a).Emissive(c.emission);
        }

        inline uint32_t Hash(int x, int y, int salt = 0)
        {
            uint32_t v =
                uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(salt) * 2246822519u;
            v = (v ^ (v >> 13)) * 1274126177u;
            return v ^ (v >> 16);
        }

        inline int Mod(int n, int m)
        {
            return (n % m + m) % m;
        }

        inline bool PlazaTile(int x, int y)
        {
            return std::abs(x) < 3 && std::abs(y) < 3;
        }

        inline bool RoadGridTile(int x, int y)
        {
            return Mod(x, RoadSpacing) == 0 || Mod(y, RoadSpacing) == 0;
        }

        inline bool CityRoadTile(int x, int y)
        {
            return !PlazaTile(x, y) && RoadGridTile(x, y);
        }

        inline bool DecorationAnchor(int x, int y)
        {
            return !(std::abs(x) < 5 && std::abs(y) < 5) && Mod(x, BuildingSpacing) == 0
                   && Mod(y, BuildingSpacing) == 0;
        }

        inline bool LotAvoidsRoad(double x, double y)
        {
            // Tiles are centered on integer coordinates, with boundaries at +/-0.5.
            // Exact boundary contact is allowed; any overlap with a road tile is rejected.
            const int firstX = int(std::floor(x - LotSize * .5 + .5));
            const int lastX = int(std::ceil(x + LotSize * .5 + .5)) - 1;
            const int firstY = int(std::floor(y - LotSize * .5 + .5));
            const int lastY = int(std::ceil(y + LotSize * .5 + .5)) - 1;
            for (int tx = firstX; tx <= lastX; ++tx)
            {
                for (int ty = firstY; ty <= lastY; ++ty)
                {
                    if (CityRoadTile(tx, ty))
                    {
                        return false;
                    }
                }
            }
            return true;
        }

        inline bool CityBuildingAt(int x, int y)
        {
            return DecorationAnchor(x, y) && LotAvoidsRoad(x, y);
        }

        inline bool CityLotTile(int x, int y)
        {
            if (std::abs(x - int(CafeX)) <= LotTileRadius
                && std::abs(y - int(CafeY)) <= LotTileRadius)
            {
                return true;
            }
            const int bx = int(std::round(double(x) / BuildingSpacing)) * BuildingSpacing;
            const int by = int(std::round(double(y) / BuildingSpacing)) * BuildingSpacing;
            return std::abs(x - bx) <= LotTileRadius && std::abs(y - by) <= LotTileRadius
                   && CityBuildingAt(bx, by);
        }

        inline float Distance(double ax, double ay, double bx, double by)
        {
            return float(std::hypot(ax - bx, ay - by));
        }

    } // namespace layout
} // namespace prototype
