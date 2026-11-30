#include "stdafx.h"
#include "CityTraffic.h"
#include "ActorCollection.h"
#include "SceneDrawing.h"
#include "WorldLayout.h"
#include <array>
#include <cmath>

namespace prototype
{
    namespace
    {
        using namespace layout;
        constexpr int DistrictSize = 2 * RoadSpacing;
        constexpr int DistrictRadius = 2;

        enum class VehicleKind
        {
            AirTaxi,
            DeliveryDrone,
            AirCleaner
        };

        struct VehicleCorner
        {
            double forward;
            double side;
        };

        struct VehiclePose
        {
            SceneDrawing& drawing;
            double x;
            double y;
            double forwardX;
            double forwardY;

            Vec2 Point(double forward, double side, float height) const
            {
                return drawing.Iso(x + forward * forwardX - side * forwardY,
                                   y + forward * forwardY + side * forwardX,
                                   height);
            }
        };

        template <size_t N>
        void DrawHull(Renderer& renderer,
                      const VehiclePose& pose,
                      const std::array<VehicleCorner, N>& corners,
                      float bottom,
                      float top,
                      Color paint,
                      double bottomScale = 1)
        {
            std::array<Vec2, N> upper;
            for (size_t i = 0; i < N; ++i)
            {
                upper[i] = pose.Point(corners[i].forward, corners[i].side, top);
            }
            for (size_t i = 0; i < N; ++i)
            {
                const size_t next = (i + 1) % N;
                // The projected edge points left on the sides facing the camera.
                if (upper[i].x > upper[next].x)
                {
                    const auto a = pose.Point(corners[i].forward * bottomScale,
                                              corners[i].side * bottomScale,
                                              bottom);
                    const auto b = pose.Point(corners[next].forward * bottomScale,
                                              corners[next].side * bottomScale,
                                              bottom);
                    renderer.Polygon({a, b, upper[next], upper[i]}, Tint(paint, .60f));
                    renderer.Line(upper[i], upper[next], 1.2f, Tint(paint, 1.16f));
                }
            }
            for (size_t i = 1; i + 1 < N; ++i)
            {
                renderer.Polygon({upper[0], upper[i], upper[i + 1]}, paint);
            }
        }

        void DrawAirTaxi(Renderer& renderer, const VehiclePose& pose, uint32_t seed)
        {
            constexpr std::array<VehicleCorner, 7> body{{{.91, -.24},
                                                         {.91, .24},
                                                         {.45, .39},
                                                         {-.73, .38},
                                                         {-.91, 0},
                                                         {-.73, -.38},
                                                         {.45, -.39}}};
            constexpr std::array<VehicleCorner, 4> canopy{
                {{.43, -.20}, {.43, .20}, {-.42, .23}, {-.42, -.23}}};
            constexpr unsigned paints[] = {0xE6C794, 0xCBDCDD, 0xB999CB};
            const Color paint = C(paints[seed % 3]);
            const Color cyan = C(0xA4F2FF).Emissive(1.35f);
            const Color tail = C(0xFF9A85).Emissive(1.0f);

            DrawHull(renderer, pose, body, -8, 3, paint, .87);
            DrawHull(renderer, pose, canopy, 3, 15, C(0x324E67), 1.2);
            renderer.Line(pose.Point(.36, -.18, 15), pose.Point(.36, .18, 15), 1.7f, C(0x92D1E0));
            renderer.Line(pose.Point(-.15, -.2, 15), pose.Point(-.15, .2, 15), 1.4f, C(0x789AAF));
            renderer.Line(pose.Point(-.54, -.30, 4), pose.Point(-.54, .30, 4), 2.8f, tail);
            for (double sign : {-1., 1.})
            {
                renderer.Line(pose.Point(.63, sign * .27, 5),
                              pose.Point(.87, sign * .22, 5),
                              3.1f,
                              cyan);
                renderer.Line(pose.Point(-.70, sign * .32, -3),
                              pose.Point(-.30, sign * .32, -3),
                              2.0f,
                              C(0x6CC7E5, .75f).Emissive(.7f));
            }
        }

