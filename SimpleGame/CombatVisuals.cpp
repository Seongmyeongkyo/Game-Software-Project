#include "stdafx.h"
#include "CombatVisuals.h"
#include "InterfaceStyle.h"
#include "NpcWorld.h"
#include "WorldLayout.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

namespace combat_visuals
{
    namespace
    {
        constexpr double Pi = 3.141592653589793;
        void DrawBossSignal(Renderer& renderer, const echo::Monster& monster, Vec2 foot, double time);

        float BossChargeProgress(const echo::Monster& monster)
        {
            const auto& attack = echo::CombatWorld::BossAttack(monster.kind);
            return std::clamp(1.0f - monster.telegraph / attack.windup, 0.0f, 1.0f);
        }

        Color C(unsigned rgb, float alpha = 1.0f)
        {
            return Color(((rgb >> 16) & 255) / 255.0f,
                         ((rgb >> 8) & 255) / 255.0f,
                         (rgb & 255) / 255.0f,
                         alpha);
        }

        void Poly(Renderer& renderer, std::initializer_list<Vec2> points, Color color)
        {
            renderer.Polygon(points, color);
        }

        void Ellipse(Renderer& renderer, Vec2 center, float rx, float ry, Color color)
        {
            renderer.Ellipse(center.x, center.y, rx, ry, 40, color);
        }

        void Ring(Renderer& renderer,
                  Vec2 center,
                  float rx,
                  float ry,
                  Color color,
                  float thickness = 1.5f)
        {
            renderer.Ring(center, rx, ry, thickness, color);
        }

        void Text(Renderer& renderer,
                  float x,
                  float y,
                  const std::wstring& text,
                  float size = 13.0f,
                  Color color = C(0xDDE8EE),
                  int weight = 400)
        {
            renderer.Text(x, y, text, size, color, weight);
        }

        std::wstring Fixed(float value, int precision = 1)
        {
            std::wostringstream text;
            text << std::fixed << std::setprecision(precision) << value;
            return text.str();
        }

        void NoiseFragment(Renderer& renderer, Vec2 foot, float bob)
        {
            const float x = foot.x;
            const float y = foot.y - 31.0f + bob;

            Poly(renderer,
                 {Vec2(x - 20.0f, y - 9.0f),
                  Vec2(x - 3.0f, y - 25.0f),
                  Vec2(x - 6.0f, y + 6.0f),
                  Vec2(x - 23.0f, y + 1.0f)},
                 C(0x426878));
            Poly(renderer,
                 {Vec2(x + 1.0f, y - 23.0f),
                  Vec2(x + 20.0f, y - 10.0f),
                  Vec2(x + 23.0f, y + 3.0f),
                  Vec2(x + 5.0f, y + 9.0f)},
                 C(0x708896));
            Poly(renderer,
                 {Vec2(x - 5.0f, y + 11.0f),
                  Vec2(x + 7.0f, y + 12.0f),
                  Vec2(x + 1.0f, y + 23.0f),
                  Vec2(x - 11.0f, y + 20.0f)},
                 C(0x305764));
            renderer.Line(Vec2(x - 15.0f, y - 1.0f),
                          Vec2(x + 14.0f, y - 1.0f),
                          4.0f,
                          C(0x91FADE).Emissive(1.8f));
            renderer.Rect(x - 3.0f, y - 4.0f, 6.0f, 8.0f, C(0xE6FFF6).Emissive(2.0f));
            renderer.Rect(x - 29.0f, y - 15.0f, 5.0f, 2.0f, C(0x91FADE, .65f));
            renderer.Rect(x + 25.0f, y + 8.0f, 7.0f, 2.0f, C(0xA7B5DC, .65f));
        }

        void Sentinel(Renderer& renderer, Vec2 foot, float bob)
        {
            const float x = foot.x;
            const float y = foot.y + bob;
            renderer.Line(Vec2(x - 7.0f, y - 18.0f), Vec2(x - 10.0f, y - 1.0f), 7.0f, C(0x394E69));
            renderer.Line(Vec2(x + 7.0f, y - 18.0f), Vec2(x + 10.0f, y - 1.0f), 7.0f, C(0x394E69));
            Poly(renderer,
                 {Vec2(x - 15.0f, y - 47.0f),
                  Vec2(x + 15.0f, y - 47.0f),
                  Vec2(x + 21.0f, y - 22.0f),
                  Vec2(x, y - 12.0f),
                  Vec2(x - 21.0f, y - 22.0f)},
                 C(0x526A7C));
            Poly(renderer,
                 {Vec2(x, y - 46.0f),
                  Vec2(x + 15.0f, y - 47.0f),
                  Vec2(x + 21.0f, y - 22.0f),
                  Vec2(x, y - 12.0f)},
                 C(0x708897));
            renderer.RoundedRect(x - 13.0f, y - 64.0f, 26.0f, 20.0f, 4.0f, C(0x314B61));
            renderer.Line(Vec2(x - 8.0f, y - 54.0f),
                          Vec2(x + 8.0f, y - 54.0f),
                          3.0f,
                          C(0xE7BF8A).Emissive(1.6f));
            Poly(renderer,
                 {Vec2(x - 28.0f, y - 44.0f),
                  Vec2(x - 17.0f, y - 40.0f),
                  Vec2(x - 19.0f, y - 16.0f),
                  Vec2(x - 32.0f, y - 24.0f)},
                 C(0x9D879D));
            renderer.Line(Vec2(x + 25.0f, y - 43.0f),
                          Vec2(x + 27.0f, y - 13.0f),
                          3.0f,
                          C(0x9DE6D3).Emissive(.8f));
            renderer.Line(Vec2(x - 18.0f, y - 71.0f),
                          Vec2(x - 2.0f, y - 78.0f),
                          2.0f,
                          C(0xD8BF8A, .7f));
            renderer.Line(Vec2(x + 4.0f, y - 78.0f),
                          Vec2(x + 17.0f, y - 72.0f),
                          2.0f,
                          C(0xD8BF8A, .7f));
        }

