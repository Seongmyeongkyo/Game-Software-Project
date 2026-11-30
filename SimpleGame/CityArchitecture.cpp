#include "stdafx.h"
#include "CityArchitecture.h"
#include "SceneDrawing.h"
#include "WorldLayout.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace prototype
{
    namespace
    {
        using namespace layout;

        enum class BuildingStyle
        {
            GardenTerraces,
            GlassTower,
            MediaBuilding,
            UtilityTower
        };

        struct Tier
        {
            double widthScale;
            double depthScale;
            float height;
        };

        struct BuildingDesign
        {
            std::array<Tier, 3> tiers;
            unsigned shell;
            unsigned glass;
            unsigned light;

            constexpr float RoofHeight() const
            {
                return tiers[0].height + tiers[1].height + tiers[2].height;
            }
        };

        constexpr BuildingDesign Garden{{{{1, 1, 43}, {.80, .78, 40}, {.58, .55, 35}}},
                                        0x547477,
                                        0x263F48,
                                        0xA8E5AC};
        constexpr BuildingDesign Glass{{{{1, 1, 23}, {.84, .85, 129}, {.65, .67, 16}}},
                                       0x537887,
                                       0x25485C,
                                       0x83E2F5};
        constexpr BuildingDesign Media{{{{1, 1, 29}, {.97, .92, 76}, {.71, .68, 34}}},
                                       0x666082,
                                       0x342D50,
                                       0xE8A6ED};
        constexpr BuildingDesign Utility{{{{1, 1, 25}, {.80, .81, 105}, {.61, .66, 47}}},
                                         0x726C81,
                                         0x434357,
                                         0xF3C187};
        constexpr std::array Designs{Garden, Glass, Media, Utility};

        // Solid structures leave the existing low air lane clear.
        static_assert(Garden.RoofHeight() <= 190 && Glass.RoofHeight() <= 190
                      && Media.RoofHeight() <= 190 && Utility.RoofHeight() <= 190);

        struct Facade
        {
            Vec2 from;
            Vec2 to;

            Vec2 Point(float across, float height) const
            {
                return {from.x + (to.x - from.x) * across,
                        from.y + (to.y - from.y) * across - height};
            }

            void Inset(Renderer& renderer,
                       float start,
                       float end,
                       float bottom,
                       float top,
                       Color color) const
            {
                renderer.Polygon(
                    {Point(start, bottom), Point(end, bottom), Point(end, top), Point(start, top)},
                    color);
            }
        };

        void DrawFacade(Renderer& renderer,
                        const Facade& face,
                        const BuildingDesign& design,
                        BuildingStyle style,
                        float height,
                        uint32_t seed)
        {
            const auto trim = C(design.light, .72f).Emissive(.75f);
            if (height < 37)
            {
                face.Inset(renderer, .09f, .91f, 5, height - 6, C(design.glass));
                face.Inset(renderer, .09f, .91f, height - 8, height - 5, trim);
                face.Inset(renderer, .38f, .65f, 3, height - 9, C(design.light, .26f));
                return;
            }

            face.Inset(renderer, .08f, .92f, 7, height - 7, C(design.glass));
            const bool ribbon =
                style == BuildingStyle::MediaBuilding || style == BuildingStyle::UtilityTower;
            const int rows = int(height / 19);
            const int columns = ribbon ? 2 : 4;
            const float floorHeight = (height - 14) / rows;
            for (int row = 0; row < rows; ++row)
            {
                const float bottom = 8 + row * floorHeight;
                for (int column = 0; column < columns; ++column)
                {
                    const unsigned key = Hash(int(seed & 0xFFFF), row * 5 + column, 11);
                    const float start = .12f + .76f * column / columns;
                    const float end = .12f + .76f * (column + 1) / columns - .035f;
                    const auto pane =
                        key % 5 == 0 ? C(design.light, .15f)
                                     : C(design.light, .38f + float(key % 4) * .09f).Emissive(.50f);
                    face.Inset(renderer, start, end, bottom, bottom + floorHeight * .54f, pane);
                }
            }
            if (style == BuildingStyle::GlassTower || style == BuildingStyle::UtilityTower)
            {
                face.Inset(renderer, .035f, .075f, 3, height - 3, trim);
                face.Inset(renderer, .925f, .965f, 3, height - 3, trim);
            }
            else
            {
                face.Inset(renderer, .06f, .94f, height - 6, height - 3, trim);
            }
        }

        void DrawGarden(Renderer& renderer,
                        SceneDrawing& drawing,
                        double x,
                        double y,
                        double width,
                        double depth,
                        float height)
        {
            for (int i = -1; i <= 1; ++i)
            {
                const auto plant = drawing.Iso(x + width * .43, y + depth * .29 * i, height + 3);
                renderer.Rect(plant.x - 5, plant.y - 2, 10, 5, C(0x374D50));
                renderer
                    .Ellipse(plant.x - 1, plant.y - 4, 6, 4, 16, C(i == 0 ? 0x72B896 : 0x589F82));
            }
        }

        void DrawChamferedTier(Renderer& renderer,
                               SceneDrawing& drawing,
                               double x,
                               double y,
                               double width,
                               double depth,
                               double cut,
                               float base,
                               float height,
                               Color paint,
                               Color trim)
        {
            const double left = x - width * .5;
            const double right = x + width * .5;
            const double near = y + depth * .5;
            const double far = y - depth * .5;
            const std::array footprint{drawing.Iso(left + cut, far, base),
                                       drawing.Iso(right - cut, far, base),
                                       drawing.Iso(right, far + cut, base),
                                       drawing.Iso(right, near - cut, base),
                                       drawing.Iso(right - cut, near, base),
                                       drawing.Iso(left + cut, near, base),
                                       drawing.Iso(left, near - cut, base),
                                       drawing.Iso(left, far + cut, base)};
            auto roof = footprint;
            for (auto& corner : roof)
            {
                corner.y -= height;
            }
            for (size_t i = 0; i < roof.size(); ++i)
            {
                const size_t next = (i + 1) % roof.size();
                if (footprint[i].x > footprint[next].x)
                {
                    renderer.Polygon({footprint[i], footprint[next], roof[next], roof[i]},
                                     Tint(paint, i == 3 ? .46f : .70f));
                    renderer.Line(roof[i], roof[next], 1.6f, trim);
                }
            }
            for (size_t i = 1; i + 1 < roof.size(); ++i)
            {
                renderer.Polygon({roof[0], roof[i], roof[i + 1]}, paint);
            }
            renderer.Line(roof[3], footprint[3], 1.8f, trim);
            renderer.Line(roof[4], footprint[4], 1.5f, trim);
        }

        enum class ProjectionKind
        {
            PostOffice,
            Media,
            AirQuality
        };

        constexpr float PostOfficeSignWidth = 82;
        constexpr float MediaSignWidth = 69;
        constexpr unsigned MediaColors[] = {0x93D9F5, 0xD8ADEA, 0xEDAFC7};

        float ProjectionOpacity(const RenderContext& context, Vec2 center, float halfWidth)
        {
            const auto& view = context.view;
            auto overlap = [&](double x, double y, float height)
            {
                const auto foot = Project(x, y, view.cameraX, view.cameraY);
                const float dx = std::max(0.f, std::abs(center.x - foot.x) - halfWidth);
                const float dy = std::max(0.f, std::abs(center.y - (foot.y - height)) - height);
                return std::max(0.f, 1 - dx / 26) * std::max(0.f, 1 - dy / 23);
            };

            float covered = overlap(context.state.x, context.state.y, 30);
            for (const auto& anchor : echo::QuestAnchors())
            {
                if (anchor.npc && anchor.realm == context.state.realm)
                {
                    covered = std::max(covered, overlap(anchor.x, anchor.y, 41));
                }
            }
            return 1 - .82f * covered;
        }

        void DrawSignFrame(Renderer& renderer,
                           Vec2 p,
                           float halfWidth,
                           double time,
                           unsigned hue,
                           float opacity)
        {
            const float top = p.y - 23;
            const float bottom = p.y + 14;
            const float left = p.x - halfWidth;
            const float right = p.x + halfWidth;
            const auto line = C(hue, .67f * opacity).Emissive(.80f);
            renderer.Polygon({{left, top + 6},
                              {left + 8, top},
                              {right, top},
                              {right, bottom - 6},
                              {right - 8, bottom},
                              {left, bottom}},
                             C(0x163751, .76f * opacity));
            renderer.Line({left, top + 6}, {left + 8, top}, 1.6f, line);
            renderer.Line({left + 8, top}, {right, top}, 1.4f, line);
            renderer.Line({right, bottom - 6}, {right - 8, bottom}, 1.6f, line);
            renderer.Line({right - 8, bottom}, {left, bottom}, 1.4f, line);
            for (int i = 0; i < 5; ++i)
            {
                renderer.Rect(left + 4,
                              top + 7 + 6 * i,
                              halfWidth * 2 - 8,
                              1,
                              C(hue, .11f * opacity));
            }
            const float scan = top + 6 + 25 * float(std::fmod(time * .58, 1.));
            renderer.Rect(left + 5,
                          scan,
                          halfWidth * 2 - 10,
                          2,
                          C(hue, .32f * opacity).Emissive(.65f));
        }

        void DrawPostOffice(Renderer& renderer, Vec2 p, double time, float opacity)
        {
            DrawSignFrame(renderer, p, PostOfficeSignWidth, time, 0x7EE1EC, opacity);
            const auto line = C(0xB6FAF1, opacity).Emissive(.7f);
            const float x = p.x - 60;
            const float y = p.y - 5;
            renderer.Line({x - 11, y - 7}, {x + 12, y - 7}, 1.6f, line);
            renderer.Line({x - 11, y + 7}, {x + 12, y + 7}, 1.6f, line);
            renderer.Line({x - 11, y - 7}, {x - 11, y + 7}, 1.6f, line);
            renderer.Line({x + 12, y - 7}, {x + 12, y + 7}, 1.6f, line);
            renderer.Line({x - 11, y - 7}, {x, y + 1}, 1.6f, line);
            renderer.Line({x, y + 1}, {x + 12, y - 7}, 1.6f, line);
            renderer.Text(p.x - 42, p.y - 17, L"달빛 우체국", 18, C(0xE1F5F3, opacity), 600);
        }

        void DrawMediaSign(Renderer& renderer,
                           Vec2 p,
                           double time,
                           unsigned notice,
                           unsigned hue,
                           float opacity)
        {
            constexpr const wchar_t* titles[] = {L"공중 교통망", L"달빛 방송망", L"기억 극장"};
            DrawSignFrame(renderer, p, MediaSignWidth, time, hue, opacity);
            const Vec2 center{p.x - 50, p.y - 5};
            const auto signal = C(hue, opacity).Emissive(.6f);
            if (notice == 0)
            {
                renderer.Line({center.x - 9, center.y + 5}, center, 1.5f, signal);
                renderer.Line(center, {center.x + 9, center.y - 5}, 1.5f, signal);
                renderer.Circle(center.x + 9, center.y - 5, 2.2f, signal);
                renderer.Circle(center.x - 9, center.y + 5, 2.2f, signal);
            }
            else if (notice == 1)
            {
                renderer.Circle(center.x, center.y, 2.5f, signal);
                const float pulse = float(std::fmod(time * .80, 1.));
                renderer.Ring(center, 6, 6, 1.2f, C(hue, .60f * opacity));
                renderer.Ring(center,
                              7 + pulse * 7,
                              7 + pulse * 7,
                              1.2f,
                              C(hue, .63f * (1 - pulse) * opacity));
            }
            else
            {
                renderer.Polygon({{center.x, center.y - 9},
                                  {center.x + 8, center.y},
                                  {center.x, center.y + 9},
                                  {center.x - 8, center.y}},
                                 C(hue, .43f * opacity).Emissive(.7f));
                renderer.Line({center.x - 8, center.y}, {center.x + 8, center.y}, 1.5f, signal);
            }
            renderer.Text(p.x - 30, p.y - 16, titles[notice], 15, C(0xF4E5F3, opacity), 600);
        }

        void DrawAirQuality(Renderer& renderer, Vec2 p, double time, float opacity)
        {
            const unsigned hue = 0xADE7BC;
            constexpr float width = 26;
            constexpr float height = 28;
            renderer
                .Ellipse(p.x, p.y, width, height, 28, C(0x418C90, .27f * opacity).Emissive(.28f));
            renderer.Ring(p, width, height, 1.5f, C(hue, .64f * opacity).Emissive(.55f));
            const float longitude = width * (.16f + .82f * float(std::abs(std::sin(time * 1.15))));
            renderer.Ring(p, longitude, height, 1.1f, C(hue, .50f * opacity));
            renderer.Ring(p, width, 10, 1.1f, C(hue, .48f * opacity));
            const float scan = 2 * float(std::fmod(time * .42, 1.)) - 1;
            const float span = width * std::sqrt(1 - scan * scan);
            renderer.Line({p.x - span, p.y + scan * height},
                          {p.x + span, p.y + scan * height},
                          1.9f,
                          C(0xD1F5DC, .55f * opacity).Emissive(.64f));
        }

        class BuildingProjection : public Actor
        {
        public:
            BuildingProjection(ProjectionKind kind, float roof, double phase, unsigned notice = 0)
                : Actor("hologram", ActorLayer::World),
                  m_Kind(kind),
                  m_Phase(phase),
                  m_Notice(notice)
            {
                SetPosition(0, 0, roof);
                SetSortOrder(.01);
            }

            void Update(double, const SceneContext& context) override
            {
                const auto p = WorldPosition();
                const auto& view = context.view;
                const auto screen = Project(p.x, p.y, view.cameraX, view.cameraY, float(p.z));
                SetContentVisible(screen.x > -90 && screen.x < 1530 && screen.y > -20
                                  && screen.y < 1010);
            }

            void Draw(RenderContext& context) const override
            {
                const auto p = WorldPosition();
                SceneDrawing drawing(context);
                auto& renderer = context.renderer;
                const auto base = drawing.Iso(p.x, p.y);
                const double time = m_Phase + context.view.time;
                const float hover = 2.2f * float(std::sin(time * 1.6));
                const Vec2 center{base.x, base.y - 46 + hover};
                const bool airQuality = m_Kind == ProjectionKind::AirQuality;
                const bool postOffice = m_Kind == ProjectionKind::PostOffice;
                const bool onAir = m_Notice == 1 && context.state.broadcasting;
                const unsigned hue =
                    airQuality
                        ? 0xADE7BC
                        : (postOffice ? 0x7EE1EC : (onAir ? 0xEDB3A8 : MediaColors[m_Notice]));
                const float width =
                    airQuality ? 26.f : (postOffice ? PostOfficeSignWidth : MediaSignWidth);
                const float opacity =
                    ProjectionOpacity(context, {center.x, center.y - float(p.z)}, width);
                renderer.Ellipse(base.x, base.y - 2, 17, 7, 18, C(0x2B4053));
                renderer.Ellipse(base.x, base.y - 4, 9, 3.7f, 16, C(hue, .8f).Emissive(.8f));
                const float beam = airQuality ? 24.f : 45.f;
                const float bottom = center.y + (airQuality ? 21.f : 13.f);
                renderer.Polygon({{base.x - 7, base.y - 4},
                                  {base.x + 7, base.y - 4},
                                  {center.x + beam, bottom},
                                  {center.x - beam, bottom}},
                                 C(hue, .09f * opacity).Emissive(.35f));

                switch (m_Kind)
                {
                case ProjectionKind::PostOffice:
                    DrawPostOffice(renderer, center, time, opacity);
                    break;
                case ProjectionKind::Media:
                    DrawMediaSign(renderer, center, time, m_Notice, hue, opacity);
                    break;
                case ProjectionKind::AirQuality:
                    DrawAirQuality(renderer, center, time, opacity);
                    break;
                }
            }

        private:
            ProjectionKind m_Kind;
            double m_Phase;
            unsigned m_Notice;
        };
    } // namespace

    CityBuilding::CityBuilding(int cellX, int cellY)
        : Actor("building"),
          m_Seed(Hash(cellX, cellY, 103)),
          m_ModelKey(nullptr),
          m_RoofHeight(0)
    {
        SetCollider(BuildingWidth * .5, BuildingDepth * .5, PlayerClearance);
        const auto type = static_cast<BuildingStyle>(m_Seed % Designs.size());
        const auto& design = Designs[static_cast<size_t>(type)];
        constexpr const char* keys[] = {"world:GardenTerraces",
                                        "world:GlassTower",
                                        "world:MediaBuilding",
                                        "world:UtilityTower"};
        m_ModelKey = keys[static_cast<size_t>(type)];
        m_RoofHeight = design.RoofHeight();
        if (cellX == -4 && cellY == -8)
        {
            m_ModelKey = "world:Mion";
        }
        else if (cellX == -8 && cellY == 4)
        {
            m_ModelKey = "world:Yunseo";
        }
        else if (cellX == 4 && cellY == 8)
        {
            m_ModelKey = "world:Ihyeon";
        }
        const double phase = (m_Seed % 256) / 28.;
        if (type == BuildingStyle::MediaBuilding)
        {
            Spawn<BuildingProjection>(ProjectionKind::Media,
                                      m_RoofHeight,
                                      phase,
                                      (m_Seed >> 9) % 3);
        }
        else if (type == BuildingStyle::UtilityTower)
        {
            Spawn<BuildingProjection>(ProjectionKind::AirQuality, m_RoofHeight, phase);
        }
    }

    void CityBuilding::Update(double, const SceneContext& context)
    {
        const auto p = WorldPosition();
        SetContentVisible(Distance(p.x, p.y, context.state.x, context.state.y) < 15);
    }

    void CityBuilding::Draw(RenderContext& context) const
    {
        const auto type = static_cast<BuildingStyle>(m_Seed % Designs.size());
        const auto& design = Designs[static_cast<size_t>(type)];
        const auto p = WorldPosition();
        SceneDrawing drawing(context);
        auto& renderer = context.renderer;
        if (renderer.DrawFittedModel(
                m_ModelKey,
                drawing.Iso(p.x, p.y),
                {float(BuildingWidth), float(BuildingDepth), m_RoofHeight / 48.f},
                Pi))
        {
            return;
        }
        float base = 0;
        for (size_t i = 0; i < design.tiers.size(); ++i)
        {
            const auto& tier = design.tiers[i];
            const double width = BuildingWidth * tier.widthScale;
            const double depth = BuildingDepth * tier.depthScale;
            const auto paint = Tint(C(design.shell), i == 0 ? .78f : (i == 2 ? 1.10f : 1.f));
            const double cut = (type == BuildingStyle::GlassTower && i == 1)
                                       || (type == BuildingStyle::UtilityTower && i == 2)
                                   ? .18
                                   : 0;
            if (cut > 0)
            {
                DrawChamferedTier(renderer,
                                  drawing,
                                  p.x,
                                  p.y,
                                  width,
                                  depth,
                                  cut,
                                  base,
                                  tier.height,
                                  paint,
                                  C(design.light, .71f).Emissive(.65f));
            }
            else
            {
                drawing.Box(p.x, p.y, width, depth, tier.height, paint, base);
            }
            const Facade west{drawing.Iso(p.x - width * .5 + cut, p.y + depth * .5, base),
                              drawing.Iso(p.x + width * .5 - cut, p.y + depth * .5, base)};
            const Facade east{drawing.Iso(p.x + width * .5, p.y + depth * .5 - cut, base),
                              drawing.Iso(p.x + width * .5, p.y - depth * .5 + cut, base)};
            DrawFacade(renderer, west, design, type, tier.height, m_Seed + uint32_t(i));
            DrawFacade(renderer, east, design, type, tier.height, m_Seed + 21 + uint32_t(i));

            if (type == BuildingStyle::GardenTerraces)
            {
                DrawGarden(renderer, drawing, p.x, p.y, width, depth, base + tier.height);
            }
            base += tier.height;
        }
    }

    void AddPostOfficeHologram(Actor& building)
    {
        building.Spawn<BuildingProjection>(ProjectionKind::PostOffice, CafeRoofHeight, 0.);
    }
} // namespace prototype