        void DrawDeliveryDrone(Renderer& renderer, const VehiclePose& pose, double phase)
        {
            constexpr std::array<VehicleCorner, 4> cargo{
                {{.28, -.23}, {.28, .23}, {-.30, .23}, {-.30, -.23}}};
            constexpr std::array<VehicleCorner, 6> housing{
                {{.55, -.17}, {.55, .17}, {.23, .31}, {-.43, .25}, {-.47, -.25}, {.23, -.31}}};
            const Vec2 hub = pose.Point(0, 0, 0);
            for (double fore : {-.49, .49})
            {
                for (double side : {-.61, .61})
                {
                    const auto rotor = pose.Point(fore, side, 2);
                    renderer.Line(hub, rotor, 6, C(0x4D647E));
                    renderer.Ellipse(rotor.x, rotor.y, 10, 5, 16, C(0x152737));
                    renderer
                        .Ellipse(rotor.x, rotor.y, 8, 3.5f, 16, C(0x62BFD4, .70f).Emissive(.4f));
                    const float bladeX = 7.f * float(std::cos(phase + fore + side));
                    const float bladeY = 3.f * float(std::sin(phase + fore + side));
                    renderer.Line({rotor.x - bladeX, rotor.y - bladeY},
                                  {rotor.x + bladeX, rotor.y + bladeY},
                                  1.6f,
                                  C(0xCAF0F1, .82f));
                }
            }
            DrawHull(renderer, pose, cargo, -19, -4, C(0xC09568));
            DrawHull(renderer, pose, housing, -4, 5, C(0x879DB3), .83);
            renderer.Line(pose.Point(.22, 0, 6),
                          pose.Point(.48, 0, 6),
                          3,
                          C(0xC0EEFF).Emissive(1.25f));
            const Vec2 latch = pose.Point(-.31, 0, -10);
            renderer.Rect(latch.x - 2, latch.y - 1, 4, 4, C(0xF5D693));
        }

        void DrawAirCleaner(Renderer& renderer, const VehiclePose& pose, double phase)
        {
            const Vec2 hub = pose.Point(0, 0, 1);
            const Color mint = C(0x9DE7BA).Emissive(.6f);
            renderer.Ellipse(hub.x, hub.y + 7, 19, 9, 20, C(0x293B49));
            renderer.Ellipse(hub.x, hub.y, 23, 12, 24, C(0x7A9B9C));
            renderer.Ellipse(hub.x, hub.y - .7f, 18, 8, 20, C(0x213C42));
            for (int i = 0; i < 3; ++i)
            {
                const double angle = phase + i * 2 * Pi / 3;
                const Vec2 blade{hub.x + 14 * float(std::cos(angle)),
                                 hub.y + 6 * float(std::sin(angle))};
                renderer.Line(hub, blade, 3, mint);

                // A small, fading outlet pulse below the purifier.
                const float flow = float(std::fmod(phase / (2 * Pi) + i / 3., 1.));
                renderer.Ellipse(hub.x + (i - 1) * 8.f,
                                 hub.y + 10 + 19 * flow,
                                 3 + 4 * flow,
                                 1.8f + flow,
                                 16,
                                 C(0x97F0C8, .38f * (1 - flow)).Emissive(.35f));
            }
            renderer.Circle(hub.x, hub.y, 4, C(0xD1F5D9).Emissive(1.05f));
            renderer.Line({hub.x - 24, hub.y + 1}, {hub.x - 18, hub.y + 2}, 3, mint);
            renderer.Line({hub.x + 24, hub.y + 1}, {hub.x + 18, hub.y + 2}, 3, mint);
        }

        class VehicleShadow : public Actor
        {
        public:
            explicit VehicleShadow(VehicleKind kind)
                : Actor("shadow", ActorLayer::GroundEffect),
                  m_Kind(kind)
            {
            }