        void BrokenMask(Renderer& renderer, Vec2 foot, float bob)
        {
            const float x = foot.x;
            const float y = foot.y - 36.0f + bob;

            Poly(renderer,
                 {Vec2(x - 20.0f, y - 17.0f),
                  Vec2(x - 2.0f, y - 23.0f),
                  Vec2(x - 5.0f, y + 12.0f),
                  Vec2(x - 15.0f, y + 5.0f)},
                 C(0xC3AEC9));
            Poly(renderer,
                 {Vec2(x + 3.0f, y - 22.0f),
                  Vec2(x + 21.0f, y - 14.0f),
                  Vec2(x + 16.0f, y + 11.0f),
                  Vec2(x + 4.0f, y + 18.0f)},
                 C(0x847BA4));
            renderer.Line(Vec2(x - 15.0f, y - 6.0f), Vec2(x - 6.0f, y - 4.0f), 3.0f, C(0x71506F));
            renderer.Line(Vec2(x + 6.0f, y - 5.0f),
                          Vec2(x + 15.0f, y - 7.0f),
                          3.0f,
                          C(0xE9A5C9).Emissive(1.7f));
            Poly(renderer,
                 {Vec2(x + 11.0f, y + 2.0f), Vec2(x + 15.0f, y + 14.0f), Vec2(x + 8.0f, y + 14.0f)},
                 C(0xE0A3D8).Emissive(1.0f));
            Poly(renderer,
                 {Vec2(x - 8.0f, y + 21.0f), Vec2(x + 2.0f, y + 23.0f), Vec2(x - 3.0f, y + 32.0f)},
                 C(0x756987));
        }

        void Broadcaster(Renderer& renderer, Vec2 foot, float bob, double time)
        {
            const float x = foot.x;
            const float y = foot.y - 52.0f + bob;

            Ellipse(renderer, Vec2(x, y - 3.0f), 72.0f, 70.0f, C(0xC58DAE, .035f).Emissive(.5f));
            renderer.Line(Vec2(x - 19.0f, y - 32.0f),
                          Vec2(x - 32.0f, y - 68.0f),
                          4.0f,
                          C(0x7C819B));
            renderer.Line(Vec2(x + 20.0f, y - 32.0f),
                          Vec2(x + 31.0f, y - 61.0f),
                          4.0f,
                          C(0x7C819B));
            renderer.Circle(x - 32.0f, y - 68.0f, 4.0f, C(0xF0B1CE).Emissive(2.0f));
            Poly(renderer,
                 {Vec2(x - 46.0f, y - 36.0f),
                  Vec2(x + 34.0f, y - 39.0f),
                  Vec2(x + 48.0f, y - 21.0f),
                  Vec2(x + 43.0f, y + 21.0f),
                  Vec2(x - 35.0f, y + 27.0f),
                  Vec2(x - 47.0f, y + 11.0f)},
                 C(0x626780));
            renderer.RoundedRect(x - 34.0f, y - 27.0f, 68.0f, 41.0f, 6.0f, C(0x172B42));
            renderer.Line(Vec2(x - 28.0f, y - 15.0f),
                          Vec2(x + 28.0f, y - 15.0f),
                          1.0f,
                          C(0xA7C6D3, .35f));
            renderer.Line(Vec2(x - 28.0f, y - 2.0f),
                          Vec2(x + 28.0f, y - 2.0f),
                          1.0f,
                          C(0xA7C6D3, .25f));
            renderer.Circle(x, y - 6.0f, 13.0f, C(0xDB91BC).Emissive(1.6f));
            renderer.Circle(x, y - 6.0f, 6.0f, C(0xFCE4E6).Emissive(2.2f));
            renderer.Line(Vec2(x - 5.0f, y + 24.0f), Vec2(x + 2.0f, y + 42.0f), 6.0f, C(0x65657C));
            Poly(renderer,
                 {Vec2(x - 20.0f, y + 45.0f),
                  Vec2(x + 24.0f, y + 41.0f),
                  Vec2(x + 14.0f, y + 52.0f),
                  Vec2(x - 13.0f, y + 55.0f)},
                 C(0x3C465E));

            for (int index = 0; index < 5; ++index)
            {
                const float angle = static_cast<float>(time * .65 + index * 2.0 * Pi / 5.0);
                const float sx = x + std::cos(angle) * 63.0f;
                const float sy = y + std::sin(angle) * 27.0f;
                Poly(renderer,
                     {Vec2(sx, sy - 9.0f), Vec2(sx + 8.0f, sy + 2.0f), Vec2(sx - 4.0f, sy + 7.0f)},
                     C(0xA895B5).Emissive(.6f));
            }
        }

        void UpgradeRow(Renderer& renderer,
                        float y,
                        const std::wstring& title,
                        const std::wstring& cost,
                        bool affordable)
        {
            const auto& theme = ui::ForRealm(true);
            ui::Field(renderer, theme, 47.0f, y, 220.0f, 47.0f, affordable);
            Text(renderer,
                 58.0f,
                 y + 6.0f,
                 title,
                 13.0f,
                 C(affordable ? theme.accent : theme.text),
                 600);
            Text(renderer, 58.0f, y + 27.0f, cost, 11.0f, C(theme.muted));
        }
    } // namespace

