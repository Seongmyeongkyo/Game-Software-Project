#include "stdafx.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace prototype
{
    using namespace layout;

    Vec2 SceneDrawing::Iso(double x, double y, float z)
    {
        return Vec2(float(710 + (x - view->cameraX - y + view->cameraY) * 48),
                    float(485 + (x - view->cameraX + y - view->cameraY) * 24 - z));
    }

    void SceneDrawing::Poly(std::initializer_list<Vec2> points, Color color)
    {
        draw->Polygon(std::vector<Vec2>(points), color);
    }

    void SceneDrawing::Label(float x,
                             float y,
                             const std::wstring& text,
                             float size,
                             Color color,
                             int weight)
    {
        draw->Text(x, y, text, size, color, weight);
    }

    void SceneDrawing::Diamond(double x, double y, float rx, float ry, Color color, float z)
    {
        Vec2 p = Iso(x, y, z);
        Poly({Vec2(p.x, p.y - ry), Vec2(p.x + rx, p.y), Vec2(p.x, p.y + ry), Vec2(p.x - rx, p.y)},
             color);
    }

    void SceneDrawing::Ellipse(float x, float y, float rx, float ry, Color color)
    {
        std::vector<Vec2> vertices;
        for (int i = 0; i < 40; ++i)
        {
            float a = float(i * 2 * Pi / 40);
            vertices.emplace_back(x + std::cos(a) * rx, y + std::sin(a) * ry);
        }
        draw->Polygon(vertices, color);
    }

    void SceneDrawing::Ring(float x, float y, float rx, float ry, float thickness, Color color)
    {
        Vec2 previous(x + rx, y);
        for (int i = 1; i <= 64; ++i)
        {
            float a = float(i * 2 * Pi / 64);
            Vec2 p(x + std::cos(a) * rx, y + std::sin(a) * ry);
            draw->Line(previous, p, thickness, color);
            previous = p;
        }
    }

    void SceneDrawing::AttackRange(double x, double y)
    {
        // Combat selects enemies by Euclidean distance between world-space feet.
        // Project that same circle instead of guessing a screen-space radius.
        constexpr int segments = 128;
        const double range = game->combat.Stats().range;
        std::vector<Vec2> boundary;
        boundary.reserve(segments);

        for (int index = 0; index < segments; ++index)
        {
            const double angle = index * 2.0 * Pi / segments;
            boundary.push_back(Iso(x + std::cos(angle) * range, y + std::sin(angle) * range));
        }

        draw->Polygon(boundary, C(0x51A9F5, .018f));

        const Color edge = game->combat.targetId != 0 ? C(0x8CCBFF, .98f).Emissive(.25f)
                                                      : C(0x6FB5EE, .9f).Emissive(.15f);

        for (size_t index = 0; index < boundary.size(); ++index)
        {
            const Vec2 start = boundary[index];
            const Vec2 end = boundary[(index + 1) % boundary.size()];
            draw->Line(start, end, 5.0f, C(0x6CB6FF, .06f).Emissive(.3f));
            draw->Line(start, end, 3.5f, C(0x081C33, .65f));
            draw->Line(start, end, 1.5f, edge);
        }
    }

    void SceneDrawing::Box(double x,
                           double y,
                           double width,
                           double depth,
                           float height,
                           Color color,
                           float base)
    {
        Vec2 a = Iso(x - width / 2, y - depth / 2, base);
        Vec2 b = Iso(x + width / 2, y - depth / 2, base);
        Vec2 c = Iso(x + width / 2, y + depth / 2, base);
        Vec2 d = Iso(x - width / 2, y + depth / 2, base);
        Vec2 at(a.x, a.y - height);
        Vec2 bt(b.x, b.y - height);
        Vec2 ct(c.x, c.y - height);
        Vec2 dt(d.x, d.y - height);
        Poly({d, c, ct, dt}, Tint(color, .62f));
        Poly({c, b, bt, ct}, Tint(color, .84f));
        Poly({at, bt, ct, dt}, color);
        draw->Line(dt, ct, 1, Tint(color, 1.3f));
        draw->Line(ct, bt, 1, Tint(color, 1.3f));
    }

    void SceneDrawing::Panel(float x, float y, float w, float h, float opacity)
    {
        draw->RoundedRect(x, y + 4, w, h, 12, C(0x000710, .22f));
        draw->RoundedRect(x, y, w, h, 12, C(0x101D2D, opacity));
        draw->Rect(x + 14, y, w - 28, 1, C(0x7699AF, .22f));
    }

    void SceneDrawing::KeyCap(float x, float y, const std::wstring& key, const std::wstring& name)
    {
        draw->RoundedRect(x, y, 30, 27, 5, C(0x23374A));
        Label(x + 8, y + 3, key, 13, C(0xD3E2E9), 600);
        Label(x + 39, y + 3, name, 13, C(0x9FB3C0));
    }

    void SceneDrawing::PlayerAvatar(Vec2 p, Color coat)
    {
        const Color skin = C(0xF0C4AA);
        const Color hair = C(0x8A4B3E);
        const float bottom = p.y;

        draw->Line(Vec2(p.x - 4, bottom - 17), Vec2(p.x - 6, bottom - 2), 5, C(0x39434B));
        draw->Line(Vec2(p.x + 4, bottom - 17), Vec2(p.x + 6, bottom - 2), 5, C(0x303A43));
        draw->RoundedRect(p.x - 10, bottom - 4, 9, 5, 2, C(0xE1D7C6));
        draw->RoundedRect(p.x + 3, bottom - 4, 9, 5, 2, C(0xD4CBBE));
        Poly({Vec2(p.x - 10, bottom - 32),
              Vec2(p.x + 9, bottom - 32),
              Vec2(p.x + 8, bottom - 22),
              Vec2(p.x + 11, bottom - 10),
              Vec2(p.x - 10, bottom - 10),
              Vec2(p.x - 8, bottom - 22)},
             coat);
        Poly({Vec2(p.x - 3, bottom - 32),
              Vec2(p.x + 4, bottom - 32),
              Vec2(p.x + 5, bottom - 11),
              Vec2(p.x - 3, bottom - 11)},
             C(0x29384D));
        draw->Line(Vec2(p.x - 10, bottom - 29), Vec2(p.x - 14, bottom - 16), 5, Tint(coat, .84f));
        draw->Line(Vec2(p.x + 10, bottom - 29), Vec2(p.x + 14, bottom - 16), 5, coat);
        draw->Line(Vec2(p.x - 10, bottom - 29), Vec2(p.x - 12, bottom - 23), 5, C(0xF1E4CE));
        draw->Circle(p.x - 14, bottom - 13.5f, 2.5f, skin);
        draw->Circle(p.x + 14, bottom - 13.5f, 2.5f, skin);
        draw->RoundedRect(p.x + 12, bottom - 18, 4, 2, 1, C(0xE4C29A));
        draw->Line(Vec2(p.x - 7, bottom - 32), Vec2(p.x + 6, bottom - 15), 2, C(0x354356));
        draw->RoundedRect(p.x + 3, bottom - 20, 6, 7, 1.5f, C(0x28374C));
        draw->Rect(p.x + 5, bottom - 18, 2, 1, C(0xE4BA66));
        draw->Rect(p.x - 2, bottom - 35, 5, 5, skin);

        Poly({Vec2(p.x - 10, bottom - 52),
              Vec2(p.x - 15, bottom - 49),
              Vec2(p.x - 16, bottom - 42),
              Vec2(p.x - 13, bottom - 36),
              Vec2(p.x - 8, bottom - 32),
              Vec2(p.x - 10, bottom - 41),
              Vec2(p.x - 7, bottom - 48)},
             Tint(hair, .85f));
        Ellipse(p.x, bottom - 43, 11.5f, 10.5f, hair);
        Poly({Vec2(p.x - 11, bottom - 45),
              Vec2(p.x - 11, bottom - 37),
              Vec2(p.x - 7, bottom - 35),
              Vec2(p.x - 5, bottom - 43)},
             hair);
        Poly({Vec2(p.x + 7, bottom - 46),
              Vec2(p.x + 12, bottom - 42),
              Vec2(p.x + 10, bottom - 36),
              Vec2(p.x + 6, bottom - 38)},
             Tint(hair, .88f));
        draw->Circle(p.x, bottom - 42, 9, skin);
        Poly({Vec2(p.x - 11, bottom - 44),
              Vec2(p.x - 8, bottom - 52),
              Vec2(p.x + 3, bottom - 54),
              Vec2(p.x + 11, bottom - 47),
              Vec2(p.x + 7, bottom - 44),
              Vec2(p.x + 3, bottom - 48),
              Vec2(p.x - 3, bottom - 41),
              Vec2(p.x - 2, bottom - 47),
              Vec2(p.x - 8, bottom - 38)},
             hair);
        draw->Line(Vec2(p.x - 7, bottom - 48), Vec2(p.x - 4, bottom - 50), 1, C(0xBC8058));
        draw->Line(Vec2(p.x - 8, bottom - 51), Vec2(p.x - 11, bottom - 50), 1.5f, C(0xEAC36E));
        draw->Line(Vec2(p.x - 11, bottom - 50), Vec2(p.x - 11, bottom - 47), 1.5f, C(0xEAC36E));
        draw->Line(Vec2(p.x - 11, bottom - 47), Vec2(p.x - 8, bottom - 46), 1.5f, C(0xEAC36E));
        draw->Rect(p.x + 4, bottom - 44, 2, 2, C(0x493B33));
        draw->Line(Vec2(p.x + 3, bottom - 37), Vec2(p.x + 6, bottom - 38), 1, C(0xAF7665));
        draw->Line(Vec2(p.x - 5, bottom - 33), Vec2(p.x, bottom - 29), 2, Tint(coat, .85f));
        draw->Line(Vec2(p.x + 5, bottom - 33), Vec2(p.x, bottom - 29), 2, coat);
        draw->Line(Vec2(p.x + 3, bottom - 26), Vec2(p.x + 3, bottom - 22), 1, C(0xD5937A));
    }

    void SceneDrawing::SeaAvatar(Vec2 p)
    {
        const Color skin = C(0xF0C4AA);
        const Color hair = C(0x26344E);
        const Color jacket = C(0x303B53);
        const Color lime = C(0xC5D86F);
        const float bottom = p.y;

        Ellipse(p.x, p.y + 3, 15, 6, C(0x020A14, .5f));
        draw->Line(Vec2(p.x - 4, bottom - 17), Vec2(p.x - 6, bottom - 1), 5, C(0x283346));
        draw->Line(Vec2(p.x + 4, bottom - 17), Vec2(p.x + 6, bottom - 1), 5, C(0x232F42));
        draw->RoundedRect(p.x - 10, bottom - 3, 9, 4, 1.5f, C(0xD9DED1));
        draw->RoundedRect(p.x + 3, bottom - 3, 9, 4, 1.5f, C(0xCAD2CA));
        Poly({Vec2(p.x - 11, bottom - 32),
              Vec2(p.x + 10, bottom - 32),
              Vec2(p.x + 12, bottom - 11),
              Vec2(p.x - 12, bottom - 11)},
             jacket);
        Poly({Vec2(p.x - 4, bottom - 32),
              Vec2(p.x + 4, bottom - 32),
              Vec2(p.x + 5, bottom - 12),
              Vec2(p.x - 4, bottom - 12)},
             C(0xADA0C0));
        draw->Line(Vec2(p.x - 10, bottom - 29), Vec2(p.x - 14, bottom - 15), 6, jacket);
        draw->Line(Vec2(p.x + 10, bottom - 29), Vec2(p.x + 14, bottom - 15), 6, jacket);
        draw->Line(Vec2(p.x + 10, bottom - 29), Vec2(p.x + 12, bottom - 23), 6, lime);
        draw->Line(Vec2(p.x - 10, bottom - 24), Vec2(p.x - 12, bottom - 20), 2, lime);
        draw->Circle(p.x - 14, bottom - 13, 2.5f, skin);
        draw->Circle(p.x + 14, bottom - 13, 2.5f, skin);
        draw->Circle(p.x - 7, bottom - 26, 2, lime);
        draw->Rect(p.x - 2, bottom - 35, 5, 5, skin);

        Ellipse(p.x, bottom - 43, 11.5f, 10.5f, hair);
        Poly({Vec2(p.x + 6, bottom - 46),
              Vec2(p.x + 12, bottom - 42),
              Vec2(p.x + 10, bottom - 37),
              Vec2(p.x + 13, bottom - 35),
              Vec2(p.x + 7, bottom - 32),
              Vec2(p.x + 1, bottom - 35)},
             hair);
        draw->Circle(p.x, bottom - 42, 9, skin);
        Poly({Vec2(p.x - 11, bottom - 44),
              Vec2(p.x - 10, bottom - 50),
              Vec2(p.x - 3, bottom - 54),
              Vec2(p.x + 8, bottom - 52),
              Vec2(p.x + 12, bottom - 44),
              Vec2(p.x + 7, bottom - 45),
              Vec2(p.x + 4, bottom - 48),
              Vec2(p.x + 2, bottom - 41),
              Vec2(p.x - 3, bottom - 48),
              Vec2(p.x - 7, bottom - 43)},
             hair);
        draw->Line(Vec2(p.x + 2, bottom - 51), Vec2(p.x, bottom - 45), 2.5f, lime);
        draw->Rect(p.x - 5, bottom - 44, 2, 2, C(0x574936));
        draw->Line(Vec2(p.x - 6, bottom - 37), Vec2(p.x - 3, bottom - 37), 1, C(0xAD7666));
        draw->Circle(p.x + 7, bottom - 42, 3, C(0xE9EADF));
        draw->Circle(p.x + 7, bottom - 42, 1.3f, C(0x778693));
        draw->Line(Vec2(p.x + 8, bottom - 40), Vec2(p.x + 5, bottom - 36), 1, C(0xDCE0D6));
        draw->Line(Vec2(p.x + 5, bottom - 36), Vec2(p.x, bottom - 36), 1, C(0xDCE0D6));
    }

    void SceneDrawing::Character(double x, double y, Color coat, bool player, bool spirit, int id)
    {
        Vec2 p = Iso(x, y);
        float bob = spirit ? float(std::sin(view->time * 2 + id) * 4 - 7) : 0;
        Ellipse(p.x, p.y + 3, 15, 6, C(0x020A14, .5f));
        if (player)
        {
            Ring(p.x, p.y + 3, 19, 8, 2, C(0x83F3DE, .7f).Emissive(.65f));
            PlayerAvatar(p, coat);
            return;
        }
        if (spirit)
        {
            coat = coat.Emissive(.65f);
            Ellipse(p.x, p.y - 23 + bob, 28, 36, Color(coat.r, coat.g, coat.b, .07f).Emissive(.5f));
            Ring(p.x, p.y, 22, 9, 1.4f, Color(coat.r, coat.g, coat.b, .45f).Emissive(.8f));
        }
        float bottom = p.y + bob;
        draw->Line(Vec2(p.x - 5, bottom - 18), Vec2(p.x - 7, bottom), 5, C(0x202D48));
        draw->Line(Vec2(p.x + 5, bottom - 18), Vec2(p.x + 7, bottom), 5, C(0x202D48));
        Poly({Vec2(p.x - 10, bottom - 33),
              Vec2(p.x + 9, bottom - 33),
              Vec2(p.x + 13, bottom - 9),
              Vec2(p.x - 12, bottom - 9)},
             coat);
        draw->Line(Vec2(p.x - 10, bottom - 29), Vec2(p.x - 15, bottom - 14), 5, Tint(coat, .8f));
        draw->Line(Vec2(p.x + 10, bottom - 29), Vec2(p.x + 15, bottom - 14), 5, coat);
        draw->Circle(p.x,
                     bottom - 42,
                     10,
                     C(spirit ? 0xCBFAF2 : 0xF1C9AF).Emissive(spirit ? .45f : 0.f));
        Poly({Vec2(p.x - 11, bottom - 44),
              Vec2(p.x - 8, bottom - 53),
              Vec2(p.x + 5, bottom - 54),
              Vec2(p.x + 12, bottom - 44),
              Vec2(p.x + 5, bottom - 47),
              Vec2(p.x - 2, bottom - 41)},
             C(player ? 0xE2D9EF : 0x29354A));
        draw->Rect(p.x + 4, bottom - 44, 2, 2, C(0x18263C));
        draw->Line(Vec2(p.x - 7, bottom - 31),
                   Vec2(p.x + 7, bottom - 31),
                   3,
                   C(player ? 0xF4B27A : 0xC9F9EF));
    }

    Color SceneDrawing::QuestColor(echo::QuestTarget target)
    {
        switch (target)
        {
        case echo::QuestTarget::Sea:
            return C(0xC5D86F);
        case echo::QuestTarget::Mion:
            return C(0xD7AF7F);
        case echo::QuestTarget::Doyun:
            return C(0x8BA8BC);
        case echo::QuestTarget::Yunseo:
            return C(0xCC9EC3);
        case echo::QuestTarget::Ihyeon:
            return C(0xABD0D7);
        case echo::QuestTarget::Harin:
            return C(0xB5CEB1);
        default:
            return C(0xE5CA91);
        }
    }

    void SceneDrawing::QuestNpc(const echo::QuestAnchor& anchor)
    {
        const Vec2 p = Iso(anchor.x, anchor.y);
        Character(anchor.x, anchor.y, QuestColor(anchor.target), false);

        if (anchor.target == echo::QuestTarget::Mion)
        {
            draw->Circle(p.x - 10, p.y - 48, 4, C(0x665044));
            Poly({Vec2(p.x - 7, p.y - 28),
                  Vec2(p.x + 6, p.y - 28),
                  Vec2(p.x + 8, p.y - 10),
                  Vec2(p.x - 8, p.y - 10)},
                 C(0xE8DCC4));
            draw->Rect(p.x - 4, p.y - 21, 7, 5, C(0xC8B9A0));
        }
        else if (anchor.target == echo::QuestTarget::Doyun)
        {
            Ellipse(p.x - 1, p.y - 50, 10, 4, C(0x5D5E65));
            draw->Rect(p.x + 5, p.y - 26, 9, 12, C(0xE5DDD1));
            draw->Rect(p.x + 6, p.y - 25, 7, 7, C(0x8C9AA3));
        }
        else if (anchor.target == echo::QuestTarget::Yunseo)
        {
            draw->Line(Vec2(p.x - 9, p.y - 46), Vec2(p.x - 10, p.y - 28), 4, C(0x785B7D));
            draw->Line(Vec2(p.x + 9, p.y - 46), Vec2(p.x + 11, p.y - 31), 4, C(0x785B7D));
            draw->Line(Vec2(p.x - 8, p.y - 50), Vec2(p.x + 3, p.y - 52), 3, C(0x967697));
            draw->Circle(p.x + 9, p.y - 42, 3, C(0xE2C195));
        }
        else if (anchor.target == echo::QuestTarget::Ihyeon)
        {
            draw->Line(Vec2(p.x - 7, p.y - 49), Vec2(p.x + 5, p.y - 52), 4, C(0x9AA9AF));
            draw->Rect(p.x - 6, p.y - 44, 5, 3, C(0x314D60));
            draw->Rect(p.x + 1, p.y - 44, 5, 3, C(0x314D60));
            draw->Line(Vec2(p.x - 1, p.y - 43), Vec2(p.x + 1, p.y - 43), 1, C(0x314D60));
            draw->Rect(p.x + 5, p.y - 26, 11, 14, C(0x314D60));
            draw->Rect(p.x + 6, p.y - 25, 9, 10, C(0x8CB9BA));
        }
    }

    void SceneDrawing::QuestObject(const echo::QuestAnchor& anchor)
    {
        const Vec2 p = Iso(anchor.x, anchor.y);
        const Color color = QuestColor(anchor.target);

        if (anchor.npc && anchor.target != echo::QuestTarget::Harin)
        {
            QuestNpc(anchor);
        }
        else if (anchor.target == echo::QuestTarget::Grove)
        {
            Ellipse(p.x, p.y + 1, 22, 9, C(0x3D6D5E, .5f));
            draw->Line(Vec2(p.x, p.y), Vec2(p.x + 2, p.y - 32), 3, C(0x6F9C7E));
            Ellipse(p.x - 7, p.y - 24, 10, 5, C(0x76AE8E));
            Ellipse(p.x + 10, p.y - 32, 11, 6, C(0x9EC3A2));

            if (game->quests.GroveDecorated())
            {
                for (int index = 0; index < 5; ++index)
                {
                    const float x = p.x - 17 + index * 8.0f;
                    const float y = p.y - 7 - (index % 2) * 5.0f;
                    draw->Circle(x, y, 4, C(0xDFC39F));
                    draw->Circle(x, y, 1.5f, C(0xFFF0C3));
                }
            }
        }
        else if (anchor.target == echo::QuestTarget::Trace)
        {
            Ring(p.x, p.y, 23, 9, 1, C(0x96D7CB, .55f));
            draw->Circle(p.x, p.y - 19, 7, C(0xB8E9D4, .24f).Emissive(.5f));
            draw->Circle(p.x, p.y - 19, 3, C(0xB8E9D4).Emissive(.8f));
        }
        else if (anchor.target == echo::QuestTarget::Photo)
        {
            Poly({Vec2(p.x - 10, p.y - 30),
                  Vec2(p.x + 11, p.y - 27),
                  Vec2(p.x + 9, p.y - 5),
                  Vec2(p.x - 12, p.y - 8)},
                 C(0xDDD5C7));
            draw->Rect(p.x - 7, p.y - 26, 14, 13, C(0x718795));
            draw->Circle(p.x - 3, p.y - 21, 2, C(0xB6C3BC));
            draw->Circle(p.x + 3, p.y - 21, 2, C(0xB6C3BC));
        }
        else
        {
            Ellipse(p.x, p.y + 1, 21, 8, C(0x06121D, .5f));
            draw->Line(p, Vec2(p.x, p.y - 22), 5, C(0x486275));
            draw->RoundedRect(p.x - 19, p.y - 50, 38, 28, 3, C(0x304D60));
            draw->Rect(p.x - 15, p.y - 46, 30, 19, C(0x142F40));
            draw->Line(Vec2(p.x - 11, p.y - 39), Vec2(p.x + 10, p.y - 39), 1, color);
            draw->Line(Vec2(p.x - 11, p.y - 34), Vec2(p.x + 5, p.y - 34), 1, color);

            if (anchor.target == echo::QuestTarget::Harin)
            {
                draw->Circle(p.x, p.y - 40, 5, C(0xC9C9B2));
                draw->RoundedRect(p.x - 7, p.y - 34, 14, 8, 3, C(0x8EAAA2));
            }
        }

        const bool active = game->quests.Tracked().target == anchor.target;
        const float labelY = p.y - (anchor.npc ? 78.0f : 65.0f);
        std::wstring name = anchor.name;
        if (anchor.target == echo::QuestTarget::Harin && !game->quests.LinksDisabled() && !active)
        {
            const auto chapters = game->quests.Entries(0);
            if (chapters.size() <= 4 || chapters[4].progress == 0)
            {
                name = L"응답 없는 송신기";
            }
        }
        const float nameWidth = static_cast<float>(name.size()) * 6.4f;
        Label(p.x - nameWidth, labelY, name, 13, color, 600);

        if (active)
        {
            Ring(p.x, p.y + 3, 20, 8, 1.5f, C(0xF3D493, .8f).Emissive(.3f));
            draw->Circle(p.x, labelY - 15, 7, C(0xF0D18B));
            Label(p.x - 2, labelY - 23, L"!", 12, C(0x273241), 700);
        }

        if (Distance(game->x, game->y, anchor.x, anchor.y) < 2.2)
        {
            Label(p.x - 26, p.y + 16, anchor.npc ? L"[E] 대화" : L"[E] 조사", 12, C(0xD7D6BD));
        }
    }

    void SceneDrawing::Building(double x, double y)
    {
        uint32_t seed = Hash(int(x), int(y), 5);
        float height = 75 + (seed % 4) * 30.f;
        Color color = C(seed % 3 == 0 ? 0x3D4D6D : (seed % 3 == 1 ? 0x34485B : 0x4B4667));
        Box(x, y, BuildingWidth, BuildingDepth, height, color);
        Box(x, y, 1.35, 1.2, 6, Tint(color, 1.17f), height);
        Box(x - .25, y - .15, .5, .5, 18, C(0x51647B), height + 6);
        Vec2 b = Iso(x + BuildingWidth * .5, y - BuildingDepth * .5);
        Vec2 c = Iso(x + BuildingWidth * .5, y + BuildingDepth * .5);
        Vec2 d = Iso(x - BuildingWidth * .5, y + BuildingDepth * .5);
        for (int row = 0; row < int(height / 25) - 1; ++row)
        {
            for (int col = 0; col < 4; ++col)
            {
                float t = (col + .55f) / 4;
                bool lit = ((Hash(int(x) + row, int(y) + col) >> 2) % 4) != 0;
                Color light =
                    lit ? C(seed % 2 ? 0xBDA5D2 : 0xE7BC86, .74f).Emissive(1.1f) : C(0x26374C);
                Vec2 q(b.x + (c.x - b.x) * t, b.y + (c.y - b.y) * t - 22 - row * 25);
                Poly({q, Vec2(q.x - 8, q.y + 4), Vec2(q.x - 8, q.y - 5), Vec2(q.x, q.y - 9)},
                     light);
                Vec2 u(d.x + (c.x - d.x) * t, d.y + (c.y - d.y) * t - 22 - row * 25);
                Poly({u, Vec2(u.x + 8, u.y + 4), Vec2(u.x + 8, u.y - 5), Vec2(u.x, u.y - 9)},
                     Tint(light, .7f));
            }
        }
    }

    void SceneDrawing::Lamp(double x, double y)
    {
        Vec2 p = Iso(x, y);
        Ellipse(p.x + 5, p.y, 39, 16, C(0xF4C780, .045f));
        draw->Line(p, Vec2(p.x, p.y - 75), 3, C(0x435B70));
        draw->Line(Vec2(p.x, p.y - 75), Vec2(p.x + 15, p.y - 75), 3, C(0x60748C));
        draw->Circle(p.x + 15, p.y - 73, 11, C(0xFFDDA4, .06f).Emissive(.6f));
        draw->Rect(p.x + 8, p.y - 75, 14, 3, C(0xF1D9B0).Emissive(2.4f));
    }

    void SceneDrawing::Tree(double x, double y, uint32_t seed)
    {
        Vec2 p = Iso(x, y);
        Ellipse(p.x, p.y + 2, 29, 11, C(0x020D16, .34f));
        draw->Line(p, Vec2(p.x, p.y - 51), 6, C(0x3B4859));
        float h = 48 + float(seed % 18);
        Poly({Vec2(p.x, p.y - h - 36),
              Vec2(p.x + 31, p.y - 31),
              Vec2(p.x, p.y - 19),
              Vec2(p.x - 31, p.y - 31)},
             C(0x285D64));
        Poly({Vec2(p.x, p.y - h - 36), Vec2(p.x + 31, p.y - 31), Vec2(p.x, p.y - 19)}, C(0x368578));
        draw->Line(Vec2(p.x, p.y - h - 30), Vec2(p.x, p.y - 27), 1, C(0x80C6A2, .3f));
    }

    void SceneDrawing::Crystal(double x, double y, float height)
    {
        Vec2 p = Iso(x, y);
        Ellipse(p.x, p.y, 38, 17, C(0x76E6D2, .035f));
        Poly({Vec2(p.x, p.y - height),
              Vec2(p.x + 14, p.y - 20),
              Vec2(p.x, p.y + 2),
              Vec2(p.x - 14, p.y - 20)},
             C(0x3EBAAC));
        Poly({Vec2(p.x, p.y - height), Vec2(p.x + 14, p.y - 20), Vec2(p.x, p.y + 2)},
             C(0x81F1D1).Emissive(2.0f));
        draw->Line(Vec2(p.x, p.y - height), Vec2(p.x, p.y + 2), 1, C(0xE0FFEA).Emissive(2.8f));
        Ring(p.x, p.y + 5, 25, 11, 1, C(0x66E0CB, .45f).Emissive(.7f));
    }

    void SceneDrawing::Portal(double x, double y)
    {
        Vec2 p = Iso(x, y);
        Box(x, y, 1.1, .7, 8, C(game->realm ? 0x437B80 : 0x536784));
        Ellipse(p.x, p.y - 45, 24, 42, C(0x70DBC9, .12f));
        Ring(p.x, p.y - 45, 25, 42, 3, C(0x70DBC9, .8f).Emissive(2.2f));
        Ring(p.x, p.y - 45, 31, 49, 1, C(0xC3A5EE, .4f).Emissive(1.0f));
        for (int i = 0; i < 5; ++i)
        {
            float a = float(view->time * .6 + i * 1.3);
            draw->Circle(p.x + std::cos(a) * 26,
                         p.y - 45 + std::sin(a) * 43,
                         2,
                         C(0xD2FFF0).Emissive(2.5f));
        }
        Label(p.x - 37, p.y + 13, game->realm ? L"도시로 연결" : L"LUMIA 접속", 12, C(0xA7E5DD));
    }

    void SceneDrawing::Cafe(double x, double y)
    {
        Box(x, y, CafeWidth, CafeDepth, 70, C(0x57627A));
        Box(x, y, CafeRoofWidth, CafeRoofDepth, 7, C(0x8E797B), 70);
        Vec2 p = Iso(x + CafeWidth * .5, y + CafeDepth * .5, 27);
        Poly({Vec2(p.x - 62, p.y - 30),
              Vec2(p.x, p.y + 1),
              Vec2(p.x, p.y - 23),
              Vec2(p.x - 62, p.y - 54)},
             C(0xC9B6A1));
        Vec2 sign = Iso(x, y, 91);
        draw->RoundedRect(sign.x - 63, sign.y - 12, 126, 29, 4, C(0x1D2F42));
        Label(sign.x - 49, sign.y - 9, L"달빛 우체국", 17, C(0xF0D2AD), 600);
        Vec2 table = Iso(x - 1.0, y + 1.2);
        Ellipse(table.x, table.y - 15, 21, 10, C(0xB29580));
        draw->Line(Vec2(table.x, table.y - 15), Vec2(table.x, table.y + 2), 3, C(0x596172));
    }

    void SceneDrawing::Planter(double x, double y)
    {
        Box(x, y, 1.25, .6, 14, C(0x69798C));
        Box(x, y, 1.08, .48, 3, C(0x304B4E), 14);
        for (int i = 0; i < 5; ++i)
        {
            Vec2 p = Iso(x - .4 + i * .2, y, 25);
            Ellipse(p.x, p.y, 10, 9, C(i % 2 ? 0x5C8E7B : 0x477866));
        }
        Vec2 light = Iso(x, y + .32, 7);
        draw->Line(Vec2(light.x - 23, light.y - 11),
                   Vec2(light.x + 23, light.y + 11),
                   2,
                   C(0xE0C094, .6f));
    }

    void SceneDrawing::Bench(double x, double y)
    {
        Box(x, y, 1.1, .35, 8, C(0x8E7B75), 9);
        Box(x, y - .16, 1.1, .08, 19, C(0xA19389), 17);
        Box(x - .37, y, .08, .3, 9, C(0x43556B));
        Box(x + .37, y, .08, .3, 9, C(0x43556B));
    }

    void SceneDrawing::DiscoveryMarker(int cx, int cy, double x, double y)
    {
        if (Distance(game->x, game->y, x, y) > 11)
        {
            return;
        }
        Vec2 p = Iso(x, y);
        bool found = game->HasDiscovery(game->realm, cx, cy);
        Box(x, y, .45, .45, 16, C(found ? 0x47697B : (game->realm ? 0x547F89 : 0x87776F)));
        Ring(p.x, p.y - 27, 12, 5, 1, C(found ? 0x9CAEB9 : 0xE7C68C, .8f));
        draw->Circle(p.x,
                     p.y - 31 + float(std::sin(view->time * 2) * 3),
                     3,
                     C(found ? 0x9CAEB9 : 0xFFE5AA).Emissive(found ? .35f : 2.0f));
        if (Distance(game->x, game->y, x, y) < 2.4)
        {
            Label(p.x - 68,
                  p.y + 17,
                  found ? L"발견한 기억 보관함" : L"[E] 이름 없는 기록",
                  13,
                  C(0xECD8B0));
        }
    }

    void SceneDrawing::Backdrop()
    {
        bool lumia = game->realm == 1;
        for (int row = 0; row < 18; ++row)
        {
            draw->Rect(
                0,
                row * 50.f,
                1440,
                50,
                C(lumia ? (row < 6 ? 0x101D30 : 0x101F2C) : (row < 6 ? 0x192239 : 0x17283A)));
        }
        for (int i = 0; i < 27; ++i)
        {
            float bx = i * 62.f - 100;
            float by = 260 + float(Hash(i, 0) % 70);
            draw->Rect(bx,
                       by - 90 - float(Hash(i, 2) % 130),
                       40 + float(Hash(i, 1) % 30),
                       230,
                       C(lumia ? 0x213047 : 0x26314A, .33f));
        }
    }

    void SceneDrawing::Tile(double x, double y, int cellX, int cellY)
    {
        const bool lumia = game->realm == 1;
        const uint32_t seed = Hash(cellX, cellY);
        const bool lot = !lumia && CityLotTile(cellX, cellY);
        const bool plaza = PlazaTile(cellX, cellY) && !lot;
        const bool road = lumia ? RoadGridTile(cellX, cellY) : CityRoadTile(cellX, cellY);
        Color tile = lumia ? C(seed % 3 == 0 ? 0x24464B : 0x203E44)
                           : C(road ? 0x26364A : (lot ? 0x465164 : 0x3A495C));
        if (lumia && road)
        {
            tile = C(0x304C59);
        }
        Diamond(x, y, 47.3f, 23.5f, tile);
        if (plaza)
        {
            Diamond(x, y, 45, 22, C(lumia ? 0x315D61 : 0x46566A));
        }
        if (road && Mod(cellX + cellY, 3) == 0 && !plaza)
        {
            draw->Line(Iso(x - .23, y), Iso(x + .23, y), 2, C(lumia ? 0x7FD5BB : 0xB7A68B, .45f));
        }
        if (lumia && seed % 19 == 0)
        {
            Vec2 p = Iso(x, y);
            draw->Circle(p.x, p.y, 2, C(0x8DE2B8, .5f));
        }
    }

    void SceneDrawing::Hub(double x, double y)
    {
        const bool lumia = game->realm == 1;
        const Vec2 center = Iso(x, y);
        const float rx = lumia ? 190.07f : 104.f;
        const float ry = lumia ? 95.04f : 52.f;
        Ring(center.x, center.y, rx, ry, 1, C(lumia ? 0x87D5C6 : 0xD0BFA4, .5f));
        Ring(center.x, center.y, rx + 6, ry + 3, 1, C(lumia ? 0x87D5C6 : 0xD0BFA4, .15f));
        if (lumia)
        {
            Label(center.x - 57, center.y + 105, L"공명 거점 · 안전지대", 12, C(0x91C6BD));
        }
    }

    void SceneDrawing::Arena(double x, double y)
    {
        const Vec2 arena = Iso(x, y);
        Ring(arena.x, arena.y, 180, 90, 1.5f, C(0xB493CF, .38f).Emissive(.25f));
        Ring(arena.x, arena.y, 170, 85, 1, C(0xB493CF, .16f));
        Label(arena.x - 62, arena.y + 93, L"송신탑의 잔향 · 보스", 12, C(0xB3A4CA));
    }

    void SceneDrawing::AmbientParticle(int index)
    {
        const float x = float(Hash(index, 4) % 1440);
        const float y = float(std::fmod(Hash(index, 9) % 900 + view->time * (3 + index % 5), 900));
        draw->Circle(x, y, index % 5 == 0 ? 2.f : 1.f, C(0xA8E6D1, .14f + (index % 4) * .06f));
    }

    void SceneDrawing::Sea(double x, double y)
    {
        const Vec2 p = Iso(x, y);
        SeaAvatar(p);
        Label(p.x - 13, p.y - 78, L"세아", 14, C(0xE6D5EE));
        if (game->quests.Tracked().target == echo::QuestTarget::Sea)
        {
            Ring(p.x, p.y + 3, 20, 8, 1.5f, C(0xF0D18B, .8f));
            draw->Circle(p.x, p.y - 94, 7, C(0xF0D18B));
            Label(p.x - 2, p.y - 102, L"!", 12, C(0x273241), 700);
        }
        if (Distance(game->x, game->y, x, y) < 2)
        {
            Label(p.x - 30, p.y + 15, L"[E] 대화", 12, C(0xD2C2DF));
        }
    }

} // namespace prototype