            void Update(double, const SceneContext&) override
            {
                SetPosition(0, 0, -Parent()->LocalPosition().z);
            }

            void Draw(RenderContext& context) const override
            {
                const auto position = WorldPosition();
                const auto foot = SceneDrawing(context).Iso(position.x, position.y);
                const bool low = m_Kind == VehicleKind::AirCleaner;
                context.renderer.Ellipse(foot.x + 4,
                                         foot.y + 2,
                                         low ? 26.f : 40.f,
                                         low ? 12.f : 16.f,
                                         20,
                                         C(0x07121C, low ? .34f : .22f));
            }

        private:
            VehicleKind m_Kind;
        };

        class AirVehicle : public Actor
        {
        public:
            AirVehicle(const char* name, VehicleKind kind, uint32_t seed, bool centralDistrict)
                : Actor(name, ActorLayer::Effect),
                  m_Kind(kind),
                  m_Seed(seed),
                  m_Phase(centralDistrict ? CentralPhase(kind) : 2 * Pi * (seed % 1024) / 1024)
            {
                Spawn<VehicleShadow>(kind);
            }

            void Update(double, const SceneContext& context) override
            {
                m_Time = context.view.time;
                const auto next = FlightAt(m_Time);
                const auto previous = FlightAt(m_Time - .06);
                const auto ahead = FlightAt(m_Time + .06);
                const double dx = ahead.x - previous.x;
                const double dy = ahead.y - previous.y;
                const double distance = std::hypot(dx, dy);
                if (distance > .00001)
                {
                    m_Forward = {dx / distance, dy / distance, 0};
                }
                SetPosition(next.x, next.y, next.z);

                const auto p = WorldPosition();
                const auto screen =
                    Project(p.x, p.y, context.view.cameraX, context.view.cameraY, float(p.z));
                SetContentVisible(screen.x >= -110 && screen.x <= 1550 && screen.y >= -95
                                  && screen.y <= 995);
                SetSortOrder(p.x + p.y + p.z / 24);
            }

            void Draw(RenderContext& context) const override
            {
                const auto position = WorldPosition();
                SceneDrawing drawing(context);
                const VehiclePose pose{drawing, position.x, position.y, m_Forward.x, m_Forward.y};
                const auto foot = drawing.Iso(position.x, position.y);
                const double yaw = std::atan2(m_Forward.x, -m_Forward.y);
                const auto* model = context.renderer.Models().Find("world:" + Name());
                if (m_Kind == VehicleKind::AirTaxi)
                {
                    DrawTrail(context.renderer, pose, position);
                }
                const float size = m_Kind == VehicleKind::AirTaxi
                                       ? .42f
                                       : (m_Kind == VehicleKind::AirCleaner ? .62f : .85f);
                const double rotorSpeed = m_Kind == VehicleKind::DeliveryDrone ? 16 : 3.5;
                if (context.renderer.DrawModel(
                        model,
                        foot,
                        {{size, size, size}, yaw, {}, 0, 1, m_Time * rotorSpeed + m_Phase}))
                {
                    return;
                }
                switch (m_Kind)
                {
                case VehicleKind::AirTaxi:
                    DrawAirTaxi(context.renderer, pose, m_Seed);
                    break;
                case VehicleKind::DeliveryDrone:
                    DrawDeliveryDrone(context.renderer, pose, m_Time * 16 + m_Phase);
                    break;
                case VehicleKind::AirCleaner:
                    DrawAirCleaner(context.renderer, pose, m_Time * 3.5 + m_Phase);
                    break;
                }
            }

        private:
            static double CentralPhase(VehicleKind kind)
            {
                // Stagger the first arrivals on either side of the plaza.
                switch (kind)
                {
                case VehicleKind::AirTaxi:
                    return .73;
                case VehicleKind::DeliveryDrone:
                    return 2.2;
                default:
                    return 4.1;
                }
            }