    void DrawMonster(Renderer& renderer,
                     const echo::Monster& monster,
                     Vec2 foot,
                     double time,
                     bool targeted,
                     double yaw,
                     std::string_view clip,
                     double animationTime)
    {
        if (monster.health <= 0.0f)
        {
            return;
        }

        const float bob =
            static_cast<float>(std::sin(time * 2.2 + static_cast<double>(monster.id % 97)) * 3.0);
        Ellipse(renderer,
                Vec2(foot.x, foot.y + 3.0f),
                monster.boss ? 43.0f : 22.0f,
                monster.boss ? 17.0f : 9.0f,
                C(0x020A14, .45f));

        if (targeted)
        {
            Ring(renderer,
                 Vec2(foot.x, foot.y + 2.0f),
                 monster.boss ? 52.0f : 30.0f,
                 monster.boss ? 21.0f : 12.0f,
                 C(0xEAC38E).Emissive(.7f),
                 2.0f);
        }

        const auto* model = renderer.Models().Find("monster-kind:" + std::to_string(monster.kind));
        const int fallbackKind = echo::CombatWorld::MonsterModelKind(monster.kind);
        const bool dedicatedBoss = monster.boss && model && fallbackKind != monster.kind;
        float scale = .9f;
        if (!model && fallbackKind != monster.kind)
        {
            model = renderer.Models().Find("monster-kind:" + std::to_string(fallbackKind));
            scale = 1.19f;
        }
        const auto& attack = echo::CombatWorld::BossAttack(monster.kind);
        if (monster.boss && model)
        {
            if (const auto* windup = model->FindClip("Attack_Windup"); windup && monster.telegraph > 0)
            {
                clip = "Attack_Windup";
                animationTime = BossChargeProgress(monster) * (windup->sampleCount - 1)
                                / windup->framesPerSecond;
            }
            else if (const auto* release = model->FindClip("Attack_Release"); release)
            {
                const float elapsed = attack.cooldown - monster.attackTimer;
                if (elapsed >= 0 && elapsed < (release->sampleCount - 1) / release->framesPerSecond)
                {
                    clip = "Attack_Release";
                    animationTime = elapsed;
                }
            }
        }
        if (!renderer.DrawModel(model, foot, {{scale, scale, scale}, yaw, clip, animationTime}))
        {
            switch (fallbackKind)
            {
            case 0:
                NoiseFragment(renderer, foot, bob);
                break;
            case 1:
                Sentinel(renderer, foot, bob);
                break;
            case 2:
                BrokenMask(renderer, foot, bob);
                break;
            case echo::LastTransmitterKind:
                Broadcaster(renderer, foot, bob, time);
                break;
            default:
                NoiseFragment(renderer, foot, bob);
                break;
            }
        }
        if (monster.boss)
        {
            DrawBossSignal(renderer, monster, foot, time);
        }

        const float width = monster.boss ? 118.0f : 76.0f;
        float labelHeight = monster.boss ? 142.0f : 102.0f;
        if (dedicatedBoss)
        {
            // Leave space for projected depth, attack poses and the health bar below the name.
            const float meshHeight = model->maximum.z * scale * prototype::layout::IsoTileX;
            labelHeight = std::max(labelHeight, meshHeight + 60.0f);
        }
        const float top = foot.y - labelHeight + bob;
        const float fraction =
            std::clamp(monster.health / std::max(1.0f, monster.maxHealth), 0.0f, 1.0f);
        Text(renderer,
             foot.x - width * .5f,
             top,
             echo::CombatWorld::MonsterName(monster.kind) + L"  Lv."
                 + std::to_wstring(monster.level),
             monster.boss ? 14.0f : 11.0f,
             monster.boss ? C(attack.highlight) : C(0xB9CED7),
             600);
        renderer.RoundedRect(foot.x - width * .5f, top + 22.0f, width, 4.0f, 2.0f, C(0x17283C));
        renderer.RoundedRect(foot.x - width * .5f,
                             top + 22.0f,
                             width * fraction,
                             4.0f,
                             2.0f,
                             monster.boss ? C(attack.color) : C(0xA2D9CF));
    }

