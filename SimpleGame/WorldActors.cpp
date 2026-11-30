#include "stdafx.h"
#include "WorldActors.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"

namespace prototype
{
    using namespace layout;

    TerrainTileActor::TerrainTileActor(int realm, int cellX, int cellY)
        : Actor("tile", ActorLayer::Ground)
    {
        const bool lumia = realm == 1;
        const uint32_t seed = Hash(cellX, cellY);
        const bool lot = !lumia && CityLotTile(cellX, cellY);
        const bool plaza = PlazaTile(cellX, cellY) && !lot;
        const bool road = lumia ? RoadGridTile(cellX, cellY) : CityRoadTile(cellX, cellY);
        if (lumia)
        {
            m_MeshFlags |= mesh::Lumia;
        }
        if (lot)
        {
            m_MeshFlags |= mesh::Lot;
        }
        if (plaza)
        {
            m_MeshFlags |= mesh::Plaza;
        }
        if (road)
        {
            m_MeshFlags |= mesh::Road;
        }
        if (seed % 3 == 0)
        {
            m_MeshFlags |= mesh::Alternate;
        }
        if (road && Mod(cellX + cellY, 3) == 0 && !plaza)
        {
            m_MeshFlags |= mesh::Marking;
        }
        if (lumia && seed % 19 == 0)
        {
            m_MeshFlags |= mesh::Sparkle;
        }
    }

