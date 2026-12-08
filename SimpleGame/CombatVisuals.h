#pragma once

#include "Renderer.h"
#include "Combat.h"

namespace echo
{
    struct Npc;
    struct NpcSkillEffect;
}

namespace combat_visuals
{
    void DrawMonster(Renderer& renderer,
                     const echo::Monster& monster,
                     Vec2 foot,
                     double time,
                     bool targeted,
                     double yaw,
                     std::string_view clip,
                     double animationTime);

    void DrawProjectile(Renderer& renderer,
                        const echo::Projectile& projectile,
                        const std::vector<Vec2>& projectedTrail,
                        double time);

    void DrawDrop(Renderer& renderer, const echo::LootDrop& drop, Vec2 foot, double time);

    void DrawTelegraph(Renderer& renderer, const echo::Monster& monster, Vec2 foot);
    void DrawBossPulse(Renderer& renderer, const echo::BossPulse& pulse, Vec2 foot);
    void DrawResidentTelegraph(Renderer& renderer, const echo::Npc& npc, Vec2 origin, Vec2 aim);
    void DrawResidentEffect(Renderer& renderer, const echo::NpcSkillEffect& effect,
                            Vec2 origin, Vec2 destination, Vec2 impact, float progress);

    void DrawHud(Renderer& renderer, const echo::CombatWorld& combat);
} // namespace combat_visuals