    void DrawProjectile(Renderer& renderer,
                        const echo::Projectile& projectile,
                        const std::vector<Vec2>& projectedTrail,
                        double time)
    {
        if (projectedTrail.empty())
        {
            return;
        }

        // The supplied history is tail-to-head, projected with this frame's camera.
        // Width, opacity and particle density all increase towards the moving head.
        constexpr size_t MaximumTrailPoints = 24;
        const size_t first = projectedTrail.size() > MaximumTrailPoints
                                 ? projectedTrail.size() - MaximumTrailPoints
                                 : 0;
        std::vector<Vec2> points(projectedTrail.begin() + first, projectedTrail.end());
        std::vector<float> distances(points.size(), 0.0f);

        for (size_t index = 0; index < points.size(); ++index)
        {
            points[index].y -= 26.0f;

            if (index > 0)
            {
                distances[index] = distances[index - 1]
                                   + std::hypot(points[index].x - points[index - 1].x,
                                                points[index].y - points[index - 1].y);
            }
        }

        const float length = distances.back();
        const float phase =
            static_cast<float>(projectile.age * 9.0 + double(projectile.targetId % 97) * .071);

        auto normalized = [](Vec2 direction)
        {
            const float magnitude = std::hypot(direction.x, direction.y);

            if (magnitude < .001f)
            {
                return Vec2(1.0f, 0.0f);
            }

            return Vec2(direction.x / magnitude, direction.y / magnitude);
        };

        auto tangentAt = [&](size_t index)
        {
            const size_t before = index == 0 ? 0 : index - 1;
            const size_t after = std::min(index + 1, points.size() - 1);
            return normalized(
                Vec2(points[after].x - points[before].x, points[after].y - points[before].y));
        };

        // A small standing wave gives the hologram a flexible ribbon silhouette;
        // the moving head remains attached to its actual gameplay position.
        std::vector<Vec2> ribbon = points;

        for (size_t index = 0; index < points.size(); ++index)
        {
            const float progress = length > .001f ? distances[index] / length : 1.0f;
            const Vec2 tangent = tangentAt(index);
            const float wave =
                std::sin(progress * float(Pi)) * std::sin(progress * 10.0f - phase) * 2.2f;
            ribbon[index].x -= tangent.y * wave;
            ribbon[index].y += tangent.x * wave;
        }

        auto ribbonWidth = [](float progress)
        {
            return .4f + 6.6f * std::pow(progress, 1.4f);
        };

        // Draw the dark silhouette first so the effect is readable without bloom.
        // Azure carries the body, violet the holographic fringe, and white only its core.
        for (int layer = 0; layer < 4; ++layer)
        {
            for (size_t index = 1; index < ribbon.size(); ++index)
            {
                if (distances[index] - distances[index - 1] < .001f)
                {
                    continue;
                }

                const float start = distances[index - 1] / std::max(.001f, length);
                const float end = distances[index] / std::max(.001f, length);
                const float middle = (start + end) * .5f;
                const Vec2 startTangent = tangentAt(index - 1);
                const Vec2 endTangent = tangentAt(index);
                const Vec2 startNormal(-startTangent.y, startTangent.x);
                const Vec2 endNormal(-endTangent.y, endTangent.x);
                float startWidth = ribbonWidth(start);
                float endWidth = ribbonWidth(end);
                Color color = C(0x07172F, .35f + middle * .25f);

                if (layer == 0)
                {
                    startWidth += 1.5f;
                    endWidth += 1.5f;
                }
                else if (layer == 1)
                {
                    startWidth += 3.2f;
                    endWidth += 3.2f;
                    color = C(0x697AFF, .035f + middle * .07f).Emissive(.7f);
                }
                else if (layer == 2)
                {
                    color = C(0x39A9FF, .18f + middle * .58f).Emissive(1.05f);
                }
                else
                {
                    startWidth *= .22f;
                    endWidth *= .22f;
                    color = C(0xD4EEFF, .15f + middle * .65f).Emissive(1.25f);
                }

                const Vec2& a = ribbon[index - 1];
                const Vec2& b = ribbon[index];
                Poly(renderer,
                     {Vec2(a.x + startNormal.x * startWidth, a.y + startNormal.y * startWidth),
                      Vec2(b.x + endNormal.x * endWidth, b.y + endNormal.y * endWidth),
                      Vec2(b.x - endNormal.x * endWidth, b.y - endNormal.y * endWidth),
                      Vec2(a.x - startNormal.x * startWidth, a.y - startNormal.y * startWidth)},
                     color);

                if (layer == 2)
                {
                    renderer.Line(Vec2(a.x + startNormal.x * startWidth * .73f,
                                       a.y + startNormal.y * startWidth * .73f),
                                  Vec2(b.x + endNormal.x * endWidth * .73f,
                                       b.y + endNormal.y * endWidth * .73f),
                                  .7f + middle * .8f,
                                  C(0xDB91FF, .15f + middle * .6f).Emissive(.8f));
                }
            }
        }

        auto spark = [&](Vec2 position, float radius, float opacity, bool violet)
        {
            renderer.Circle(position.x, position.y, radius + .85f, C(0x0A1A3D, opacity * .7f));
            renderer.Circle(position.x,
                            position.y,
                            radius,
                            C(violet ? 0xE4A7FF : 0x83D8FF, opacity).Emissive(1.15f));
        };

        if (length > .001f)
        {
            constexpr int TrailParticles = 36;

            for (int index = 0; index < TrailParticles; ++index)
            {
                // A fixed nonuniform distribution avoids per-frame randomness:
                // the last quarter of the trail has about five times the particles
                // of its first quarter, independent of frame rate and trail samples.
                const float progress = std::pow((index + .5f) / TrailParticles, .55f);
                const float desired = progress * length;
                auto found = std::upper_bound(distances.begin(), distances.end(), desired);
                const size_t after =
                    std::clamp(size_t(found - distances.begin()), size_t(1), ribbon.size() - 1);
                const size_t before = after - 1;
                const float span = distances[after] - distances[before];
                const float mix = span > .001f ? (desired - distances[before]) / span : 0.0f;
                const Vec2 tangent = normalized(
                    Vec2(ribbon[after].x - ribbon[before].x, ribbon[after].y - ribbon[before].y));
                const float side = std::sin(index * 2.399963f + phase * .46f);
                const float spread = 1.5f + progress * 12.0f;
                Vec2 position(ribbon[before].x + (ribbon[after].x - ribbon[before].x) * mix,
                              ribbon[before].y + (ribbon[after].y - ribbon[before].y) * mix);
                position.x -= tangent.y * side * spread;
                position.y += tangent.x * side * spread;
                spark(position,
                      .45f + progress * 1.15f,
                      .2f + progress * progress * .66f,
                      index % 3 == 0);
            }
        }

        const Vec2 head = ribbon.back();
        const Vec2 heading = tangentAt(points.size() - 1);
        const Vec2 normal(-heading.y, heading.x);
        renderer.Circle(head.x, head.y, 12.0f, C(0x678EFF, .09f).Emissive(.7f));
        Poly(renderer,
             {Vec2(head.x + heading.x * 8.0f, head.y + heading.y * 8.0f),
              Vec2(head.x + normal.x * 6.5f, head.y + normal.y * 6.5f),
              Vec2(head.x - heading.x * 6.0f, head.y - heading.y * 6.0f),
              Vec2(head.x - normal.x * 6.5f, head.y - normal.y * 6.5f)},
             C(0x55BFFF, .92f).Emissive(1.3f));
        renderer.Circle(head.x, head.y, 2.6f, C(0xF0FAFF).Emissive(1.5f));

        constexpr int HeadParticles = 12;
        const float twinkle = static_cast<float>(std::sin(time * 4.0 + projectile.age));

        for (int index = 0; index < HeadParticles; ++index)
        {
            const float angle = index * 2.399963f + phase * .32f;
            const float radius = 4.0f + (index % 5) * 2.1f;
            const float along = std::cos(angle) * radius * .75f;
            const float across = std::sin(angle) * radius;
            spark(Vec2(head.x + heading.x * along + normal.x * across,
                       head.y + heading.y * along + normal.y * across),
                  1.0f + (index % 3) * .38f,
                  .64f + twinkle * .13f,
                  index % 2 == 0);
        }
    }

