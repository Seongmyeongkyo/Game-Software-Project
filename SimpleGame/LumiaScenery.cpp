#include "stdafx.h"
#include "LumiaScenery.h"
#include "Actor.h"
#include "SceneContext.h"
#include "WorldLayout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace prototype
{
    namespace
    {
        using namespace layout;
        constexpr int ScenerySalt = 137;

        enum class SceneryKind
        {
            EchoTree,
            CrystalCluster,
            FloatingArchive,
            LowGrowth,
            Grove
        };

        struct Palette
        {
            unsigned shadow;
            unsigned body;
            unsigned light;
            unsigned spark;
        };

        constexpr std::array<Palette, 3> Palettes{{{0x223648, 0x428583, 0x8CCCB6, 0xC4EDDA},
                                                   {0x2E2C4B, 0x625788, 0xAAA2D4, 0xD7CEED},
                                                   {0x273A53, 0x496D90, 0x91B9D8, 0xC5DDEE}}};

        struct Model
        {
            Vec2 base;
            const Palette& colors;
            float scale;
            float opacity;

            Vec2 Point(float x, float y) const
            {
                return {base.x + x * scale, base.y + y * scale};
            }
        };

        void DrawLeaf(Renderer& renderer, Vec2 center, float length, float depth, Color color)
        {
            renderer.Polygon({{center.x - length, center.y + depth * .25f},
                              {center.x - length * .25f, center.y - depth},
                              {center.x + length, center.y - depth * .25f},
                              {center.x + length * .3f, center.y + depth}},
                             color);
        }

        void DrawEchoTree(Renderer& renderer, const Model& tree, uint32_t seed, double time)
        {
            const auto point = [&](float x, float y)
            {
                return tree.Point(x, y);
            };
            const auto& colors = tree.colors;
            const float opacity = tree.opacity;
            const float bend = seed & 1 ? 1.f : -1.f;
            renderer.Ellipse(tree.base.x,
                             tree.base.y + 3,
                             30 * tree.scale,
                             10 * tree.scale,
                             20,
                             C(colors.shadow, .51f * opacity));
            renderer.Polygon({point(-13, 4), point(-4, -12), point(3, -13), point(8, -2)},
                             C(colors.shadow, opacity));
            renderer.Line(point(1, 0),
                          point(-2 * bend, -20),
                          4.2f * tree.scale,
                          C(colors.body, opacity));
            renderer.Line(point(-2 * bend, -20),
                          point(6 * bend, -45),
                          3.8f * tree.scale,
                          C(colors.body, opacity));

            constexpr float tips[][2] = {{-24, -43}, {13, -61}, {28, -34}};
            for (size_t index = 0; index < std::size(tips); ++index)
            {
                const float x = tips[index][0] * bend;
                const float y = tips[index][1];
                const float sway = 1.7f * float(std::sin(time + index * 1.8));
                const auto joint = point(x * .48f, y * .63f);
                const auto tip = point(x, y);
                renderer.Line(point(-2 * bend, -23),
                              joint,
                              3.2f * tree.scale,
                              C(colors.body, opacity));
                renderer.Line(joint, tip, 2.3f * tree.scale, C(colors.light, .54f * opacity));
                const auto outer = point(x + 7 * bend + sway, y - 4);
                DrawLeaf(renderer,
                         outer,
                         17 * tree.scale,
                         7 * tree.scale,
                         C(colors.body, .90f * opacity));
                DrawLeaf(renderer,
                         point(x - sway, y - 8),
                         13 * tree.scale,
                         5 * tree.scale,
                         C(colors.light, .65f * opacity).Emissive(.28f));
                DrawLeaf(renderer,
                         point(x - 8 * bend, y - 2),
                         8 * tree.scale,
                         4 * tree.scale,
                         C(colors.light, .46f * opacity));
                const auto mote = point(x + sway * 2, y - 14 - sway);
                renderer.Rect(mote.x, mote.y, 2, 2, C(colors.spark, .57f * opacity).Emissive(.37f));
            }
        }

        void DrawCrystal(Renderer& renderer, const Model& cluster, uint32_t seed, double time)
        {
            const auto& colors = cluster.colors;
            const float opacity = cluster.opacity;
            renderer.Ellipse(cluster.base.x,
                             cluster.base.y + 2,
                             30 * cluster.scale,
                             10 * cluster.scale,
                             20,
                             C(colors.shadow, .57f * opacity));
            constexpr float centers[] = {-22, 17, -10, 7};
            const float shimmer = .78f + .18f * float(std::sin(time * 1.8));
            for (size_t i = 0; i < std::size(centers); ++i)
            {
                const float height = 15 + float((seed >> (5 * i)) % 13) + i * 5;
                const float x = centers[i];
                const float spread = 5.5f + i;
                const float tilt = (i % 2 == 0 ? -1.0f : 1.0f) * (3 + i);
                const auto tip = cluster.Point(x + tilt, -height);
                const auto center = cluster.Point(x, 2.f - float(i));
                const auto left = cluster.Point(x - spread, -height * .36f);
                const auto right = cluster.Point(x + spread, -height * .29f);
                renderer.Polygon({tip, right, center, left}, C(colors.body, .94f * opacity));
                renderer.Polygon({tip, right, center},
                                 C(colors.light, shimmer * .62f * opacity).Emissive(.45f));
                renderer.Line(tip, center, 1.1f, C(colors.spark, .53f * opacity).Emissive(.40f));
            }
        }

        void DrawArchive(Renderer& renderer, const Model& archive, double time)
        {
            const auto& colors = archive.colors;
            const float opacity = archive.opacity;
            renderer.Ellipse(archive.base.x,
                             archive.base.y + 3,
                             31 * archive.scale,
                             11 * archive.scale,
                             20,
                             C(colors.shadow, .49f * opacity));
            constexpr float heights[] = {-6, -21, -37};
            for (size_t i = 0; i < std::size(heights); ++i)
            {
                const double phase = time * .9 + i * .85;
                const float x = 5 * float(std::sin(phase));
                const float y = heights[i] + 2.8f * float(std::cos(phase));
                const float radius = 22 - 4 * float(i);
                const auto left = archive.Point(x - radius, y);
                const auto front = archive.Point(x, y + 6);
                const auto right = archive.Point(x + radius, y);
                renderer.Polygon(
                    {left, front, archive.Point(x, y + 11), archive.Point(x - radius, y + 5)},
                    C(colors.shadow, opacity));
                renderer.Polygon(
                    {front, right, archive.Point(x + radius, y + 5), archive.Point(x, y + 11)},
                    C(colors.body, .88f * opacity));
                renderer.Polygon({left, archive.Point(x, y - 8), right, front},
                                 C(colors.body, .93f * opacity));
                renderer.Line(left, front, 1.4f, C(colors.light, .72f * opacity).Emissive(.36f));
                renderer.Line(front, right, 1.4f, C(colors.light, .57f * opacity).Emissive(.36f));
            }
            const auto light = archive.Point(8 * float(std::cos(time * 1.5)), -54);
            renderer.Rect(light.x - 2,
                          light.y - 2,
                          4,
                          4,
                          C(colors.spark, .74f * opacity).Emissive(.54f));
        }

        void DrawLowGrowth(Renderer& renderer, const Model& growth, uint32_t seed, double time)
        {
            const auto& colors = growth.colors;
            renderer.Ellipse(growth.base.x,
                             growth.base.y + 2,
                             23 * growth.scale,
                             7 * growth.scale,
                             16,
                             C(colors.shadow, .45f * growth.opacity));
            for (int i = 0; i < 4; ++i)
            {
                const float x = (i - 1.5f) * 9;
                const float y = float((seed >> (4 * i)) % 6) - 3;
                const float tip = x + 3 * float(std::sin(time + .7 * i));
                const float height = 7 + float((seed >> (5 * i)) % 7);
                const auto stalk = growth.Point(tip, y - height);
                renderer.Line(growth.Point(x, y),
                              stalk,
                              1.5f,
                              C(colors.body, .92f * growth.opacity));
                DrawLeaf(renderer,
                         stalk,
                         6.0f * growth.scale,
                         2.6f * growth.scale,
                         C(colors.light, .71f * growth.opacity).Emissive(.21f));
            }
        }

        class LumiaScenery final : public Actor
        {
        public:
            LumiaScenery(const char* name, SceneryKind kind, uint32_t seed, size_t palette)
                : Actor(name, ActorLayer::Scenery),
                  m_Kind(kind),
                  m_Seed(seed),
                  m_Palette(palette)
            {
            }

            void Update(double, const SceneContext& context) override
            {
                const auto p = WorldPosition();
                const auto& view = context.view;
                const auto foot = Project(p.x, p.y, view.cameraX, view.cameraY);
                const float distance = Distance(p.x, p.y, context.state.x, context.state.y);
                const float drawDistance = m_Kind == SceneryKind::Grove ? 18.f : 16.f;
                SetContentVisible(distance < drawDistance && foot.x >= -65 && foot.x <= 1505
                                  && foot.y >= -25 && foot.y <= 987);
                m_Opacity = .43f + .57f * std::clamp((distance - .55f) / 2.65f, 0.f, 1.f);
            }

            void Draw(RenderContext& context) const override
            {
                auto& renderer = context.renderer;
                const auto p = WorldPosition();
                const auto base = Project(p.x, p.y, context.view.cameraX, context.view.cameraY);
                const float scale = .88f + float((m_Seed >> 19) % 15) * .015f;
                const Model model{base, Palettes[m_Palette], scale, m_Opacity};
                const double time = context.view.time + (m_Seed % 512) / 73.;
                constexpr art::Point sizes[] = {{1.08f, .88f, 1.43f},
                                                {.88f, .76f, .91f},
                                                {.86f, .78f, 1.03f},
                                                {.78f, .64f, .28f},
                                                {1.18f, .96f, 1.47f}};
                auto importedFoot = base;
                if (m_Kind == SceneryKind::FloatingArchive)
                {
                    importedFoot.y -= 2.f * float(std::sin(time * 1.5));
                }
                if (!renderer.DrawFittedModel("world:" + Name(),
                                              importedFoot,
                                              sizes[static_cast<size_t>(m_Kind)],
                                              0,
                                              m_Opacity))
                {
                    switch (m_Kind)
                    {
                    case SceneryKind::EchoTree:
                    case SceneryKind::Grove:
                        DrawEchoTree(renderer, model, m_Seed, time);
                        break;
                    case SceneryKind::CrystalCluster:
                        DrawCrystal(renderer, model, m_Seed, time);
                        break;
                    case SceneryKind::FloatingArchive:
                        DrawArchive(renderer, model, time);
                        break;
                    case SceneryKind::LowGrowth:
                        DrawLowGrowth(renderer, model, m_Seed, time);
                        break;
                    }
                }

                if (m_Kind == SceneryKind::Grove && context.state.quests.GroveDecorated())
                {
                    for (int i = 0; i < 5; ++i)
                    {
                        const auto light = model.Point(-17 + i * 8.f, -7 - (i % 2) * 5.f);
                        renderer.Circle(light.x, light.y, 3.5f, C(0xDFC39F, .86f * m_Opacity));
                        renderer.Circle(light.x,
                                        light.y,
                                        1.5f,
                                        C(0xFFF0C3, m_Opacity).Emissive(.28f));
                    }
                }
            }

        private:
            SceneryKind m_Kind;
            uint32_t m_Seed;
            size_t m_Palette;
            float m_Opacity = 1;
        };

        bool InsideGardenBlock(int x, int y)
        {
            const int dx = Mod(x, RoadSpacing);
            const int dy = Mod(y, RoadSpacing);
            return dx >= 2 && dx <= RoadSpacing - 2 && dy >= 2 && dy <= RoadSpacing - 2;
        }

        bool IsSpacedStructure(int x, int y, uint32_t seed)
        {
            // Pick local minima so stacks and canopies have space between them.
            for (int dx = -1; dx <= 1; ++dx)
            {
                for (int dy = -1; dy <= 1; ++dy)
                {
                    if (InsideGardenBlock(x + dx, y + dy)
                        && Hash(x + dx, y + dy, ScenerySalt) < seed)
                    {
                        return false;
                    }
                }
            }
            return true;
        }
    } // namespace

    void PopulateLumiaScenery(Actor& cell, int x, int y)
    {
        if (RoadGridTile(x, y))
        {
            return;
        }
        const double hub = std::hypot(x, y);
        const int zx = int(std::floor(double(x) / echo::CombatZoneSize));
        const int zy = int(std::floor(double(y) / echo::CombatZoneSize));
        const auto arena = echo::CombatWorld::BossEncounterForZone(zx, zy);
        const double arenaDistance = arena ? std::hypot(x - arena->x, y - arena->y) : 100.0;
        const double arenaRadius = arena ? echo::CombatWorld::BossAttack(arena->kind).radius : 0.0;
        if (hub < echo::ResonanceHubRadius + .45 || arenaDistance < arenaRadius + .45)
        {
            return;
        }

        double landmarkDistance = 100;
        for (const auto& anchor : echo::QuestAnchors())
        {
            if (anchor.realm == 1)
            {
                landmarkDistance =
                    std::min(landmarkDistance, std::hypot(x - anchor.x, y - anchor.y));
            }
        }
        if (landmarkDistance < 1.4)
        {
            return;
        }

        const uint32_t seed = Hash(x, y, ScenerySalt);
        const size_t palette =
            Hash(int(std::floor(x / 24.)), int(std::floor(y / 24.)), 59) % Palettes.size();
        const bool tallSpace = InsideGardenBlock(x, y) && hub >= echo::ResonanceHubRadius + 1.1
                               && arenaDistance >= arenaRadius + 1.2 && landmarkDistance >= 2.15;
        if (tallSpace && x == -3 && y == -3)
        {
            cell.Spawn<LumiaScenery>("echo-tree", SceneryKind::EchoTree, seed, 0);
        }
        else if (tallSpace && IsSpacedStructure(x, y, seed))
        {
            constexpr SceneryKind kinds[] = {SceneryKind::EchoTree,
                                             SceneryKind::CrystalCluster,
                                             SceneryKind::FloatingArchive};
            constexpr const char* names[] = {"echo-tree", "crystal-cluster", "floating-archive"};
            const size_t type = (seed >> 7) % std::size(kinds);
            cell.Spawn<LumiaScenery>(names[type], kinds[type], seed, palette);
        }
        else if (seed % 7 == 0)
        {
            cell.Spawn<LumiaScenery>("low-growth", SceneryKind::LowGrowth, seed, palette);
        }
    }

    void AddLumiaGrove(Actor& landmark)
    {
        landmark.Spawn<LumiaScenery>("grove-tree", SceneryKind::Grove, 17, 0);
    }
} // namespace prototype
