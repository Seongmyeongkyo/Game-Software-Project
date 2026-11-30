#include "stdafx.h"
#include "Level.h"
#include "ActorCollection.h"
#include "WorldActors.h"
#include "ScreenActor.h"
#include "Renderer.h"
#include "WorldLayout.h"
#include <cmath>

namespace prototype
{
    Level::Level(int realm)
        : m_Realm(realm)
    {
        for (const char* name : {"terrain",
                                 "landmarks",
                                 "discoveries",
                                 "monsters",
                                 "drops",
                                 "echoes",
                                 "characters",
                                 "projectiles",
                                 "atmosphere",
                                 "ui"})
        {
            m_Graph.Root().Spawn<Actor>(name);
        }
        auto& landmarks = Group("landmarks");
        landmarks.Spawn<EnvironmentActor>("backdrop", EnvironmentKind::Backdrop);
        landmarks.Spawn<EnvironmentActor>("hub", EnvironmentKind::Hub);
        landmarks.Spawn<DecorationActor>("portal", DecorationKind::Portal).SetPosition(-2, .8);
        Group("characters").Spawn<PlayerActor>();
        auto& ui = Group("ui");
        ui.SetScreenSpace(true);
        ui.Spawn<ScreenActor>("hud", ScreenElement::Hud, 0);
        ui.Spawn<ScreenActor>("quest-tracker", ScreenElement::QuestTracker, 10);
        ui.Spawn<ScreenActor>("minimap", ScreenElement::Minimap, 20);
        ui.Spawn<ScreenActor>("combat", ScreenElement::CombatHud, 30);
        ui.Spawn<ScreenActor>("death-flash", ScreenElement::DeathFlash, 40);
        ui.Spawn<ScreenActor>("quests", ScreenElement::QuestJournal, 50);
        ui.Spawn<ScreenActor>("area-map", ScreenElement::AreaMap, 55);
        ui.Spawn<ScreenActor>("dialogue", ScreenElement::Dialogue, 60);
        ui.Spawn<ScreenActor>("journal", ScreenElement::Journal, 70);
        ui.Spawn<ScreenActor>("trade", ScreenElement::Shop, 80);
        m_Graph.Root().SetEnabled(false);
    }

    int Level::Realm() const
    {
        return m_Realm;
    }

    SceneGraph& Level::Graph()
    {
        return m_Graph;
    }

    const SceneGraph& Level::Graph() const
    {
        return m_Graph;
    }

    Actor& Level::Group(const std::string& name)
    {
        return *m_Graph.Root().FindChild(name);
    }

    void Level::OnEnter()
    {
    }

    void Level::OnExit()
    {
    }

    void Level::SetActive(bool active)
    {
        if (active == m_Active)
        {
            return;
        }
        if (active)
        {
            OnEnter();
        }
        else
        {
            OnExit();
        }
        m_Active = active;
        m_Graph.Root().SetEnabled(active);
    }

    void Level::PlaceQuestActors()
    {
        for (const auto& anchor : echo::QuestAnchors())
        {
            if (anchor.realm == m_Realm)
            {
                Group("landmarks").Spawn<QuestActor>(anchor);
            }
        }
    }

    Actor& Level::EnsureCell(int x, int y)
    {
        const auto key = std::make_pair(x, y);
        const std::string name = "cell-" + std::to_string(x) + "_" + std::to_string(y);
        const auto existing = m_Cells.find(key);
        Actor* node = Group("terrain").FindChild(name);
        if (existing != m_Cells.end())
        {
            // Graph ownership can remove a cell; never dereference a cached dead node.
            if (node == existing->second)
            {
                return *node;
            }
            m_Cells.erase(existing);
        }
        if (node)
        {
            m_Cells.emplace(key, node);
            return *node;
        }
        auto& cell = Group("terrain").Spawn<Actor>(name);
        cell.SetPosition(x, y);
        cell.Spawn<TerrainTileActor>(m_Realm, x, y);
        PopulateCell(cell, x, y);
        m_Cells.emplace(key, &cell);
        return cell;
    }

