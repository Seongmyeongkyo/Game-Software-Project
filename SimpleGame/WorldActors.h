#pragma once

#include "Actor.h"
#include "SceneContext.h"

namespace prototype
{
    class ModelMotion
    {
    public:
        ModelMotion();
        void Update(double dt, ActorPosition position);
        double Facing() const;
        double Time() const;
        const char* Clip() const;

    private:
        ActorPosition m_Previous;
        double m_Time = 0;
        double m_Facing;
        bool m_Moving = false;
        bool m_Ready = false;
    };

    class TerrainTileActor : public Actor
    {
    public:
        TerrainTileActor(int realm, int cellX, int cellY);
        void Draw(RenderContext& context) const override;

    private:
        unsigned m_MeshFlags = 0;
    };

    enum class DecorationKind
    {
        TaxiPad,
        Lamp,
        Portal,
        Cafe,
        Planter,
        Bench
    };

    class DecorationActor : public Actor
    {
    public:
        DecorationActor(std::string name, DecorationKind kind);
        void SetDrawDistance(double distance);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        DecorationKind m_Kind;
        double m_DrawDistance = 0;
    };

    class QuestActor : public Actor
    {
    public:
        explicit QuestActor(const echo::QuestAnchor& anchor);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        echo::QuestAnchor m_Anchor;
    };

    class ResidentActor : public Actor
    {
    public:
        explicit ResidentActor(const echo::Npc& npc);
        void Synchronize(const echo::Npc& npc);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        echo::Npc m_Npc;
        ModelMotion m_Motion;
    };

    class DiscoveryActor : public Actor
    {
    public:
        DiscoveryActor(int cellX, int cellY);
        void Draw(RenderContext& context) const override;

    private:
        int m_CellX;
        int m_CellY;
    };

    class PlayerActor : public Actor
    {
    public:
        PlayerActor();
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        ModelMotion m_Motion;
    };

    class AttackRangeActor : public Actor
    {
    public:
        AttackRangeActor();
        void Draw(RenderContext& context) const override;
    };

    class GuardActor : public Actor
    {
    public:
        GuardActor();
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;
    };

    class MonsterActor : public Actor
    {
    public:
        explicit MonsterActor(const echo::Monster& monster);
        void Synchronize(const echo::Monster& monster);
        const echo::Monster& Data() const;
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        echo::Monster m_Monster;
        ModelMotion m_Motion;
    };

    class TelegraphActor : public Actor
    {
    public:
        explicit TelegraphActor(const MonsterActor& monster);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        const MonsterActor& m_Monster;
    };

    class BossPulseEffectsActor : public Actor
    {
    public:
        BossPulseEffectsActor();
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;
    };

    class EchoActor : public Actor
    {
    public:
        explicit EchoActor(const echo::EchoLife& life);
        void Synchronize(const echo::EchoLife& life);
        void Draw(RenderContext& context) const override;

    private:
        echo::EchoLife m_Life;
    };

    class LootActor : public Actor
    {
    public:
        explicit LootActor(const echo::LootDrop& drop);
        void Synchronize(const echo::LootDrop& drop);
        void Draw(RenderContext& context) const override;

    private:
        echo::LootDrop m_Drop;
    };

    class ProjectileActor : public Actor
    {
    public:
        explicit ProjectileActor(const echo::Projectile& projectile);
        void Synchronize(const echo::Projectile& projectile);
        void Draw(RenderContext& context) const override;

    private:
        echo::Projectile m_Projectile;
    };

    class ResidentSkillEffectsActor : public Actor
    {
    public:
        ResidentSkillEffectsActor();
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;
    };

    enum class EnvironmentKind
    {
        Backdrop,
        Hub,
        Arena,
        Particle
    };

    class EnvironmentActor : public Actor
    {
    public:
        EnvironmentActor(std::string name, EnvironmentKind kind, int index = 0);
        void Draw(RenderContext& context) const override;

    private:
        EnvironmentKind m_Kind;
        int m_Index;
    };
} // namespace prototype