    void DrawDrop(Renderer& renderer, const echo::LootDrop& drop, Vec2 foot, double time)
    {
        const float bob =
            static_cast<float>(std::sin(time * 2.8 + static_cast<double>(drop.id % 71)) * 2.5);
        const float radius = drop.kind == 1 ? 8.0f : 5.0f;
        const Color color =
            drop.kind == 0 ? C(0xF0CE8A) : (drop.kind == 1 ? C(0xE5A8CF) : C(0xA0E0B3));
        Ellipse(renderer, Vec2(foot.x, foot.y + 2.0f), radius + 4.0f, 4.0f, C(0x000A13, .3f));
        Ring(renderer, foot, radius + 7.0f, 5.0f, Color(color.r, color.g, color.b, .4f));
        const float y = foot.y - 13.0f + bob;
        constexpr const char* models[] = {"world:LUMIA_memory_fragment",
                                          "world:LUMIA_resonance_core",
                                          "world:LUMIA_restorative_afterglow"};
        const float size = drop.kind == 1 ? .38f : .25f;
        if (drop.kind >= 0 && drop.kind < 3
            && renderer.DrawFittedModel(models[drop.kind],
                                        {foot.x, y + radius},
                                        {size, size, size}))
        {
            if (drop.kind == 1)
            {
                Text(renderer, foot.x - 21.0f, y - 30.0f, L"공명핵", 11.0f, C(0xE8C2DB), 600);
            }
            return;
        }
        Poly(renderer,
             {Vec2(foot.x, y - radius),
              Vec2(foot.x + radius, y),
              Vec2(foot.x, y + radius),
              Vec2(foot.x - radius, y)},
             color.Emissive(1.1f));

        if (drop.kind == 1)
        {
            Text(renderer, foot.x - 21.0f, y - 30.0f, L"공명핵", 11.0f, C(0xE8C2DB), 600);
        }
        else if (drop.kind == 2)
        {
            renderer.Line(Vec2(foot.x - 3.0f, y), Vec2(foot.x + 3.0f, y), 2.0f, C(0xF0FFF1));
            renderer.Line(Vec2(foot.x, y - 3.0f), Vec2(foot.x, y + 3.0f), 2.0f, C(0xF0FFF1));
        }
    }

    void DrawTelegraph(Renderer& renderer, const echo::Monster& monster, Vec2 foot)
    {
        if (!monster.boss || monster.health <= 0.0f || monster.telegraph <= 0.0f)
        {
            return;
        }

        const auto& attack = echo::CombatWorld::BossAttack(monster.kind);
        const Vec2 radius = prototype::layout::ProjectGroundRadius(attack.radius);
        const float safe = float(attack.safeRadius / attack.radius);
        const float progress = BossChargeProgress(monster);
        const Color fill = C(attack.color, .17f + progress * .12f);
        if (safe > 0)
        {
            constexpr int segments = 48;
            const auto point = [&](int index, float fraction)
            {
                const double angle = index * 2 * Pi / segments;
                return Vec2(foot.x + float(std::cos(angle)) * radius.x * fraction,
                            foot.y + float(std::sin(angle)) * radius.y * fraction);
            };
            for (int index = 0; index < segments; ++index)
            {
                Poly(renderer, {point(index, safe), point(index, 1),
                                point(index + 1, 1), point(index + 1, safe)}, fill);
            }
            Ring(renderer, foot, radius.x * safe, radius.y * safe,
                 C(attack.highlight, .95f).Emissive(.68f), 3);
        }
        else
        {
            Ellipse(renderer, foot, radius.x, radius.y, C(0x240C24, .32f));
            Ellipse(renderer, foot, radius.x, radius.y, fill);
        }
        Ring(renderer, foot, radius.x, radius.y, C(0x2C0B24, .94f), 10);
        Ring(renderer, foot, radius.x, radius.y, C(attack.color).Emissive(.78f), 5);
        Ring(renderer, foot, radius.x, radius.y, C(attack.highlight, .95f).Emissive(.82f), 1.5f);

        for (int mark = 0; mark < 12; ++mark)
        {
            const double angle = mark * Pi / 6;
            const float x = radius.x * static_cast<float>(std::cos(angle));
            const float y = radius.y * static_cast<float>(std::sin(angle));
            renderer.Line({foot.x + x * .91f, foot.y + y * .91f},
                          {foot.x + x * .97f, foot.y + y * .97f},
                          2.4f, C(attack.highlight, .88f).Emissive(.50f));
        }

        // Only the inner timing line grows. The outside edge always marks the hit radius.
        const float timing = safe + (1 - safe) * (.12f + .75f * progress);
        Ring(renderer, foot, radius.x * timing, radius.y * timing,
             C(attack.highlight, .39f + progress * .43f).Emissive(.75f), 2.2f);
    }

    namespace
    {
        constexpr unsigned ResidentSkillColors[] = {0xEED29E, 0x70F0B7, 0x73CCFF, 0xBB91FF, 0xF79DDA};
        constexpr float PixelsPerGroundUnit = 67.88f;
        constexpr float GoldenAngle = 2.399963f;

        Vec2 Along(Vec2 a, Vec2 b, float fraction)
        {
            return {a.x + (b.x - a.x) * fraction, a.y + (b.y - a.y) * fraction};
        }

        void Glint(Renderer& renderer, Vec2 p, float size, Color color)
        {
            Poly(renderer,
                 {{p.x, p.y - size * 1.55f}, {p.x + size, p.y}, {p.x, p.y + size * 1.55f},
                  {p.x - size, p.y}},
                 color);
        }

        void Fragments(Renderer& renderer, Vec2 center, float progress, float radius,
                       float rise, unsigned color, int count)
        {
            const float fade = 1.0f - progress;
            const float spread = .12f + .88f * std::sqrt(progress);
            for (int i = 0; i < count; ++i)
            {
                const float angle = i * GoldenAngle + progress * .9f;
                const float reach = radius * spread * (.45f + .55f * (i % 7) / 6.0f);
                const Vec2 p(center.x + std::cos(angle) * reach,
                             center.y + std::sin(angle) * reach * .48f
                                 - rise * progress * (.55f + .15f * (i % 4)));
                const float size = (.9f + .57f * (i % 5)) * (.45f + .55f * fade);
                Glint(renderer, p, size, C(i % 4 == 0 ? 0xF5FBFF : color, fade * .94f).Emissive(.98f));
            }
        }