            ActorPosition FlightAt(double time) const
            {
                const double speed = ((m_Seed >> 12) % 13) * .012;
                const double direction = (m_Seed & 1) != 0 ? 1 : -1;
                switch (m_Kind)
                {
                case VehicleKind::AirTaxi:
                {
                    const double angle = m_Phase + direction * time * (.39 + speed);
                    // Rounded air lanes run just inside the ground-road grid.
                    return {5.55 * std::tanh(2 * std::cos(angle)) / std::tanh(2.),
                            5.55 * std::tanh(2 * std::sin(angle)) / std::tanh(2.),
                            215 + 7 * std::sin(2 * angle + m_Phase)};
                }
                case VehicleKind::DeliveryDrone:
                {
                    const double angle = m_Phase + direction * time * (.28 + speed);
                    return {4.6 * std::cos(angle) + 1.7 * std::sin(2 * angle + m_Phase),
                            4.2 * std::sin(angle) + 1.5 * std::cos(2 * angle),
                            266 + 13 * std::sin(angle + .6)};
                }
                default:
                {
                    const double angle = m_Phase + direction * time * (.58 + speed);
                    // Low aircraft stay near road crossings and clear of building lots.
                    return {2.0 * std::cos(angle),
                            1.55 * std::sin(angle) + .20 * std::sin(2 * angle),
                            86 + 7 * std::sin(2 * angle + .5)};
                }
                }
            }

            void DrawTrail(Renderer& renderer,
                           const VehiclePose& pose,
                           ActorPosition position) const
            {
                const auto district = Parent()->WorldPosition();
                auto head = pose.Point(-.72, 0, -4);
                for (int step = 1; step <= 4; ++step)
                {
                    const auto p = FlightAt(m_Time - step * .11);
                    const auto end = pose.drawing.Iso(district.x + p.x - .72 * m_Forward.x,
                                                      district.y + p.y - .72 * m_Forward.y,
                                                      float(p.z - position.z) - 4);
                    renderer.Line(head,
                                  end,
                                  2.6f - step * .4f,
                                  C(0x8AD7EF, .27f - step * .055f).Emissive(.55f));
                    head = end;
                }
            }

            VehicleKind m_Kind;
            uint32_t m_Seed;
            double m_Phase;
            double m_Time = 0;
            ActorPosition m_Forward{1, 0, 0};
        };
    } // namespace

    CityTraffic::CityTraffic()
        : Actor("traffic")
    {
    }

    void CityTraffic::Update(double, const SceneContext& context)
    {
        const int centerX = int(std::floor(context.view.cameraX / DistrictSize + .5));
        const int centerY = int(std::floor(context.view.cameraY / DistrictSize + .5));
        if (m_Ready && m_DistrictX == centerX && m_DistrictY == centerY)
        {
            return;
        }
        m_Ready = true;
        m_DistrictX = centerX;
        m_DistrictY = centerY;

        ActorCollection traffic(*this);
        for (int y = centerY - DistrictRadius; y <= centerY + DistrictRadius; ++y)
        {
            for (int x = centerX - DistrictRadius; x <= centerX + DistrictRadius; ++x)
            {
                const auto name = "district-" + std::to_string(x) + "_" + std::to_string(y);
                auto& district = traffic.Touch<Actor>(name, name);
                if (district.Children().empty())
                {
                    district.SetPosition(x * DistrictSize, y * DistrictSize);
                    const bool central = x == 0 && y == 0;
                    district.Spawn<AirVehicle>("air-taxi",
                                               VehicleKind::AirTaxi,
                                               Hash(x, y, 53),
                                               central);
                    district.Spawn<AirVehicle>("delivery-drone",
                                               VehicleKind::DeliveryDrone,
                                               Hash(x, y, 71),
                                               central);
                    district.Spawn<AirVehicle>("air-cleaner",
                                               VehicleKind::AirCleaner,
                                               Hash(x, y, 67),
                                               central);
                }
            }
        }
    }
} // namespace prototype
