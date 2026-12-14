#include "stdafx.h"
#include "WorldActors.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"
#include "LumiaScenery.h"

namespace prototype
{
    using namespace layout;

    ModelMotion::ModelMotion()
        : m_Facing(3 * Pi / 4)
    {
    }

    void ModelMotion::Update(double dt, ActorPosition position)
    {
        if (!m_Ready)
        {
            m_Previous = position;
            m_Ready = true;
        }
        if (dt <= 0)
        {
            return;
        }
        const double dx = position.x - m_Previous.x;
        const double dy = position.y - m_Previous.y;
        const bool moving = std::hypot(dx, dy) > .0001;
        if (moving)
        {
            m_Facing = std::atan2(dx, -dy);
        }
        m_Time = moving == m_Moving ? m_Time + dt : 0;
        m_Moving = moving;
        m_Previous = position;
    }

    double ModelMotion::Facing() const
    {
        return m_Facing;
    }

    double ModelMotion::Time() const
    {
        return m_Time;
    }

    const char* ModelMotion::Clip() const
    {
        return m_Moving ? "Run_InPlace" : "Idle";
    }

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
        if (kind == DecorationKind::Cafe)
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
        case DecorationKind::TaxiPad:
            if (!context.renderer.DrawFittedModel("world:CITY_air_taxi_pad",
                                                  drawing.Iso(p.x, p.y),
                                                  {1.7f, 1.7f, .16f}))
            {
                drawing.Ring(drawing.Iso(p.x, p.y).x,
                             drawing.Iso(p.x, p.y).y,
                             37,
                             19,
                             1,
                             C(0x9CDACD, .55f));
            }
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
        if (anchor.target == echo::QuestTarget::Grove)
        {
            AddLumiaGrove(*this);
        }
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

    ResidentActor::ResidentActor(const echo::Npc& npc)
        : Actor("resident-" + std::to_string(npc.id))
    {
        Synchronize(npc);
    }

    void ResidentActor::Synchronize(const echo::Npc& npc)
    {
        m_Npc = npc;
        SetPosition(npc.x, npc.y);
        ActorInteraction interaction;
        interaction.kind =
            npc.defeated || npc.hostile || npc.rivalId ? InteractionKind::None
                                                      : InteractionKind::Resident;
        interaction.entityId = npc.id;
        interaction.radius = echo::NpcWorld::InteractionRange;
        SetInteraction(interaction);
    }

    void ResidentActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto position = WorldPosition();
        const Vec2 foot = drawing.Iso(position.x, position.y);
        const unsigned colors[] = {0xE1AB70, 0x83D3AB, 0x91BDE8, 0xCC9DE4, 0xE7A0B3};
        const Color coat = C(colors[static_cast<unsigned>(m_Npc.job)]);
        const double distance = Distance(position.x, position.y, context.state.x, context.state.y);
        if (m_Npc.defeated)
        {
            drawing.Ring(foot.x, foot.y, 18, 8, 1.5f, Color(coat.r, coat.g, coat.b, .5f));
            context.renderer.Circle(foot.x, foot.y - 12, 4, coat.Emissive(.45f));
            if (distance < 6)
            {
                drawing.Label(foot.x - 38, foot.y - 41, L"기록 복구 중", 12, coat);
            }
            return;
        }