        void DrawBossSignal(Renderer& renderer, const echo::Monster& monster, Vec2 foot, double time)
        {
            const auto& attack = echo::CombatWorld::BossAttack(monster.kind);
            const bool charging = monster.telegraph > 0;
            const float progress = charging ? BossChargeProgress(monster) : 0;
            const float beat = static_cast<float>(.5 + .5 * std::sin(time * 4));
            const float power = charging ? .54f + progress * .42f : .24f + beat * .10f;
            const Vec2 source(foot.x, foot.y - 76);
            const float width = charging ? 23 + 16 * progress : 20;
            Ring(renderer, source, width, width * .28f, C(attack.color, power).Emissive(.82f), 2);
            Glint(renderer, source, charging ? 4 + 7 * progress : 3 + beat,
                  C(attack.highlight, power).Emissive(1.1f));

            for (int i = 0; i < (charging ? 14 : 5); ++i)
            {
                const float angle = static_cast<float>(time * (charging ? 4.7 : 2.1))
                                    + i * GoldenAngle;
                const float orbit = (35 + 8.0f * (i % 3)) * (1.0f - progress * .56f);
                const Vec2 p(source.x + std::cos(angle) * orbit,
                             source.y + std::sin(angle) * orbit * .44f - 4 * (i % 3));
                Glint(renderer, p, charging ? 2.1f + (i % 3) * .8f : 1.4f,
                      C(i % 3 == 0 ? attack.highlight : attack.color, power).Emissive(.92f));
                if (charging && i % 3 == 0)
                {
                    const Vec2 trail = Along(p, source, .29f);
                    renderer.Line(p, trail, 1.5f, C(attack.color, power * .61f).Emissive(.78f));
                }
            }
            if (charging)
            {
                const float rise = std::fmod(progress * 2.0f, 1.0f);
                Ring(renderer, {source.x, source.y - rise * 28}, width * (1.05f + rise * .45f),
                     width * .26f, C(attack.highlight, (1 - rise) * power * .76f).Emissive(.91f), 2);
            }
        }

        void Wave(Renderer& renderer, Vec2 center, float radius, float progress, unsigned color)
        {
            if (progress >= 1)
            {
                return;
            }
            const float front = radius * (.13f + progress * .87f);
            const float opacity = 1.0f - progress;
            Ring(renderer, center, front, front * .5f, C(color, opacity * .36f).Emissive(.8f), 8);
            Ring(renderer, center, front, front * .5f, C(color, opacity * .92f).Emissive(1.16f), 2);
        }

        void DrawSalvagePulse(Renderer& renderer, Vec2 origin, float t, unsigned color)
        {
            const float radius = static_cast<float>(echo::NpcWorld::SkillRadius(echo::NpcJob::Salvager))
                                 * PixelsPerGroundUnit;
            const float burst = std::max(0.f, 1.0f - t * 3.0f);
            Wave(renderer, origin, radius, t * 1.55f, color);
            if (t >= .15f)
            {
                Wave(renderer, origin, radius * .84f, (t - .15f) * 1.55f, 0xC0FFE2);
            }
            Fragments(renderer, {origin.x, origin.y - 11}, t, radius * .93f, 54, color, 30);
            renderer.Line({origin.x, origin.y - 5}, {origin.x, origin.y - 28 - 7 * burst},
                          3, C(0xCEFFE9, burst * .75f).Emissive(1.15f));
            Glint(renderer, {origin.x, origin.y - 24}, 7 * burst,
                  C(0xD9FFEF, burst).Emissive(1.25f));
        }

        void DrawSurveyShot(Renderer& renderer, Vec2 origin, Vec2 goal, float t, unsigned color)
        {
            origin.y -= 29;
            goal.y -= 24;
            const float dx = goal.x - origin.x;
            const float dy = goal.y - origin.y;
            const float length = std::max(1.0f, std::hypot(dx, dy));
            const Vec2 side(-dy / length, dx / length);
            const float flash = std::max(0.f, 1.0f - t * 2.9f);
            // Damage resolves on release. The tracer travels along the already visible beam.
            renderer.Line(origin, goal, 1.4f, C(color, flash * .82f).Emissive(1.09f));
            const float reach = std::min(1.f, .36f + t * 9.0f);
            const Vec2 tip = Along(origin, goal, reach);
            const float tipWidth = 5 * flash;
            Poly(renderer,
                 {{origin.x + side.x, origin.y + side.y},
                  {tip.x + side.x * tipWidth, tip.y + side.y * tipWidth},
                  {tip.x - side.x * tipWidth, tip.y - side.y * tipWidth},
                  {origin.x - side.x, origin.y - side.y}},
                 C(color, flash * .72f).Emissive(1.16f));
            renderer.Line(origin, tip, 2.1f, C(0xE3F8FF, flash * .92f).Emissive(1.20f));
            Glint(renderer, origin, 8 * flash, C(color, flash).Emissive(1.24f));
            Glint(renderer, tip, 5 * flash, C(0xD4F5FF, flash).Emissive(1.24f));

            for (int i = 0; i < 24; ++i)
            {
                const float fraction = std::pow((i + .5f) / 24, .56f) * reach;
                const float fan = std::sin(GoldenAngle * i) * (4 + t * 31) * fraction;
                const auto point = Along(origin, goal, fraction);
                const Vec2 p(point.x + side.x * fan,
                             point.y + side.y * fan - 16 * t * (i % 3));
                Glint(renderer, p, .85f + fraction * (i % 4),
                      C(i % 3 == 0 ? 0xCDF4FF : color, (1 - t) * (.34f + .62f * fraction))
                          .Emissive(.91f));
            }
        }

