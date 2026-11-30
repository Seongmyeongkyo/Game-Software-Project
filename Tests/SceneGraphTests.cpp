// Headless regression executable. Link against the game's Release/x64 objects
// except SimpleGame.obj; no window, GL context, or player save is opened.
#include "Actor.h"
#include "SceneGraph.h"
#include "SceneContext.h"
#include "LevelManager.h"
#include "WorldActors.h"
#include "ActorCollection.h"
#include "WorldLayout.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

using namespace prototype;

namespace
{
    int checks = 0;

    void Check(bool condition, const char* message)
    {
        ++checks;
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename Callback> void Throws(Callback callback, const char* message)
    {
        bool rejected = false;
        try
        {
            callback();
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        Check(rejected, message);
    }

    std::string QuestData(const echo::QuestState& quests)
    {
        std::ostringstream output;
        quests.Write(output);
        return output.str();
    }

    struct LifetimeActor : Actor
    {
        LifetimeActor(std::string name, int& updates, int& destroyed)
            : Actor(std::move(name)),
              updates(updates),
              destroyed(destroyed)
        {
        }

        ~LifetimeActor() override
        {
            ++destroyed;
        }

        void Update(double, const SceneContext&) override
        {
            ++updates;
        }

        int& updates;
        int& destroyed;
    };

    struct DestroyingActor : LifetimeActor
    {
        using LifetimeActor::LifetimeActor;

        void Update(double dt, const SceneContext& context) override
        {
            LifetimeActor::Update(dt, context);
            Destroy();
        }
    };

    void GraphBehavior(const SceneContext& context)
    {
        SceneGraph graph;
        auto& parent = graph.Root().Spawn<Actor>("parent");
        parent.SetPosition(4, -2, 12);
        auto& child = parent.Spawn<Actor>("child");
        child.SetPosition(3, 5, 7);
        auto& nested = child.Spawn<Actor>("nested");
        nested.SetPosition(-2, 1, 3);
        auto p = nested.WorldPosition();
        Check(p.x == 5 && p.y == 4 && p.z == 22, "Nested translation/height inheritance");
        Check(graph.Find("parent/child/nested") == &nested, "Path lookup");
        Check(graph.Find("/parent/child") == &child, "Absolute path lookup");
        Check(!graph.Find("parent/missing"), "Missing path");
        child.SetCollider(.5, .75, .1);
        Check(graph.IsBlocked(7, 3), "Collider follows parent");
        Check(!graph.IsBlocked(7.7, 3), "Collider extents");
        ActorInteraction interaction;
        interaction.kind = InteractionKind::Quest;
        interaction.radius = 2.2;
        child.SetInteraction(interaction);
        Check(graph.Interactions(7, 3).size() == 1, "Interaction follows composed position");
        parent.SetPosition(14, -2, 12);
        Check(!graph.IsBlocked(7, 3) && graph.IsBlocked(17, 3), "Moved collider is authoritative");
        Check(graph.Interactions(7, 3).empty(), "Old interaction position removed");
        parent.SetVisible(false);
        Check(!child.IsVisible() && child.IsEnabled(), "Visibility independent of simulation");
        Check(graph.Interactions(17, 3).empty(), "Hidden hierarchy cannot interact");
        Check(graph.IsBlocked(17, 3), "Hidden collider retains physics");
        parent.SetVisible(true);
        parent.SetEnabled(false);
        Check(!nested.IsEnabled() && !graph.IsBlocked(17, 3), "Disabled parent suppresses subtree");
        parent.SetEnabled(true);
        auto detached = parent.DetachChild("child");
        Check(detached && !detached->Parent(), "Detach transfers ownership");
        Check(detached->WorldPosition().x == 3, "Detached transform is local");
        graph.Root().AddChild(std::move(detached));
        Check(graph.Find("child/nested") == &nested, "Reparent preserves identity");
        Throws(
            [&]
            {
                graph.Root().Spawn<Actor>("child");
            },
            "Duplicate sibling IDs rejected");
        parent.Spawn<Actor>("child");
        Check(graph.Find("parent/child") != graph.Find("child"), "Names scoped by parent");
        Throws(
            [&]
            {
                child.SetPosition(std::numeric_limits<double>::infinity(), 0);
            },
            "Invalid transform rejected");
        Throws(
            [&]
            {
                child.SetCollider(-1, 1);
            },
            "Invalid collider rejected");
        Throws(
            [&]
            {
                graph.Update(-1, context);
            },
            "Invalid update delta rejected");

        auto& near = graph.Root().Spawn<Actor>("near");
        auto& far = graph.Root().Spawn<Actor>("far");
        near.SetPosition(2, 2);
        far.SetPosition(-2, -2);
        auto& ground = graph.Root().Spawn<Actor>("ground", ActorLayer::Ground);
        ground.SetPosition(100, 100);
        auto order = graph.DrawOrder();
        auto at = [&](const Actor* actor)
        {
            return std::find(order.begin(), order.end(), actor);
        };
        Check(at(&ground) < at(&far) && at(&far) < at(&near), "Render layers then world depth");
        far.SetSortOrder(20);
        order = graph.DrawOrder();
        Check(at(&near) < at(&far), "Explicit sorting override");
        parent.SetScreenSpace(true);
        Check(graph.Find("parent/child")->IsScreenSpace(), "Screen coordinate space inherited");

        int updated = 0, destroyed = 0;
        auto& lifetime = graph.Root().Spawn<LifetimeActor>("lifetime", updated, destroyed);
        lifetime.Spawn<LifetimeActor>("descendant", updated, destroyed);
        graph.Update(.016, context);
        Check(updated == 2, "Hierarchical update");
        lifetime.SetEnabled(false);
        graph.Update(.016, context);
        Check(updated == 2, "Disabled subtree does not tick");
        lifetime.Destroy();
        graph.Update(.016, context);
        Check(destroyed == 2 && !graph.Find("lifetime"), "Parent removal destroys descendants");
        graph.Root().Spawn<DestroyingActor>("self-destroy", updated, destroyed);
        graph.Update(.016, context);
        auto& replacement = graph.Root().Spawn<Actor>("replace");
        replacement.Destroy();
        Actor* replacementPointer = &graph.Root().Spawn<Actor>("replace");
        graph.Update(0, context);
        Check(graph.Find("replace") == replacementPointer,
              "Pending removal preserves replacement name index");
        Check(!graph.Find("self-destroy") && destroyed == 3,
              "Deferred self destruction during tick");
    }

    void LevelBehavior(echo::GameState& state, View& view)
    {
        LevelManager levels;
        const std::string before = QuestData(state.quests);
        levels.Update(.016, state, view);
        auto& city = levels.Get(0).Graph();
        auto& lumia = levels.Get(1).Graph();
        Check(city.Root().IsEnabled() && !lumia.Root().IsEnabled(), "Only active level enabled");
        Check(city.Find("landmarks/cafe") && !lumia.Find("landmarks/cafe"),
              "City placement isolated");
        Check(lumia.Find("landmarks/boss-arena") && !city.Find("landmarks/boss-arena"),
              "Lumia placement isolated");
        Check(city.Find("characters/player") && lumia.Find("characters/player/attack-range"),
              "Player and attached range actor");
        Check(!city.Find("characters/player/attack-range"), "Combat range absent from city");
        Check(city.Find("terrain")->Children().size() == 961, "Bounded streamed tile window");
        const Actor* tile = city.Find("terrain/cell-0_0/tile");
        const Actor* cafe = city.Find("landmarks/cafe");
        levels.Update(.016, state, view);
        Check(city.Find("terrain/cell-0_0/tile") == tile, "Unchanged terrain reused");
        view.cameraX = 1.1;
        levels.Update(.016, state, view);
        Check(city.Find("terrain/cell-0_0/tile") == tile,
              "Overlapping terrain reused across tile boundary");
        Check(!city.Find("terrain/cell--15_0"), "Terrain outside window unloaded");
        Check(city.Find("terrain")->Children().size() == 961, "Window size stable after streaming");
        Check(levels.IsBlocked(2, -3, 0), "Authored cafe collider");
        Check(levels.IsBlocked(8, 8, 0), "Generated building collider before rendering");
        Check(!levels.IsBlocked(6, 8, 0), "Road remains walkable");
        Check(levels.IsBlocked(800, 800, 0), "Collision queries outside streamed camera region");
        levels.Update(0, state, view);
        Check(city.Find("terrain")->Children().size() == 961,
              "Temporary collision cells reclaimed");
        Check(levels.IsBlocked(std::numeric_limits<double>::quiet_NaN(), 0, 0),
              "Invalid collision query blocked");
        city.Find("terrain/cell-8_8")->Destroy();
        levels.Update(0, state, view);
        Check(levels.IsBlocked(8, 8, 0),
              "Collision rebuild safely handles graph-owned cell destruction");
        auto* mutableCafe = city.Find("landmarks/cafe");
        mutableCafe->SetPosition(22, -3);
        Check(!levels.IsBlocked(2, -3, 0) && levels.IsBlocked(22, -3, 0),
              "Actor edit controls authored collision");
        mutableCafe->SetPosition(2, -3);
        auto* landmarks = city.Find("landmarks");
        landmarks->SetPosition(10, 5);
        state.x = 11;
        state.y = 3.7;
        auto hits = levels.Interactions(state, view);
        Check(std::any_of(hits.begin(),
                          hits.end(),
                          [](const InteractionHit& hit)
                          {
                              return hit.interaction.kind == InteractionKind::Quest
                                     && hit.interaction.target
                                            == static_cast<int>(echo::QuestTarget::Sea)
                                     && hit.distance < .001;
                          }),
              "Parent translation updates NPC interaction");
        landmarks->SetPosition(0, 0);
        state.realm = 1;
        state.x = state.y = 0;
        view.cameraX = view.cameraY = 0;
        levels.Update(.016, state, view);
        Check(!city.Root().IsEnabled() && lumia.Root().IsEnabled(),
              "Realm switch deactivates previous graph");
        Check(!levels.IsBlocked(2, -3, 1), "City collision absent in Lumia");
        Check(lumia.Find("atmosphere")->Children().size() == 65,
              "Ambient particles individually owned actors");
        Check(lumia.Find("ui/dialogue") && lumia.Find("ui/quests"),
              "UI and cinematic hosts are actors");
        Check(!lumia.Find("ui/dialogue")->IsVisible(), "Dialogue visibility follows view");
        view.dialogue.BeginCinematic(narrative::StoryMoment::BossResolved);
        view.dialogueOpen = true;
        levels.Update(0, state, view);
        Check(lumia.Find("ui/dialogue")->IsVisible() && !lumia.Find("ui/hud")->IsVisible(),
              "Cinematic replaces HUD");
        view.dialogueOpen = false;
        view.questsOpen = true;
        levels.Update(0, state, view);
        Check(lumia.Find("ui/quests")->IsVisible() && !lumia.Find("ui/quest-tracker")->IsVisible(),
              "Quest panel state");
        view.questsOpen = false;
        state.realm = 0;
        levels.Update(0, state, view);
        Check(city.Find("landmarks/cafe") == cafe,
              "Level switch preserves authored actor identity");
        Check(before == QuestData(state.quests),
              "Scene synchronization cannot change quest progress");
        for (int step = 0; step < 20; ++step)
        {
            state.x = view.cameraX = step * 31;
            state.y = view.cameraY = -step * 19;
            levels.Update(.016, state, view);
            Check(city.Find("terrain")->Children().size() == 961,
                  "Long traversal has bounded actor count");
        }
    }

    void EntityBehavior(echo::GameState& state, View& view)
    {
        state.realm = 1;
        state.x = state.y = view.cameraX = view.cameraY = 0;
        LevelManager levels;
        echo::Monster first;
        first.id = 101;
        first.health = first.maxHealth = 32;
        first.x = 3;
        first.y = 1;
        echo::Monster second = first;
        second.id = 202;
        second.x = 4;
        second.telegraph = 1;
        state.combat.monsters = {first, second};
        echo::LootDrop drop;
        drop.id = 7;
        drop.x = 1;
        drop.amount = 4;
        state.combat.drops = {drop};
        echo::EchoLife life;
        life.id = 1;
        life.x = -1;
        life.protection = .5f;
        life.curiosity = .5f;
        state.echoes = {life};
        echo::Projectile projectile;
        projectile.id = 91;
        projectile.x = 1;
        projectile.targetId = 202;
        state.combat.projectiles = {projectile};
        levels.Update(0, state, view);
        auto& graph = levels.Get(1).Graph();
        const Actor* survivor = graph.Find("monsters/monster-202");
        const Actor* projectileActor = graph.Find("projectiles/projectile-91");
        Check(survivor && projectileActor, "Combat entities instantiated by stable IDs");
        Check(graph.Find("monsters/monster-202/telegraph")->IsVisible(),
              "Telegraph child follows model");
        Check(graph.Find("monsters/monster-202/telegraph")->WorldPosition().x == 4,
              "Telegraph transform inherits monster");
        Check(graph.Find("drops/drop-7") && graph.Find("echoes/echo-1"), "Loot and echo actors");
        state.combat.monsters.erase(state.combat.monsters.begin());
        state.combat.monsters.reserve(1000);
        state.combat.monsters.front().x = 5;
        state.combat.projectiles.front().x = 2;
        levels.Update(0, state, view);
        Check(!graph.Find("monsters/monster-101"), "Removed monster actor pruned");
        Check(graph.Find("monsters/monster-202") == survivor && survivor->WorldPosition().x == 5,
              "Vector erase/reallocation preserves survivor identity and binding");
        Check(graph.Find("projectiles/projectile-91") == projectileActor
                  && projectileActor->WorldPosition().x == 2,
              "Projectile instance reused as it travels");
        graph.Find("monsters/monster-202")->SetVisible(false);
        levels.Update(0, state, view);
        Check(!survivor->IsVisible(), "Manual actor visibility survives model synchronization");
        state.combat.monsters.front().health = 0;
        state.combat.drops.clear();
        state.combat.projectiles.clear();
        state.echoes.clear();
        levels.Update(0, state, view);
        Check(!graph.Find("monsters/monster-202") && !graph.Find("drops/drop-7")
                  && !graph.Find("echoes/echo-1") && !graph.Find("projectiles/projectile-91"),
              "Killed/collected/expired entities removed without stale vector pointers");

        echo::CombatWorld combat;
        first.id = 77;
        first.x = 1;
        first.y = 0;
        first.health = first.maxHealth = 10;
        first.homeX = 1;
        first.homeY = 0;
        combat.monsters = {first};
        combat.Update(.05, 0, 0, false);
        Check(!combat.projectiles.empty() && combat.projectiles.front().id > 0,
              "First automatic shot has a stable ID");
        const auto firstShotId = combat.projectiles.front().id;
        combat.shotCooldown = 0;
        combat.Update(.01, 0, 0, false);
        Check(combat.projectiles.size() == 2 && combat.projectiles.back().id != firstShotId,
              "Concurrent projectiles have distinct IDs");
        for (int frame = 0; frame < 30; ++frame)
        {
            combat.Update(.05, 0, 0, false);
        }
        Check(combat.growth.kills >= 1, "Automatic attack still defeats enemies");
        Check(combat.growth.fragments > 0 && combat.growth.xp > 0,
              "Drop pickup and XP still connected");
        const auto originalDamage = combat.Stats().damage;
        combat.growth.fragments += 100;
        Check(combat.Upgrade(1) && combat.Stats().damage > originalDamage,
              "Growth upgrade preserved");
        const auto monsterCount = combat.monsters.size();
        combat.EnsureNearbyZones(0, 0);
        Check(combat.monsters.size() == monsterCount, "World reentry does not duplicate monsters");
        Check(std::all_of(combat.projectiles.begin(),
                          combat.projectiles.end(),
                          [](const echo::Projectile& shot)
                          {
                              return shot.id > 0;
                          }),
              "Generated projectile IDs valid");
    }
} // namespace

int main()
{
    try
    {
        echo::GameState state(false);
        View view;
        GraphBehavior(SceneContext{state, view});
        LevelBehavior(state, view);
        EntityBehavior(state, view);
        echo::QuestState restored;
        std::istringstream serialized(QuestData(state.quests));
        Check(restored.Read(serialized), "Existing quest serialization readable");
        Check(QuestData(restored) == QuestData(state.quests), "Quest serialization unchanged");
        std::cout << "PASS: " << checks
                  << " actor/level regression checks; no game window or player save accessed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
}