        auto& renderer = context.renderer;
        const auto* model = renderer.Models().Find("resident:" + std::to_string(m_Npc.id));
        if (!model)
        {
            constexpr const char* jobs[] = {"job:Merchant",
                                            "job:Salvager",
                                            "job:Surveyor",
                                            "job:Guard",
                                            "job:Restorer"};
            model = renderer.Models().Find(jobs[static_cast<unsigned>(m_Npc.job)]);
        }
        double facing = m_Motion.Facing();
        const bool fighting = m_Npc.hostile || m_Npc.rivalId;
        if (fighting)
        {
            const auto* rival = context.state.residents.Find(m_Npc.rivalId);
            const bool aiming = m_Npc.castProgress >= 0 || m_Npc.skillFlash > 0;
            const double targetX = aiming ? m_Npc.aimX : (rival ? rival->x : context.state.x);
            const double targetY = aiming ? m_Npc.aimY : (rival ? rival->y : context.state.y);
            if (std::hypot(targetX - position.x, targetY - position.y) > .001)
            {
                facing = std::atan2(targetX - position.x, position.y - targetY);
            }
            if (m_Npc.castProgress >= 0)
            {
                combat_visuals::DrawResidentTelegraph(
                    renderer, m_Npc, drawing.Iso(m_Npc.skillOriginX, m_Npc.skillOriginY),
                    drawing.Iso(m_Npc.aimX, m_Npc.aimY));
            }
        }
        const bool imported = renderer.DrawModel(
            model,
            foot,
            {{.86f, .86f, .86f}, facing, m_Motion.Clip(), m_Motion.Time()});
        if (!imported)
        {
            drawing.Character(position.x, position.y, coat, false);
        }
        if (!imported && m_Npc.job == echo::NpcJob::Merchant)
        {
            renderer.RoundedRect(foot.x + 12, foot.y - 19, 15, 12, 2, C(0x66514D));
            renderer.Rect(foot.x + 18, foot.y - 16, 3, 5, coat);
        }
        else if (!imported && m_Npc.job == echo::NpcJob::Guard)
        {
            drawing.Poly({{foot.x + 11, foot.y - 29},
                          {foot.x + 26, foot.y - 29},
                          {foot.x + 25, foot.y - 14},
                          {foot.x + 19, foot.y - 8},
                          {foot.x + 13, foot.y - 14}},
                         coat);
        }
        else if (!imported && m_Npc.job == echo::NpcJob::Surveyor)
        {
            renderer.Line({foot.x + 16, foot.y - 4}, {foot.x + 22, foot.y - 38}, 3, coat);
            renderer.Circle(foot.x + 22, foot.y - 39, 4, coat.Emissive(.6f));
        }
        else if (!imported && m_Npc.job == echo::NpcJob::Salvager)
        {
            renderer.RoundedRect(foot.x - 20, foot.y - 34, 10, 17, 3, C(0x356458));
            renderer.Circle(foot.x - 19, foot.y - 19, 3, coat.Emissive(.45f));
        }
        else if (!imported)
        {
            renderer.RoundedRect(foot.x + 11, foot.y - 29, 13, 16, 2, C(0x573E57));
            renderer.Rect(foot.x + 13, foot.y - 26, 9, 6, coat.Emissive(.45f));
        }
        if (fighting)
        {
            const Color combat = C(m_Npc.hostile ? 0xF3949B : 0xF7CE88).Emissive(.35f);
            drawing.Ring(foot.x, foot.y, 22, 9, 2, combat);
        }
        if (fighting || m_Npc.health < m_Npc.maxHealth)
        {
            const Color remaining = C(m_Npc.hostile ? 0xF3949B : (fighting ? 0xF7CE88 : 0x9ED9BF));
            renderer.Rect(foot.x - 26, foot.y - 65, 52, 4, C(0x442630));
            renderer.Rect(foot.x - 26, foot.y - 65, 52 * m_Npc.health / m_Npc.maxHealth, 4,
                          remaining);
        }
        const std::wstring name =
            std::wstring(m_Npc.name) + L" · " + echo::NpcWorld::JobName(m_Npc.job);
        drawing.Label(foot.x - float(name.size()) * 6, foot.y - 88, name, 13, coat, 600);
        if (distance < 7 || ((fighting || m_Npc.catchingBreath) && distance < 13))
        {
            drawing.Label(foot.x - 54, foot.y + 13, echo::NpcWorld::Activity(m_Npc), 12, coat);
            if (!m_Npc.moving && !fighting && !m_Npc.catchingBreath)
            {
                renderer.Rect(foot.x - 18, foot.y + 29, 36, 2, C(0x263847));
                renderer.Rect(foot.x - 18, foot.y + 29, 36 * m_Npc.workProgress, 2, coat);
            }
        }
        if (!m_Npc.hostile && !m_Npc.rivalId && distance < echo::NpcWorld::InteractionRange)
        {
            const bool safe =
                std::hypot(position.x, position.y) < echo::ResonanceHubRadius
                || std::hypot(context.state.x, context.state.y) < echo::ResonanceHubRadius;
            std::wstring hint = m_Npc.job == echo::NpcJob::Merchant ? L"[E] 거래" : L"[E] 대화";
            if (!safe && !context.state.residents.Enemy())
            {
                hint += L"   [X] 교전";
            }
            drawing.Label(foot.x - 54, foot.y + 34, hint, 12, C(0xE4DED0));
        }
    }

    void ResidentActor::Update(double dt, const SceneContext&)
    {
        m_Motion.Update(dt, WorldPosition());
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

    void PlayerActor::Update(double dt, const SceneContext& context)
    {
        SetPosition(context.state.x, context.state.y);
        m_Motion.Update(dt, WorldPosition());
    }

    void PlayerActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        SceneDrawing drawing(context);
        const auto foot = drawing.Iso(p.x, p.y);
        const auto* model = context.renderer.Models().Find("player:default");
        if (model)
        {
            drawing.Ellipse(foot.x, foot.y + 3, 15, 6, C(0x020A14, .5f));
            drawing.Ring(foot.x, foot.y + 3, 19, 8, 2, C(0x83F3DE, .7f).Emissive(.65f));
            context.renderer.DrawModel(
                model,
                foot,
                {{.86f, .86f, .86f}, m_Motion.Facing(), m_Motion.Clip(), m_Motion.Time()});
        }
        else
        {
            drawing.Character(p.x, p.y, C(0xD78376), true);
        }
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

    void MonsterActor::Update(double dt, const SceneContext&)
    {
        m_Motion.Update(dt, WorldPosition());
    }

    void MonsterActor::Draw(RenderContext& context) const
    {
        const auto p = WorldPosition();
        combat_visuals::DrawMonster(context.renderer,
                                    m_Monster,
                                    SceneDrawing(context).Iso(p.x, p.y),
                                    context.view.time,
                                    m_Monster.id == context.state.combat.targetId,
                                    m_Motion.Facing(),
                                    m_Motion.Clip(),
                                    m_Motion.Time());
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

    BossPulseEffectsActor::BossPulseEffectsActor()
        : Actor("boss-pulse-effects", ActorLayer::Effect)
    {
    }

    void BossPulseEffectsActor::Update(double, const SceneContext& context)
    {
        SetContentVisible(!context.state.combat.bossPulses.empty());
    }

    void BossPulseEffectsActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        for (const auto& pulse : context.state.combat.bossPulses)
        {
            const Vec2 foot = drawing.Iso(pulse.x, pulse.y);
            if (foot.x >= -225 && foot.x <= 1665 && foot.y >= -120 && foot.y <= 1040)
            {
                combat_visuals::DrawBossPulse(context.renderer, pulse, foot);
            }
        }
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
        if (!context.renderer.DrawModel(
                context.renderer.Models().Find("archetype:EchoLife"),
                p,
                {{.83f, .83f, .83f}, 3 * Pi / 4, "Idle", context.view.time + m_Life.id, .67f}))
        {
            drawing.Character(position.x, position.y, color, false, true, m_Life.id);
        }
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

    ResidentSkillEffectsActor::ResidentSkillEffectsActor()
        : Actor("resident-skill-effects", ActorLayer::Effect)
    {
    }

    void ResidentSkillEffectsActor::Update(double, const SceneContext& context)
    {
        SetContentVisible(!context.state.residents.SkillEffects().empty());
    }

    void ResidentSkillEffectsActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        const auto& world = context.state.residents;
        for (const auto& effect : world.SkillEffects())
        {
            const double age = world.WorldTime() - effect.started;
            const auto origin = drawing.Iso(effect.origin.x, effect.origin.y);
            const auto destination = drawing.Iso(effect.destination.x, effect.destination.y);
            // Keep a margin for particles spreading beyond either end of the effect.
            if (std::max(origin.x, destination.x) < -175
                || std::min(origin.x, destination.x) > 1615
                || std::max(origin.y, destination.y) < -140
                || std::min(origin.y, destination.y) > 1040)
            {
                continue;
            }
            const auto impact = effect.impact ? drawing.Iso(effect.impact->x, effect.impact->y)
                                              : destination;
            combat_visuals::DrawResidentEffect(
                context.renderer, effect, origin, destination, impact,
                static_cast<float>(age / echo::NpcSkillEffect::Duration));
        }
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
            SetSortOrder(-5);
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
            drawing.Arena(p.x, p.y, m_Index);
            break;
        case EnvironmentKind::Particle:
            drawing.AmbientParticle(m_Index);
            break;
        }
    }
} // namespace prototype