        void DrawGuardRush(Renderer& renderer, Vec2 origin, Vec2 landing, float t, unsigned color)
        {
            const Vec2 start(origin.x, origin.y - 13);
            const Vec2 end(landing.x, landing.y - 13);
            const float trail = std::max(0.f, 1.0f - t * 1.9f);
            const float distance = std::hypot(landing.x - origin.x, landing.y - origin.y);
            if (distance > 3)
            {
                const Vec2 normal((origin.y - landing.y) / distance, (landing.x - origin.x) / distance);
                const Vec2 tail = Along(start, end, t * .56f);
                Poly(renderer,
                     {tail, {end.x + normal.x * 18, end.y + normal.y * 18}, end,
                      {end.x - normal.x * 18, end.y - normal.y * 18}},
                     C(color, trail * .5f).Emissive(1.12f));
                renderer.Line(tail, end, 5, C(0xF0D8FF, trail * .87f).Emissive(1.24f));
                for (int i = 1; i <= 6; ++i)
                {
                    auto point = Along(tail, end, i / 7.0f);
                    point.y -= 3 + i * 2;
                    renderer.Line({point.x - 12 - i, point.y + 19},
                                  {point.x + 7, point.y - 14}, 2.2f,
                                  C(color, trail * (.32f + i * .08f)).Emissive(.96f));
                }
            }
            Wave(renderer, landing, 78, t * 1.36f, color);
            Fragments(renderer, landing, t, 83, 58, color, 23);
            const auto crest = Vec2(landing.x, landing.y - 29 - 18 * t);
            Glint(renderer, crest, 11 * trail, C(0xF5E4FF, trail).Emissive(1.15f));
        }

        void DrawRestoration(Renderer& renderer, Vec2 origin, Vec2 goal, float t,
                             unsigned color, bool restored)
        {
            const float fade = 1.0f - t;
            const float radius = static_cast<float>(echo::NpcWorld::SkillRadius(echo::NpcJob::Restorer))
                                 * PixelsPerGroundUnit;
            Wave(renderer, goal, radius, t * 1.35f, color);
            for (int i = 0; i < 22; ++i)
            {
                const float angle = i * GoldenAngle + t * 5.8f;
                const float orbit = radius * (.72f - t * .30f) * (.5f + (i % 6) * .10f);
                const float raise = 6 + t * (43 + i % 6 * 13.0f);
                Glint(renderer, {goal.x + std::cos(angle) * orbit,
                                 goal.y + std::sin(angle) * orbit * .5f - raise},
                      1.3f + (i % 4) * .9f, C(i % 4 == 0 ? 0xFDE4F9 : color, fade).Emissive(1.04f));
            }
            Ring(renderer, {goal.x, goal.y - 25 * t}, radius * .61f, radius * .305f,
                 C(color, fade * .87f).Emissive(1.12f), 2);

            constexpr unsigned HealColor = 0xA3FFE0;
            const Vec2 rise(origin.x, origin.y - 9 - t * 53);
            Ring(renderer, rise, 27, 13, C(HealColor, fade * (restored ? .92f : .4f)).Emissive(1));
            Fragments(renderer, origin, t, 34, 72, HealColor, 14);
            if (restored)
            {
                renderer.Line({rise.x - 9, rise.y}, {rise.x + 9, rise.y}, 2.5f,
                              C(HealColor, fade).Emissive(1.20f));
                renderer.Line({rise.x, rise.y - 9}, {rise.x, rise.y + 9}, 2.5f,
                              C(HealColor, fade).Emissive(1.20f));
            }
        }
    } // namespace

    void DrawBossPulse(Renderer& renderer, const echo::BossPulse& pulse, Vec2 foot)
    {
        const auto& attack = echo::CombatWorld::BossAttack(pulse.kind);
        const float age = std::clamp(1.0f - pulse.remaining / echo::BossPulse::Duration, 0.0f, 1.0f);
        const float fade = 1.0f - age;
        const auto radius = prototype::layout::ProjectGroundRadius(attack.radius);
        const float safe = float(attack.safeRadius / attack.radius);
        const float front = safe + (1 - safe) * (.20f + .80f * (1.0f - fade * fade * fade));
        const Vec2 source(foot.x, foot.y - 76);
        const float flash = std::max(0.f, 1.0f - age * 3.7f);

        Ring(renderer, foot, radius.x * front, radius.y * front,
             C(attack.color, fade * .64f).Emissive(1.05f), 12);
        Ring(renderer, foot, radius.x * front, radius.y * front,
             C(attack.highlight, fade).Emissive(1.20f), 3);
        const float aftershock = std::max(safe, front - .20f);
        Ring(renderer, foot, radius.x * aftershock, radius.y * aftershock,
             C(attack.color, fade * .68f).Emissive(.87f), 3);
        if (safe == 0)
        {
            Fragments(renderer, foot, age, radius.x * .98f, 57, attack.color, 35);
        }

        Ring(renderer, {source.x, source.y - age * 16}, 20 + age * 70, 7 + age * 20,
             C(attack.highlight, fade * .86f).Emissive(1.20f), 3);
        Glint(renderer, source, 16 * flash, C(attack.highlight, flash).Emissive(1.40f));
        Fragments(renderer, source, age, 91, 48, attack.color, 16);
    }

    void DrawResidentTelegraph(Renderer& renderer, const echo::Npc& npc, Vec2 origin, Vec2 aim)
    {
        const unsigned color = ResidentSkillColors[static_cast<unsigned>(npc.job)];
        const float strength = .38f + .47f * npc.castProgress;
        const auto field = [&](Vec2 center, double radius)
        {
            const float width = static_cast<float>(radius) * PixelsPerGroundUnit;
            Ellipse(renderer, center, width, width * .5f, C(color, strength * .13f));
            Ring(renderer, center, width, width * .5f, C(color, strength).Emissive(.38f), 2);
        };
        switch (npc.job)
        {
        case echo::NpcJob::Salvager:
            field(origin, echo::NpcWorld::SkillRadius(npc.job));
            break;
        case echo::NpcJob::Surveyor:
            renderer.Line(origin, aim, 9, C(0x5CB7FF, strength * .28f).Emissive(.38f));
            renderer.Line(origin, aim, 3, C(0xA7E6FF, strength).Emissive(.38f));
            Ring(renderer, aim, 10, 5, C(0xA7E6FF, strength).Emissive(.38f));
            break;
        case echo::NpcJob::Guard:
            renderer.Line(origin, aim, 4, C(color, strength).Emissive(.38f));
            field(aim, .70);
            break;
        case echo::NpcJob::Restorer:
            field(aim, echo::NpcWorld::SkillRadius(npc.job));
            break;
        case echo::NpcJob::Merchant:
            break;
        }
    }