    void Level::StreamTerrain(double x, double y)
    {
        const int centerX = int(std::floor(x));
        const int centerY = int(std::floor(y));
        if (m_TerrainReady && centerX == m_CenterX && centerY == m_CenterY)
        {
            return;
        }
        m_CenterX = centerX;
        m_CenterY = centerY;
        m_TerrainReady = true;
        constexpr int radius = 15;
        for (auto cell = m_Cells.begin(); cell != m_Cells.end();)
        {
            if (std::abs(cell->first.first - centerX) > radius
                || std::abs(cell->first.second - centerY) > radius)
            {
                Actor* node =
                    Group("terrain").FindChild("cell-" + std::to_string(cell->first.first) + "_"
                                               + std::to_string(cell->first.second));
                if (node)
                {
                    node->Destroy();
                }
                cell = m_Cells.erase(cell);
            }
            else
            {
                ++cell;
            }
        }
        for (int sum = -radius * 2; sum <= radius * 2; ++sum)
        {
            for (int dx = -radius; dx <= radius; ++dx)
            {
                const int dy = sum - dx;
                if (dy >= -radius && dy <= radius)
                {
                    EnsureCell(centerX + dx, centerY + dy);
                }
            }
        }
    }

    void Level::StreamDiscoveries(double x, double y)
    {
        ActorCollection actors(Group("discoveries"));
        const int cellX = int(std::floor(x / 8));
        const int cellY = int(std::floor(y / 8));
        for (int cx = cellX - 1; cx <= cellX + 1; ++cx)
        {
            for (int cy = cellY - 1; cy <= cellY + 1; ++cy)
            {
                const std::string name = "record-" + std::to_string(cx) + "_" + std::to_string(cy);
                actors.Touch<DiscoveryActor>(name, cx, cy);
            }
        }
    }

    void Level::SynchronizeEntities(const echo::GameState&)
    {
    }

    void Level::Update(double dt, const echo::GameState& state, const View& view)
    {
        // Streaming follows the camera even while it catches up after death.
        // Collision queries independently ensure cells around their queried point.
        StreamTerrain(view.cameraX, view.cameraY);
        StreamDiscoveries(state.x, state.y);
        SynchronizeEntities(state);
        m_Graph.Update(dt, SceneContext{state, view});
    }

    void Level::Render(RenderContext& context) const
    {
        const Vec2 previousOffset = context.renderer.DrawOffset();
        for (const Actor* actor : m_Graph.DrawOrder())
        {
            if (actor->Layer() == ActorLayer::Overlay)
            {
                context.renderer.BeginOverlay();
            }
            const auto p = actor->WorldPosition();
            context.renderer.SetDrawOffset(
                actor->IsScreenSpace() ? Vec2(float(p.x), float(p.y - p.z)) : Vec2(0, float(-p.z)));
            actor->Draw(context);
        }
        context.renderer.SetDrawOffset(previousOffset);
    }

    bool Level::IsBlocked(double x, double y)
    {
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) >= 1.0e7 || std::abs(y) >= 1.0e7)
        {
            return true;
        }
        if (m_Realm == 0)
        {
            // Queries may precede the first render or lie outside the camera window.
            if (std::abs(x - m_CenterX) > 15 || std::abs(y - m_CenterY) > 15)
            {
                m_TerrainReady = false;
            }
            EnsureCell(int(std::round(x / layout::BuildingSpacing)) * layout::BuildingSpacing,
                       int(std::round(y / layout::BuildingSpacing)) * layout::BuildingSpacing);
        }
        return m_Graph.IsBlocked(x, y);
    }

    std::vector<InteractionHit> Level::Interactions(double x, double y) const
    {
        return m_Graph.Interactions(x, y);
    }
} // namespace prototype
