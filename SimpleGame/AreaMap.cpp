#include "stdafx.h"
#include "AreaMap.h"
#include "InterfaceStyle.h"
#include "SceneDrawing.h"
#include "SceneGraph.h"
#include "WorldActors.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace prototype
{
    namespace
    {
        using namespace layout;
        constexpr int MinimapRange = 12;
        constexpr int AreaMapRange = 24;
        constexpr size_t VisibleRows = 7;

        bool InRange(const echo::GameState& game, double x, double y, double range)
        {
            return std::abs(x - game.x) <= range && std::abs(y - game.y) <= range;
        }

        struct MapProjection
        {
            const echo::GameState& game;
            int range;
            Vec2 center;
            float width;
            float height;

            Vec2 Project(double x, double y) const
            {
                const double dx = (x - game.x) / (2 * range);
                const double dy = (y - game.y) / (2 * range);
                return {center.x + float(dx - dy) * width, center.y + float(dx + dy) * height};
            }
        };

        struct Contact
        {
            double x;
            double y;
            const echo::QuestAnchor* story = nullptr;
            const echo::Npc* resident = nullptr;
            const echo::Monster* monster = nullptr;
            const echo::BossEncounter* arena = nullptr;
        };

        std::vector<Contact> CollectContacts(const echo::GameState& game,
                                             int range,
                                             bool monsters,
                                             const SceneGraph* streamed = nullptr)
        {
            std::vector<Contact> contacts;
            if (!monsters)
            {
                for (const auto& anchor : echo::QuestAnchors())
                {
                    if (anchor.npc && anchor.realm == game.realm
                        && InRange(game, anchor.x, anchor.y, range))
                    {
                        contacts.push_back({anchor.x, anchor.y, &anchor});
                    }
                }
                if (game.realm == 1)
                {
                    for (const auto& npc : game.residents.Nearby())
                    {
                        if (InRange(game, npc.x, npc.y, range))
                        {
                            contacts.push_back({npc.x, npc.y, nullptr, &npc});
                        }
                    }
                }
                return contacts;
            }

            if (game.realm == 1)
            {
                auto addMonster = [&](const echo::Monster& monster)
                {
                    const bool awaitingBoss = !streamed && monster.boss && monster.health <= 0;
                    const double x = awaitingBoss ? monster.homeX : monster.x;
                    const double y = awaitingBoss ? monster.homeY : monster.y;
                    if ((monster.health > 0 || awaitingBoss) && InRange(game, x, y, range))
                    {
                        contacts.push_back({x, y, nullptr, nullptr, &monster});
                    }
                };
                // The minimap fits inside the streamed actor radius. Only the large map
                // needs the saved monster records beyond the current scene.
                if (streamed)
                {
                    if (const auto* group = streamed->Find("monsters"))
                    {
                        for (const auto& actor : group->Children())
                        {
                            if (const auto* monster =
                                    dynamic_cast<const MonsterActor*>(actor.get());
                                monster && monster->IsVisible())
                            {
                                addMonster(monster->Data());
                            }
                        }
                    }
                }
                else
                {
                    for (const auto& monster : game.combat.monsters)
                    {
                        addMonster(monster);
                    }
                    for (const auto& arena : echo::CombatWorld::StoryAreaBossEncounters())
                    {
                        if (InRange(game, arena.x, arena.y, range)
                            && std::none_of(contacts.begin(), contacts.end(), [&](const Contact& contact)
                                            {
                                                const auto* monster = contact.monster;
                                                return monster && monster->boss
                                                       && monster->zoneX == arena.zoneX
                                                       && monster->zoneY == arena.zoneY;
                                            }))
                        {
                            contacts.push_back({arena.x, arena.y, nullptr, nullptr, nullptr, &arena});
                        }
                    }
                }
            }
            return contacts;
        }

        enum class Symbol
        {
            Npc,
            Shop,
            Monster,
            Boss
        };

        constexpr std::array<unsigned, 4> SymbolColors = {0x9DDEBE, 0xF2CB86, 0xF2A081, 0xF2A8D2};

        void DrawSymbol(Renderer& draw, Vec2 p, Symbol type, float size, unsigned color)
        {
            switch (type)
            {
            case Symbol::Npc:
                draw.Circle(p.x, p.y, size, C(color));
                break;
            case Symbol::Shop:
                draw.Rect(p.x - size, p.y - size, size * 2, size * 2, C(color));
                break;
            case Symbol::Monster:
                draw.Polygon(
                    {{p.x, p.y - size}, {p.x + size, p.y}, {p.x, p.y + size}, {p.x - size, p.y}},
                    C(color));
                break;
            case Symbol::Boss:
                draw.Polygon(
                    {{p.x, p.y - size}, {p.x + size, p.y + size}, {p.x - size, p.y + size}},
                    C(color));
                break;
            }
        }

        Symbol ContactSymbol(const Contact& contact)
        {
            if (contact.arena)
            {
                return Symbol::Boss;
            }
            if (contact.monster)
            {
                return contact.monster->boss ? Symbol::Boss : Symbol::Monster;
            }
            return contact.resident && contact.resident->job == echo::NpcJob::Merchant
                       ? Symbol::Shop
                       : Symbol::Npc;
        }

        unsigned ContactColor(const Contact& contact, Symbol symbol)
        {
            if (contact.arena || (contact.monster && contact.monster->boss))
            {
                if (contact.arena || contact.monster->health <= 0)
                {
                    return 0x94A5B8;
                }
                return echo::CombatWorld::BossAttack(contact.monster->kind).color;
            }
            if (contact.resident && (contact.resident->defeated || contact.resident->hostile))
            {
                return contact.resident->defeated ? 0x94A5B8 : 0xF5879F;
            }
            if (contact.resident && contact.resident->rivalId)
            {
                return 0xF7CE88;
            }
            return SymbolColors[static_cast<size_t>(symbol)];
        }

        void DrawContact(Renderer& draw,
                         const MapProjection& map,
                         const Contact& contact,
                         float size)
        {
            const Symbol symbol = ContactSymbol(contact);
            if (symbol == Symbol::Boss)
            {
                size += 1.5f;
            }
            DrawSymbol(draw,
                       map.Project(contact.x, contact.y),
                       symbol,
                       size,
                       ContactColor(contact, symbol));
        }

        void DrawLegend(Renderer& draw, float x, float y)
        {
            constexpr const wchar_t* labels[] = {L"NPC", L"상점", L"몬스터", L"보스"};
            for (size_t i = 0; i < SymbolColors.size(); ++i)
            {
                DrawSymbol(draw, {x, y + 8}, static_cast<Symbol>(i), 3.5f, SymbolColors[i]);
                draw.Text(x + 9, y, labels[i], 11, C(0xB7CCD7));
                x += i == 2 ? 65 : 47;
            }
        }

        void DrawTerrain(Renderer& draw, const MapProjection& map, const ui::Theme& theme,
                         double time)
        {
            const double left = map.game.x - map.range;
            const double right = map.game.x + map.range;
            const double top = map.game.y - map.range;
            const double bottom = map.game.y + map.range;
            const std::array<Vec2, 4> corners = {map.Project(left, top), map.Project(right, top),
                                                 map.Project(right, bottom), map.Project(left, bottom)};
            draw.Polygon({corners[0], corners[1], corners[2], corners[3]},
                         C(theme.selected, .78f));
            for (size_t i = 0; i < corners.size(); ++i)
            {
                draw.Line(corners[i], corners[(i + 1) % corners.size()], 1,
                          C(theme.signal, .66f));
            }

            auto roads = [&](double low, double high, double start, double end, bool constantX)
            {
                for (int road = int(std::ceil(low / RoadSpacing)) * RoadSpacing; road <= high;
                     road += RoadSpacing)
                {
                    auto segment = [&](double first, double last)
                    {
                        if (last > first)
                        {
                            const auto a =
                                constantX ? map.Project(road, first) : map.Project(first, road);
                            const auto b =
                                constantX ? map.Project(road, last) : map.Project(last, road);
                            draw.Line(a, b, map.range == MinimapRange ? 1.f : 1.5f,
                                      C(theme.signal, theme.hologram ? .36f : .27f));
                        }
                    };
                    if (map.game.realm == 0 && road == 0)
                    {
                        segment(start, std::min(end, -2.5));
                        segment(std::max(start, 2.5), end);
                    }
                    else
                    {
                        segment(start, end);
                    }
                }
            };
            roads(left, right, top, bottom, true);
            roads(top, bottom, left, right, false);
            if (theme.hologram)
            {
                const double phase = std::fmod(time * .24, 1.0);
                const double scan = left + phase * (right - left);
                const Vec2 a = map.Project(scan, top);
                const Vec2 b = map.Project(scan, bottom);
                draw.Line(a, b, 5, C(theme.accent, .12f));
                draw.Line(a, b, 1, C(theme.accent, .62f));
            }
        }

        void DrawWaypoints(Renderer& draw, const MapProjection& map, const SceneGraph& graph)
        {
            const auto tracked = map.game.quests.Tracked().target;
            auto plot = [&](double x, double y, unsigned color)
            {
                if (InRange(map.game, x, y, map.range))
                {
                    const auto p = map.Project(x, y);
                    draw.Circle(p.x, p.y, 2.5f, C(color));
                }
            };
            for (const auto& anchor : echo::QuestAnchors())
            {
                if (anchor.realm == map.game.realm
                    && (anchor.target == tracked
                        || (!anchor.npc && InRange(map.game, anchor.x, anchor.y, 3.2))))
                {
                    if (anchor.npc && InRange(map.game, anchor.x, anchor.y, map.range))
                    {
                        const auto p = map.Project(anchor.x, anchor.y);
                        const float radius = map.range == MinimapRange ? 6.f : 8.f;
                        draw.Ring(p, radius, radius, 1.5f, C(0xF0D18B));
                    }
                    else
                    {
                        plot(anchor.x, anchor.y, anchor.target == tracked ? 0xF0D18B : 0x9E9CB7);
                    }
                }
            }
            for (const char* group : {"landmarks", "discoveries", "drops", "echoes"})
            {
                const auto* parent = graph.Find(group);
                if (!parent)
                {
                    continue;
                }
                for (const auto& actor : parent->Children())
                {
                    if (!actor->IsVisible())
                    {
                        continue;
                    }
                    const auto& interaction = actor->Interaction();
                    const auto p = actor->WorldPosition();
                    if (interaction.kind == InteractionKind::Portal)
                    {
                        plot(p.x, p.y, 0xC9B4E2);
                    }
                    else if (interaction.kind == InteractionKind::Echo)
                    {
                        plot(p.x, p.y, 0x9AEAD8);
                    }
                    else if (dynamic_cast<const LootActor*>(actor.get())
                             || (interaction.kind == InteractionKind::Discovery
                                 && map.game.HasDiscovery(map.game.realm,
                                                          interaction.cellX,
                                                          interaction.cellY)))
                    {
                        plot(p.x, p.y, 0xE9D38E);
                    }
                }
            }
        }

        std::wstring Name(const Contact& contact)
        {
            if (contact.arena)
            {
                return echo::CombatWorld::MonsterName(contact.arena->kind);
            }
            if (contact.monster)
            {
                return echo::CombatWorld::MonsterName(contact.monster->kind);
            }
            return contact.resident ? contact.resident->name : contact.story->name;
        }

        std::wstring Detail(const Contact& contact)
        {
            if (contact.arena)
            {
                return L"보스 경기장 · 가까이 가면 출현";
            }
            if (const auto* monster = contact.monster)
            {
                if (monster->boss && monster->health <= 0)
                {
                    return L"보스 경기장 · 재출현까지 "
                           + std::to_wstring(int(std::ceil(monster->respawnTimer))) + L"초";
                }
                return std::wstring(monster->boss ? L"보스" : L"일반") + L" Lv."
                       + std::to_wstring(monster->level) + L"  ·  HP "
                       + std::to_wstring(int(std::ceil(monster->health))) + L" / "
                       + std::to_wstring(int(std::ceil(monster->maxHealth)))
                       + (monster->telegraph > 0 ? L"  ·  공격 예고" : L"");
            }
            if (const auto* npc = contact.resident)
            {
                return std::wstring(echo::NpcWorld::JobName(npc->job)) + L"  ·  "
                       + echo::NpcWorld::Activity(*npc);
            }
            return L"스토리 NPC";
        }

        double DistanceSquared(const echo::GameState& game, const Contact& contact)
        {
            const double dx = contact.x - game.x;
            const double dy = contact.y - game.y;
            return dx * dx + dy * dy;
        }
    } // namespace

    void MoveAreaMapSelection(const echo::GameState& game, View& view, int direction)
    {
        const bool visiting = view.mapTab == AreaMapTab::NpcVisit;
        const size_t count = visiting ? echo::CityNpcAnchors().size()
                                     : CollectContacts(game, AreaMapRange,
                                                       view.mapTab == AreaMapTab::Monsters).size();
        view.npcVisitFeedback.clear();
        if (count == 0)
        {
            view.mapSelection = 0;
            return;
        }
        const size_t current = std::min(view.mapSelection, count - 1);
        view.mapSelection = direction < 0 ? (current + count - 1) % count : (current + 1) % count;
    }

    void SceneDrawing::Minimap()
    {
        const MapProjection map{*game, MinimapRange, {1286, 632}, 105, 61};
        const auto& theme = ui::ForRealm(game->realm == 1);
        Panel(1164, 530, 244, 276);
        Label(1181, 544, L"주변 지도", 14, C(theme.text), 600);
        Label(1293, 545, L"[M] 지역 지도", 12, C(theme.accent));
        ui::Rule(*draw, theme, 1180, 567, 212);
        DrawTerrain(*draw, map, theme, view->time);
        DrawWaypoints(*draw, map, *graph);
        const auto monsters = CollectContacts(*game, map.range, true, graph);
        const auto npcs = CollectContacts(*game, map.range, false);
        for (const auto& monster : monsters)
        {
            DrawContact(*draw, map, monster, 3.5f);
        }
        for (const auto& npc : npcs)
        {
            DrawContact(*draw, map, npc, 3.5f);
        }
        draw->Ring(map.center, 5, 5, 1.5f, C(theme.text));
        Label(1181,
              709,
              L"NPC " + std::to_wstring(npcs.size()) + L"  ·  몬스터 "
                  + std::to_wstring(monsters.size()),
              13,
              C(theme.text));
        ui::Rule(*draw, theme, 1180, 733, 212);
        DrawLegend(*draw, 1186, 741);
        Label(1181, 774, L"플레이어 중심 ±12칸", 11, C(theme.muted));
    }

    void SceneDrawing::AreaMap()
    {
        const MapProjection map{*game, AreaMapRange, {515, 446}, 302, 174};
        const auto& theme = ui::ForRealm(game->realm == 1);
        ui::Scrim(*draw, theme, .56f);
        Panel(166, 122, 1108, 650, .95f);
        Label(196,
              147,
              game->realm == 1 ? L"루미아 지역 지도" : L"현실 도시 지역 지도",
              26,
              C(theme.text),
              700);
        std::wstring bounds = L"플레이어 중심 좌우·상하 ±24칸";
        if (game->realm == 1)
        {
            bounds += L"  ·  ";
            bounds += echo::CombatWorld::RegionName(echo::CombatWorld::RegionAt(game->x, game->y));
            bounds += L"  ·  현재 위험도 " + std::to_wstring(game->combat.DangerAt(game->x, game->y));
        }
        Label(198, 194, bounds, 14, C(theme.muted));
        Label(1108, 155, L"[M / ESC] 닫기", 14, C(theme.accent));
        ui::Field(*draw, theme, 196, 229, 638, 423);
        DrawTerrain(*draw, map, theme, view->time);
        DrawWaypoints(*draw, map, *graph);
        auto npcs = CollectContacts(*game, map.range, false);
        auto monsters = CollectContacts(*game, map.range, true);
        for (const auto& monster : monsters)
        {
            DrawContact(*draw, map, monster, 5);
        }
        for (const auto& npc : npcs)
        {
            DrawContact(*draw, map, npc, 5);
        }
        draw->Ring(map.center, 7, 7, 2, C(theme.text));
        DrawLegend(*draw, 210, 665);

        ui::Field(*draw, theme, 848, 206, 393, 511);
        const auto tab = [&](float x, float width, AreaMapTab value, const std::wstring& label)
        {
            const bool active = view->mapTab == value;
            ui::Field(*draw, theme, x, 216, width, 32, active);
            Label(x + 9, 222, label, 14, C(active ? theme.accent : theme.muted), 600);
        };
        const bool city = game->realm == 0;
        tab(864, city ? 110.f : 164.f, AreaMapTab::Npcs, L"[1] NPC " + std::to_wstring(npcs.size()));
        tab(city ? 982.f : 1040.f,
            city ? 121.f : 185.f,
            AreaMapTab::Monsters,
            L"[2] 몬스터 " + std::to_wstring(monsters.size()));
        if (city)
        {
            tab(1111, 114, AreaMapTab::NpcVisit, L"[3] NPC 방문");
            Label(206, 709, L"[3] NPC 방문 · 지도 밖에 있는 도시 NPC도 선택할 수 있습니다.", 13,
                  C(theme.accent));
            if (view->mapTab == AreaMapTab::NpcVisit)
            {
                NpcVisitList();
                return;
            }
        }

        auto& contacts = view->mapTab == AreaMapTab::Monsters ? monsters : npcs;
        if (contacts.empty())
        {
            Label(869, 272, L"이 범위에 표시할 개체가 없습니다.", 14, C(theme.muted));
            return;
        }
        std::stable_sort(contacts.begin(),
                         contacts.end(),
                         [&](const Contact& a, const Contact& b)
                         {
                             const bool bossA = ContactSymbol(a) == Symbol::Boss;
                             const bool bossB = ContactSymbol(b) == Symbol::Boss;
                             if (bossA != bossB)
                             {
                                 return bossA;
                             }
                             return DistanceSquared(*game, a) < DistanceSquared(*game, b);
                         });
        const size_t selected = std::min(view->mapSelection, contacts.size() - 1);
        const auto& contact = contacts[selected];
        const auto p = map.Project(contact.x, contact.y);
        draw->Ring(p, 11, 11, 2, C(theme.text));
        DrawContact(*draw, map, contact, 5);

        const size_t first = (selected / VisibleRows) * VisibleRows;
        const size_t end = std::min(first + VisibleRows, contacts.size());
        for (size_t i = first; i < end; ++i)
        {
            const auto& item = contacts[i];
            const float y = 258 + float(i - first) * 55;
            ui::Field(*draw, theme, 861, y, 366, 51, i == selected);
            const auto symbol = ContactSymbol(item);
            DrawSymbol(*draw, {879, y + 15}, symbol, 4, ContactColor(item, symbol));
            Label(892, y + 4, Name(item), 15, C(theme.text), 600);
            Label(877, y + 26, Detail(item), 12, C(theme.muted));
            Label(1150,
                  y + 5,
                  std::to_wstring(int(std::round(std::sqrt(DistanceSquared(*game, item))))) + L"칸",
                  13,
                  C(theme.accent));
        }
        Label(869,
              656,
              L"[↑ / ↓] 선택  ·  " + std::to_wstring(selected + 1) + L" / "
                  + std::to_wstring(contacts.size()),
              13,
              C(theme.text));
        Label(869,
              680,
              L"선택 위치  X " + std::to_wstring(std::lround(contact.x)) + L"  Y "
                  + std::to_wstring(std::lround(contact.y)),
              12,
              C(theme.muted));
    }

    void SceneDrawing::NpcVisitList()
    {
        const auto& theme = ui::ForRealm(false);
        const auto& npcs = echo::CityNpcAnchors();
        if (npcs.empty())
        {
            Label(869, 272, L"방문할 도시 NPC가 없습니다.", 14, C(theme.muted));
            return;
        }

        const auto* tracked = game->TrackedCityNpc();
        const size_t selected = std::min(view->mapSelection, npcs.size() - 1);
        const size_t first = (selected / VisibleRows) * VisibleRows;
        const size_t end = std::min(first + VisibleRows, npcs.size());
        for (size_t i = first; i < end; ++i)
        {
            const auto& npc = *npcs[i];
            const bool isTracked = &npc == tracked;
            const bool met = game->HasMetCityNpc(npc.target);
            const bool available = isTracked || met;
            const float y = 258 + float(i - first) * 55;
            const unsigned color = available ? theme.accent : theme.muted;
            ui::Field(*draw, theme, 861, y, 366, 51, i == selected);
            DrawSymbol(*draw, {879, y + 15}, Symbol::Npc, 4, color);
            Label(892, y + 4, npc.name, 15, C(available ? theme.text : theme.muted), 600);
            Label(877, y + 26, isTracked ? L"퀘스트 목적지" : (met ? L"대화 기록 있음" : L"방문 잠김"),
                  12, C(color));
            Label(1130, y + 5,
                  std::to_wstring(std::lround(std::hypot(npc.x - game->x, npc.y - game->y))) + L"칸",
                  13, C(color));
        }

        const auto* npc = npcs[selected];
        const bool available = npc == tracked || game->HasMetCityNpc(npc->target);
        Label(869, 650, L"[↑ / ↓] 선택", 13, C(theme.text));
        if (available)
        {
            Label(1012, 650, L"[ENTER] 바로 방문", 13, C(theme.accent), 600);
        }
        const auto hint = available ? L"NPC 근처로 이동합니다. 도착 후 [E]로 대화하세요."
                                    : L"대화한 적이 있거나 현재 퀘스트의 목적지여야 합니다.";
        QuestText(869, 676, view->npcVisitFeedback.empty() ? hint : view->npcVisitFeedback,
                  12, C(view->npcVisitFeedback.empty() ? theme.muted : theme.accent), 31.0, 2);
    }
} // namespace prototype