    void DrawResidentEffect(Renderer& renderer, const echo::NpcSkillEffect& effect,
                            Vec2 origin, Vec2 destination, Vec2 impact, float progress)
    {
        const float t = std::clamp(progress, 0.0f, 1.0f);
        const unsigned color = ResidentSkillColors[static_cast<unsigned>(effect.job)];
        switch (effect.job)
        {
        case echo::NpcJob::Salvager:
            DrawSalvagePulse(renderer, origin, t, color);
            break;
        case echo::NpcJob::Surveyor:
            DrawSurveyShot(renderer, origin, destination, t, color);
            break;
        case echo::NpcJob::Guard:
            DrawGuardRush(renderer, origin, destination, t, color);
            break;
        case echo::NpcJob::Restorer:
            DrawRestoration(renderer, origin, destination, t, color, effect.restored);
            break;
        case echo::NpcJob::Merchant:
            return;
        }

        // Contact particles appear only at a confirmed hit, separate from a visible miss.
        if (effect.impact && t < .46f)
        {
            impact.y -= 25;
            Fragments(renderer, impact, t / .46f, 36, 23, color, 11);
            const float fade = 1.0f - t / .46f;
            Glint(renderer, impact, 9 * fade, C(0xFFFAF5, fade).Emissive(1.35f));
        }
    }

    void DrawHud(Renderer& renderer, const echo::CombatWorld& combat)
    {
        const auto& theme = ui::ForRealm(true);
        const echo::CombatStats stats = combat.Stats();
        const echo::Growth& growth = combat.growth;
        const int required = combat.RequiredXP();
        const float healthFraction =
            std::clamp(combat.health / std::max(1.0f, stats.maxHealth), 0.0f, 1.0f);
        const float experienceFraction =
            std::clamp(static_cast<float>(growth.xp) / std::max(1, required), 0.0f, 1.0f);

        ui::Frame(renderer, theme, 372, 102, 696, 91);
        Text(renderer,
             392.0f,
             110.0f,
             L"공명 Lv." + std::to_wstring(growth.level),
             19.0f,
             C(theme.accent),
             600);
        const float ready =
            std::clamp(1.0f - combat.shotCooldown / std::max(.01f, stats.cooldown), 0.0f, 1.0f);
        ui::Meter(renderer, theme, 393, 138, 120, 4, ready, theme.accent);
        Text(renderer,
             549.0f,
             114.0f,
             L"생명  " + Fixed(combat.health, 0) + L" / " + Fixed(stats.maxHealth, 0),
             13.0f, C(theme.text), 600);
        ui::Meter(renderer, theme, 549, 138, 193, 4, healthFraction,
                  healthFraction < .25f ? 0xF896A9 : theme.accent);
        Text(renderer,
             780.0f,
             114.0f,
             L"경험  " + std::to_wstring(growth.xp) + L" / " + std::to_wstring(required),
             13.0f, C(theme.text), 600);
        ui::Meter(renderer, theme, 780, 138, 267, 4, experienceFraction, theme.signal);
        ui::Rule(renderer, theme, 392, 151, 655);
        Text(renderer,
             392.0f,
             163.0f,
             L"잔향탄 " + Fixed(stats.damage, 0) + L"  ·  재사용 " + Fixed(stats.cooldown, 2)
                 + L"초  ·  사거리 " + Fixed(stats.range),
             12.0f,
             C(theme.muted));
        Text(renderer,
             730.0f,
             164.0f,
             L"지면 경계 · 자동 공격 사거리",
             11.0f,
             C(theme.signal));
        Text(renderer,
             932.0f,
             163.0f,
             L"처치 " + std::to_wstring(growth.kills),
             12.0f, C(theme.muted));

        ui::Frame(renderer, theme, 32, 377, 250, 267);
        Text(renderer, 49.0f, 391.0f, L"공명 조율", 16.0f, C(theme.accent), 600);
        ui::Rule(renderer, theme, 49, 416, 216);
        Text(renderer,
             49.0f,
             421.0f,
             L"기억 파편 " + std::to_wstring(growth.fragments) + L"  /  공명핵 "
                 + std::to_wstring(growth.cores),
             12.0f,
             C(theme.signal));

        const int focusCost = combat.UpgradeCost(1);
        const int magnetCost = combat.UpgradeCost(2);
        const int vitalityCost = combat.UpgradeCost(3);
        UpgradeRow(renderer,
                   452.0f,
                   L"[4] 잔향탄 조율  " + std::to_wstring(growth.focusRank),
                   growth.focusRank >= 30
                       ? L"최대 조율 단계"
                       : L"파편 " + std::to_wstring(focusCost) + L"  ·  위력과 발사 속도",
                   growth.focusRank < 30 && growth.fragments >= focusCost);
        UpgradeRow(renderer,
                   506.0f,
                   L"[5] 공명 인력  " + std::to_wstring(growth.magnetRank),
                   growth.magnetRank >= 12
                       ? L"최대 인력 단계"
                       : L"파편 " + std::to_wstring(magnetCost) + L"  ·  자동 줍기 거리",
                   growth.magnetRank < 12 && growth.fragments >= magnetCost);
        UpgradeRow(renderer,
                   560.0f,
                   L"[6] 기억 그릇  " + std::to_wstring(growth.vitalityRank),
                   growth.vitalityRank >= 20
                       ? L"최대 그릇 단계"
                       : L"공명핵 " + std::to_wstring(vitalityCost) + L"  ·  최대 생명",
                   growth.vitalityRank < 20 && growth.cores >= vitalityCost);
        Text(renderer,
             49.0f,
             619.0f,
             L"자동 줍기 반경  " + Fixed(stats.pickupRadius),
             11.0f,
             C(theme.muted));
    }
} // namespace combat_visuals
