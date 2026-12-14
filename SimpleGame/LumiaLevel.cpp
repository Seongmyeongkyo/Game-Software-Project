#include "stdafx.h"
#include "LumiaLevel.h"
#include "LumiaScenery.h"
#include "WorldActors.h"
#include "ActorCollection.h"
#include "WorldLayout.h"

namespace prototype
{
    LumiaLevel::LumiaLevel()
        : Level(1)
    {
        PlaceQuestActors();
        Group("landmarks")
            .Spawn<EnvironmentActor>("boss-arena", EnvironmentKind::Arena, echo::LastTransmitterKind)
            .SetPosition(echo::BossHomeOffsetX, echo::BossHomeOffsetY);
        Actor* player = Group("characters").FindChild("player");
        Group("characters").Spawn<Actor>("residents");
        player->Spawn<AttackRangeActor>();
        player->Spawn<GuardActor>();
        Graph().Root().Spawn<ResidentSkillEffectsActor>();
        Graph().Root().Spawn<BossPulseEffectsActor>();
        for (int index = 0; index < 65; ++index)
        {
            Group("atmosphere")
                .Spawn<EnvironmentActor>("particle-" + std::to_string(index),
                                         EnvironmentKind::Particle,
                                         index);
        }
    }

    void LumiaLevel::PopulateCell(Actor& cell, int x, int y)
    {
        if (layout::Mod(x, echo::CombatZoneSize) == 6 && layout::Mod(y, echo::CombatZoneSize) == 6)
        {
            const int zoneX = (x - 6) / echo::CombatZoneSize;
            const int zoneY = (y - 6) / echo::CombatZoneSize;
            const auto arena = echo::CombatWorld::BossEncounterForZone(zoneX, zoneY);
            if (arena && arena->kind != echo::LastTransmitterKind)
            {
                cell.Spawn<EnvironmentActor>("regional-boss-arena", EnvironmentKind::Arena, arena->kind);
            }
        }
        PopulateLumiaScenery(cell, x, y);
    }

    void LumiaLevel::SynchronizeEntities(const echo::GameState& state)
    {
        ActorCollection residents(*Group("characters").FindChild("residents"));
        for (const auto& npc : state.residents.Nearby())
        {
            if (layout::Distance(state.x, state.y, npc.x, npc.y) < 18)
            {
                residents.Touch<ResidentActor>("resident-" + std::to_string(npc.id), npc)
                    .Synchronize(npc);
            }
        }
        ActorCollection monsters(Group("monsters"));
        for (const auto& monster : state.combat.monsters)
        {
            if (monster.health > 0 && layout::Distance(state.x, state.y, monster.x, monster.y) < 18)
            {
                monsters.Touch<MonsterActor>("monster-" + std::to_string(monster.id), monster)
                    .Synchronize(monster);
            }
        }
        ActorCollection drops(Group("drops"));
        for (const auto& drop : state.combat.drops)
        {
            if (layout::Distance(state.x, state.y, drop.x, drop.y) < 18)
            {
                drops.Touch<LootActor>("drop-" + std::to_string(drop.id), drop).Synchronize(drop);
            }
        }
        ActorCollection echoes(Group("echoes"));
        for (const auto& life : state.echoes)
        {
            if (layout::Distance(state.x, state.y, life.x, life.y) < 16)
            {
                echoes.Touch<EchoActor>("echo-" + std::to_string(life.id), life).Synchronize(life);
            }
        }
        ActorCollection projectiles(Group("projectiles"));
        for (const auto& projectile : state.combat.projectiles)
        {
            projectiles
                .Touch<ProjectileActor>("projectile-" + std::to_string(projectile.id), projectile)
                .Synchronize(projectile);
        }
    }
} // namespace prototype