    void TerrainTileActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        context.renderer.TerrainTile(SceneDrawing(context).Iso(p.x, p.y), m_MeshFlags);
    }

    DecorationActor::DecorationActor(std::string name, DecorationKind kind)
        : Actor(std::move(name)),
          m_Kind(kind)
    {
        if (kind == DecorationKind::Building)
        {
            SetCollider(BuildingWidth * .5, BuildingDepth * .5, PlayerClearance);
        }
        else if (kind == DecorationKind::Cafe)
        {
            SetCollider(CafeWidth * .5, CafeDepth * .5, PlayerClearance);
        }
        else if (kind == DecorationKind::Portal)
        {
            ActorInteraction interaction;
            interaction.kind = InteractionKind::Portal;
            interaction.radius = 2.4;
            SetInteraction(interaction);
        }
    }

    void DecorationActor::SetDrawDistance(double distance)
    {
        m_DrawDistance = distance;
    }

    void DecorationActor::Update(double, const SceneContext& context)
    {
        const auto p = WorldPosition();
        SetContentVisible(m_DrawDistance <= 0
                          || Distance(context.state.x, context.state.y, p.x, p.y) < m_DrawDistance);
    }

    void DecorationActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto p = WorldPosition();
        switch (m_Kind)
        {
        case DecorationKind::Building:
            drawing.Building(p.x, p.y);
            break;
        case DecorationKind::Tree:
            drawing.Tree(p.x, p.y, Hash(int(p.x), int(p.y)));
            break;
        case DecorationKind::Crystal:
            drawing.Crystal(p.x, p.y, 60 + float(Hash(int(p.x), int(p.y)) % 35));
            break;
        case DecorationKind::Lamp:
            drawing.Lamp(p.x, p.y);
            break;
        case DecorationKind::Portal:
            drawing.Portal(p.x, p.y);
            break;
        case DecorationKind::Cafe:
            drawing.Cafe(p.x, p.y);
            break;
        case DecorationKind::Planter:
            drawing.Planter(p.x, p.y);
            break;
        case DecorationKind::Bench:
            drawing.Bench(p.x, p.y);
            break;
        }
    }

    QuestActor::QuestActor(const echo::QuestAnchor& anchor)
        : Actor("quest-" + std::to_string(static_cast<int>(anchor.target))),
          m_Anchor(anchor)
    {
        SetPosition(anchor.x, anchor.y);
        ActorInteraction interaction;
        interaction.kind = InteractionKind::Quest;
        interaction.target = static_cast<int>(anchor.target);
        interaction.radius = 2.2;
        interaction.label = anchor.name;
        SetInteraction(interaction);
    }

    void QuestActor::Update(double, const SceneContext& context)
    {
        const auto p = WorldPosition();
        SetContentVisible(Distance(context.state.x, context.state.y, p.x, p.y) < 18);
    }

    void QuestActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        auto anchor = m_Anchor;
        const auto p = WorldPosition();
        anchor.x = p.x;
        anchor.y = p.y;
        if (anchor.target == echo::QuestTarget::Sea)
        {
            drawing.Sea(p.x, p.y);
        }
        else
        {
            drawing.QuestObject(anchor);
        }
    }

    DiscoveryActor::DiscoveryActor(int cellX, int cellY)
        : Actor("record-" + std::to_string(cellX) + "_" + std::to_string(cellY)),
          m_CellX(cellX),
          m_CellY(cellY)
    {
        SetPosition(cellX * 8.0 + 2.5, cellY * 8.0 + 2.5);
        ActorInteraction interaction;
        interaction.kind = InteractionKind::Discovery;
        interaction.cellX = cellX;
        interaction.cellY = cellY;
        interaction.radius = 2.4;
        SetInteraction(interaction);
    }

    void DiscoveryActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto p = WorldPosition();
        drawing.DiscoveryMarker(m_CellX, m_CellY, p.x, p.y);
    }

    PlayerActor::PlayerActor()
        : Actor("player")
    {
    }

    void PlayerActor::Update(double, const SceneContext& context)
    {
        SetPosition(context.state.x, context.state.y);
    }

    void PlayerActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        SceneDrawing(context).Character(p.x, p.y, C(0xD78376), true);
    }

    AttackRangeActor::AttackRangeActor()
        : Actor("attack-range", ActorLayer::GroundEffect)
    {
        SetSortOrder(10);
    }

    void AttackRangeActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        SceneDrawing(context).AttackRange(p.x, p.y);
    }

    GuardActor::GuardActor()
        : Actor("guard")
    {
    }

    void GuardActor::Update(double, const SceneContext& context)
    {
        SetContentVisible(context.view.guarding);
    }

    void GuardActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto p = WorldPosition();
        const auto foot = drawing.Iso(p.x, p.y);
        drawing.Ring(foot.x, foot.y - 21, 25, 31, 2, C(0x96EACB, .7f).Emissive(.6f));
    }

    MonsterActor::MonsterActor(const echo::Monster& monster)
        : Actor("monster-" + std::to_string(monster.id))
    {
        Synchronize(monster);
        Spawn<TelegraphActor>(*this);
    }

    void MonsterActor::Synchronize(const echo::Monster& monster)
    {
        m_Monster = monster;
        SetPosition(monster.x, monster.y);
        SetContentVisible(monster.health > 0);
    }

    const echo::Monster& MonsterActor::Data() const
    {
        return m_Monster;
    }

    void MonsterActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        combat_visuals::DrawMonster(context.renderer,
                                    m_Monster,
                                    SceneDrawing(context).Iso(p.x, p.y),
                                    context.view.time,
                                    m_Monster.id == context.state.combat.targetId);
    }

    TelegraphActor::TelegraphActor(const MonsterActor& monster)
        : Actor("telegraph", ActorLayer::GroundEffect),
          m_Monster(monster)
    {
        SetSortOrder(30);
    }

    void TelegraphActor::Update(double, const SceneContext&)
    {
        SetContentVisible(m_Monster.Data().health > 0 && m_Monster.Data().telegraph > 0);
    }

    void TelegraphActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        combat_visuals::DrawTelegraph(context.renderer,
                                      m_Monster.Data(),
                                      SceneDrawing(context).Iso(p.x, p.y));
    }

    EchoActor::EchoActor(const echo::EchoLife& life)
        : Actor("echo-" + std::to_string(life.id))
    {
        Synchronize(life);
        ActorInteraction interaction;
        interaction.kind = InteractionKind::Echo;
        interaction.entityId = static_cast<uint64_t>(life.id);
        interaction.radius = 2.2;
        SetInteraction(interaction);
    }

    void EchoActor::Synchronize(const echo::EchoLife& life)
    {
        m_Life = life;
        SetPosition(life.x, life.y);
    }

    void EchoActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto position = WorldPosition();
        const auto p = drawing.Iso(position.x, position.y);
        const Color color = m_Life.protection >= m_Life.aggression ? C(0x86DDD0) : C(0xDAA1B0);
        drawing.Character(position.x, position.y, color, false, true, m_Life.id);
        drawing.Label(p.x - 27, p.y - 91, L"유실체 " + std::to_wstring(m_Life.id), 13, color);
        if (context.state.quests.Tracked().target == echo::QuestTarget::Echo)
        {
            context.renderer.Circle(p.x, p.y - 105, 7, C(0xF0D18B));
            drawing.Label(p.x - 2, p.y - 113, L"!", 12, C(0x273241), 700);
        }
        if (Distance(context.state.x, context.state.y, position.x, position.y) < 2)
        {
            drawing.Label(p.x - 25, p.y + 18, L"[E] 교감", 12, color);
        }
    }

    LootActor::LootActor(const echo::LootDrop& drop)
        : Actor("drop-" + std::to_string(drop.id))
    {
        Synchronize(drop);
    }

    void LootActor::Synchronize(const echo::LootDrop& drop)
    {
        m_Drop = drop;
        SetPosition(drop.x, drop.y);
    }

    void LootActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        combat_visuals::DrawDrop(context.renderer,
                                 m_Drop,
                                 SceneDrawing(context).Iso(p.x, p.y),
                                 context.view.time);
    }

    ProjectileActor::ProjectileActor(const echo::Projectile& projectile)
        : Actor("projectile-" + std::to_string(projectile.id), ActorLayer::Effect)
    {
        Synchronize(projectile);
    }

    void ProjectileActor::Synchronize(const echo::Projectile& projectile)
    {
        m_Projectile = projectile;
        SetPosition(projectile.x, projectile.y);
    }

    void ProjectileActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto p = WorldPosition();
        std::vector<Vec2> trail;
        trail.reserve(m_Projectile.trail.size() + 1);
        for (const auto& point : m_Projectile.trail)
        {
            trail.push_back(
                drawing.Iso(point.x + p.x - m_Projectile.x, point.y + p.y - m_Projectile.y));
        }
        trail.push_back(drawing.Iso(p.x, p.y));
        combat_visuals::DrawProjectile(context.renderer, m_Projectile, trail, context.view.time);
    }

    EnvironmentActor::EnvironmentActor(std::string name, EnvironmentKind kind, int index)
        : Actor(std::move(name),
                kind == EnvironmentKind::Backdrop
                    ? ActorLayer::Background
                    : (kind == EnvironmentKind::Particle ? ActorLayer::Atmosphere
                                                         : ActorLayer::GroundEffect)),
          m_Kind(kind),
          m_Index(index)
    {
        SetScreenSpace(kind == EnvironmentKind::Backdrop || kind == EnvironmentKind::Particle);
        if (kind == EnvironmentKind::Arena)
        {
            SetSortOrder(20);
        }
    }

    void EnvironmentActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto p = WorldPosition();
        switch (m_Kind)
        {
        case EnvironmentKind::Backdrop:
            drawing.Backdrop();
            break;
        case EnvironmentKind::Hub:
            drawing.Hub(p.x, p.y);
            break;
        case EnvironmentKind::Arena:
            drawing.Arena(p.x, p.y);
            break;
        case EnvironmentKind::Particle:
            drawing.AmbientParticle(m_Index);
            break;
        }
    }
} // namespace prototype
