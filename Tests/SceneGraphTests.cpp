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

    void MainQuestReplayBehavior()
    {
        using echo::QuestTarget;
        echo::QuestMetrics metrics;
        metrics.today = 20261208;
        echo::QuestReward reward;
        const auto finishFirstChapter = [&](echo::QuestState& quests, int choice)
        {
            metrics.realm = 0;
            quests.Update(metrics, reward);
            Check(quests.Complete(QuestTarget::Mion, -1, reward), "First main scene with Mion");
            Check(quests.Complete(QuestTarget::Sea, choice, reward), "Main choice with Sea");
            metrics.realm = 1;
            quests.Update(metrics, reward);
            Check(quests.Complete(QuestTarget::Signal, -1, reward), "First main chapter ends");
        };

        echo::QuestState partial;
        Check(!partial.CanRestartMain(), "Initial main chapter does not need a restart");
        metrics.realm = 0;
        partial.Update(metrics, reward);
        Check(partial.Complete(QuestTarget::Mion, -1, reward), "Partial main progress");
        partial.RestartMain();
        finishFirstChapter(partial, 0);
        Check(reward.xp == 25 && reward.fragments == 4,
              "A chapter first completed after a reset still awards its reward");

        std::istringstream legacy("QUESTS 1\n"
                                  "16 0 1 0 1\n"
                                  "3 3 2 20 2\n"
                                  "20261208 1 5 1 1 1 0\n"
                                  "1 1 5 1 2 1\n"
                                  "QUEST_END\n");
        echo::QuestState completed;
        Check(completed.Read(legacy) && completed.EpisodeFinished() && completed.LinksDisabled(),
              "Completed legacy quest data opens before a restart");
        completed.RestartMain();
        Check(completed.Tracked().target == QuestTarget::Mion && !completed.LinksDisabled()
                  && !completed.EpisodeFinished(),
              "Restart returns to Mion and clears main story flags");

        echo::QuestState restored;
        std::istringstream restarted(QuestData(completed));
        Check(restored.Read(restarted) && restored.Tracked().target == QuestTarget::Mion
                  && !restored.CanRestartMain(),
              "Restart with preserved side quests and chapter rewards survives reload");
        Check(restored.Entries(1)[2].progress == 2 && restored.GroveDecorated(),
              "In-progress and completed side quests survive main restart");
        Check(!restored.ClaimDaily(0, reward) && restored.Entries(2)[2].claimable,
              "Daily progress and claimed flags survive main restart");

        metrics.kills = 5;
        metrics.bosses = 1;
        metrics.discoveries = 2;
        metrics.deaths = 1;
        metrics.realm = 0;
        restored.Update(metrics, reward);
        Check(restored.Complete(QuestTarget::Ihyeon, -1, reward) && reward.xp == 50,
              "An unlocked side quest can finish during the main replay");
        finishFirstChapter(restored, 1);
        const auto replayed = restored.Entries(0).front();
        Check(replayed.complete && replayed.rewardClaimed
                  && replayed.detail.find(L"세아의 마음") != std::wstring::npos,
              "Replaying a chapter records the newly chosen dialogue option");
        Check(reward.xp == 0 && reward.fragments == 0 && reward.cores == 0,
              "Previously rewarded chapters give no duplicate rewards after reload");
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

    void ResidentBehavior()
    {
        echo::GameState state(false);
        View view;
        LevelManager levels;
        state.realm = 1;
        state.Update(0, 0, 0, false);
        auto& residents = state.residents;
        for (unsigned job = 0; job < 5; ++job)
        {
            const auto* npc = residents.Find(job + 1);
            Check(npc && static_cast<unsigned>(npc->job) == job, "Starter job roster");
        }
        const auto beginning = *residents.Find(2);
        residents.Update(14, true, 0, 0);
        const auto moved = *residents.Find(2);
        Check(moved.station != beginning.station
                  && (moved.x != beginning.x || moved.y != beginning.y),
              "Salvager physically moves to the next duty");
        const auto time = residents.WorldTime();
        state.realm = 0;
        state.Update(60, 0, 0, false);
        Check(residents.Nearby().empty() && residents.WorldTime() == time + 60,
              "World time advances in reality without active NPC actors");
        state.realm = 1;
        state.Update(0, 0, 0, false);
        Check(residents.Find(2)->completedRoutes > beginning.completedRoutes,
              "Offscreen duties catch up on return");

        residents.Update(0, true, 360, 36);
        Check(!residents.Find(1) && residents.Nearby().size() == 18,
              "Remote survey has a bounded roster");
        const auto regional = residents.Nearby().front();
        residents.Update(0, true, 720, 72);
        residents.Update(0, true, 360, 36);
        Check(residents.Find(regional.id) && residents.Find(regional.id)->x == regional.x,
              "Regional actor identity and schedule remain stable");

        residents.Update(0, true, 0, 0);
        auto merchant = *residents.Find(1);
        state.x = merchant.x;
        state.y = merchant.y;
        levels.Update(0, state, view);
        const auto hits = levels.Interactions(state, view);
        Check(std::any_of(hits.begin(),
                          hits.end(),
                          [](const InteractionHit& hit)
                          {
                              return hit.interaction.kind == InteractionKind::Resident
                                     && hit.interaction.entityId == 1 && hit.distance < .01;
                          }),
              "Graph interaction tracks moving merchant position");
        view.shopNpc = 1;
        levels.Update(0, state, view);
        Check(levels.Get(1).Graph().Find("ui/trade")->IsVisible(), "Shop overlay actor activates");
        view.shopNpc = 0;

        std::wstring message;
        echo::Growth growth;
        Check(!residents.Trade(1, 0, merchant.x, merchant.y, growth, message)
                  && residents.Kits() == 0,
              "Insufficient funds cannot change stock or inventory");
        growth.fragments = 100;
        Check(!residents.Trade(1, 0, 0, 0, growth, message) && growth.fragments == 100,
              "Distant purchases are rejected");
        for (int i = 0; i < 3; ++i)
        {
            Check(residents.Trade(1, 0, merchant.x, merchant.y, growth, message),
                  "Purchase consumes one unit of finite stock");
        }
        Check(residents.Kits() == 3 && growth.fragments == 76
                  && !residents.Trade(1, 0, merchant.x, merchant.y, growth, message),
              "Sold-out kits cannot be purchased");
        Check(residents.Trade(1, 1, merchant.x, merchant.y, growth, message)
                  && growth.fragments == 40 && growth.cores == 1,
              "Buying a core exchanges the correct currency");
        Check(residents.Trade(1, 2, merchant.x, merchant.y, growth, message)
                  && growth.fragments == 62 && growth.cores == 0,
              "Selling a core credits the listed price");
        float health = 80;
        Check(residents.UseKit(health, 100, message) && health == 100 && residents.Kits() == 2,
              "Healing kit caps recovery and consumes one item");
        Check(!residents.UseKit(health, 100, message) && residents.Kits() == 2,
              "No kit consumed at full health");

        echo::CombatWorld combat;
        combat.EnsureNearbyZones(merchant.x, merchant.y);
        for (auto& monster : combat.monsters)
        {
            monster.health = 0;
        }
        combat.Update(.05, merchant.x, merchant.y, false, &residents);
        Check(std::none_of(combat.projectiles.begin(),
                           combat.projectiles.end(),
                           [](const echo::Projectile& shot)
                           {
                               return shot.npcTarget;
                           }),
              "Neutral NPCs are excluded from automatic attacks");
        Check(!residents.Challenge(1, merchant.x + 20, merchant.y, message),
              "Distant PK is rejected");
        Check(residents.Challenge(1, merchant.x, merchant.y, message)
                  && !residents.CanTrade(1, merchant.x, merchant.y),
              "Explicit PK locks trading during combat");
        const float before = combat.health;
        for (int i = 0; i < 16; ++i)
        {
            combat.Update(.05, merchant.x, merchant.y, false, &residents);
        }
        Check(combat.health == before - 9,
              "NPC counterattack damages player through existing combat");
        combat.growth.level = 50;
        combat.shotCooldown = 0;
        const auto kills = combat.growth.kills;
        combat.Update(.05, merchant.x, merchant.y, false, &residents);
        Check(residents.Find(1)->defeated && !residents.Enemy() && combat.growth.kills == kills,
              "NPC defeat does not award monster quest progress");
        const auto fallen = *residents.Find(1);
        residents.Update(3, true, 360, 36);
        residents.Update(0, true, 0, 0);
        Check(residents.Find(1)->defeated && residents.Find(1)->x == fallen.x
                  && residents.Find(1)->y == fallen.y,
              "Defeated resident stays at the encounter location across region streaming");

        std::ostringstream saved;
        saved.precision(17);
        residents.Write(saved);
        echo::NpcWorld restored;
        std::istringstream input(saved.str());
        Check(restored.Read(input), "NPC state and transactions deserialize");
        restored.Update(0, true, 0, 0);
        Check(restored.Find(1)->defeated && restored.Kits() == 2 && restored.Stock(1).kits == 0,
              "Reload preserves defeat, purchased kits and depleted stock");
        std::istringstream invalid("NPC_WORLD 0 100 0");
        Check(!restored.Read(invalid) && restored.Kits() == 2,
              "Malformed state is rejected atomically");
        restored.Update(49, false, 0, 0);
        restored.Update(0, true, 0, 0);
        Check(!restored.Find(1)->defeated && restored.Stock(1).kits == 3,
              "Recovery and restock continue while the player is away");
        merchant = *restored.Find(1);
        Check(restored.Challenge(1, merchant.x, merchant.y, message),
              "Recovered NPC is available for interaction again");
        combat.growth.level = 1;
        combat.health = 1;
        combat.shotCooldown = 0;
        combat.invulnerability = 0;
        combat.projectiles.clear();
        bool died = false;
        for (int i = 0; i < 20; ++i)
        {
            died = combat.Update(.05, merchant.x, merchant.y, false, &restored).playerDied || died;
        }
        Check(died && combat.health == 0,
              "Lethal NPC damage emits the standard player death outcome");
    }

    void ResidentDuelBehavior()
    {
        constexpr float skillDamage[] = {12, 15, 17, 11};
        for (uint64_t id = 2; id <= 5; ++id)
        {
            echo::NpcWorld world;
            world.Update(0, true, 0, 0);
            const auto resident = *world.Find(id);
            const double playerX = resident.x + (resident.x < 0 ? -1.7 : 1.7);
            const double playerY = resident.y;
            std::wstring message;
            Check(world.Challenge(id, playerX, playerY, message), "Non-merchant player duel opens");
            if (resident.job == echo::NpcJob::Restorer)
            {
                world.DamageEnemy(id, 15, message);
            }
            for (int i = 0; i < 60 && world.Find(id)->castProgress < 0; ++i)
            {
                Check(world.Counterattack(.05, playerX, playerY) == 0,
                      "Job skill announces itself before dealing damage");
            }
            Check(world.Find(id)->castProgress >= 0, "Job skill has a visible windup");
            Check(world.SkillEffects().empty(), "Windup publishes no release effect");
            const auto before = *world.Find(id);
            float damage = 0;
            for (int i = 0; i < 20 && world.Find(id)->castProgress >= 0; ++i)
            {
                damage += world.Counterattack(.05, playerX, playerY);
            }
            const auto after = *world.Find(id);
            Check(damage == skillDamage[id - 2] && after.skillFlash > 0,
                  "Each job skill hits for its own damage and shows an impact");
            Check(world.SkillEffects().size() == 1 && world.SkillEffects().front().job == resident.job,
                  "Each job publishes one effect on release");
            const auto& effect = world.SkillEffects().front();
            Check(effect.impact && effect.impact->x == playerX && effect.impact->y == playerY,
                  "An impact follows the actual target position");
            if (resident.job == echo::NpcJob::Guard)
            {
                Check(std::hypot(after.x - before.x, after.y - before.y) > 1,
                      "Patrol guard actually dashes before impact");
                Check(effect.origin.x == before.x && effect.origin.y == before.y
                          && effect.destination.x == after.x && effect.destination.y == after.y,
                      "Dash visuals cover the actual movement from start to landing");
            }
            if (resident.job == echo::NpcJob::Restorer)
            {
                Check(after.health == before.health + 6 && effect.restored,
                      "Restorer recovers 6 HP and triggers the healing cue on release");
            }
            Check(world.Counterattack(.05, playerX, playerY) == 0,
                  "Job skill cannot immediately fire again");
            world.EndConflict();
            Check(world.SkillEffects().size() == 1, "Effects survive the end of the encounter");
            world.Update(echo::NpcSkillEffect::Duration + .05, true, 0, 0);
            Check(world.SkillEffects().empty(), "Played skill effects expire");
        }

        echo::NpcWorld survey;
        survey.Update(0, true, 0, 0);
        const auto ren = *survey.Find(3);
        std::wstring message;
        Check(survey.Challenge(3, ren.x - 1.7, ren.y, message), "Surveyor duel opens for dodge test");
        for (int i = 0; i < 60 && survey.Find(3)->castProgress < 0; ++i)
        {
            survey.Counterattack(.05, ren.x - 1.7, ren.y);
        }
        Check(survey.Find(3)->castProgress >= 0, "Surveyor locked on the initial position");
        float sidestepDamage = 0;
        for (int i = 0; i < 20 && survey.Find(3)->castProgress >= 0; ++i)
        {
            sidestepDamage += survey.Counterattack(.05, ren.x - 1.7, ren.y + 2);
        }
        Check(sidestepDamage == 0 && survey.Find(3)->skillFlash > 0,
              "Side stepping the locked line dodges the surveyor shot");
        Check(survey.SkillEffects().size() == 1 && !survey.SkillEffects().front().impact,
              "A dodged shot still renders without a target impact");
        survey.Update(0, false, 0, 0);
        Check(survey.SkillEffects().empty(), "Realm changes clear the old realm's effects");

        echo::NpcWorld neighborhood;
        std::array<bool, 4> skillSeen{};
        uint64_t defeated = 0;
        bool checkedSeparation = false;
        for (int frame = 0; frame < 5200; ++frame)
        {
            neighborhood.Update(.05, true, 0, 0);
            for (const auto& npc : neighborhood.Nearby())
            {
                if (npc.rivalId)
                {
                    const auto* rival = neighborhood.Find(npc.rivalId);
                    if (!rival || rival->rivalId != npc.id || npc.hostile
                        || npc.job == echo::NpcJob::Merchant || rival->job == echo::NpcJob::Merchant)
                    {
                        throw std::runtime_error("Autonomous duels crossed player or merchant rules");
                    }
                    if (!checkedSeparation)
                    {
                        Check(!neighborhood.Enemy() && !neighborhood.Challenge(npc.id, npc.x, npc.y, message),
                              "Autonomous NPC duel neither targets nor accepts the player");
                        checkedSeparation = true;
                    }
                    if (npc.skillFlash > 0)
                    {
                        skillSeen[static_cast<unsigned>(npc.job) - 1] = true;
                    }
                }
                if (npc.defeated && !defeated)
                {
                    defeated = npc.id;
                    std::ostringstream saved;
                    saved.precision(17);
                    neighborhood.Write(saved);
                    std::istringstream input(saved.str());
                    echo::NpcWorld loaded;
                    Check(loaded.Read(input), "Autonomous defeat uses the compatible NPC save schema");
                    loaded.Update(0, true, 0, 0);
                    Check(loaded.Find(defeated)->defeated && loaded.RecoveryRemaining(defeated) > 0,
                          "Autonomous loser is still recovering after reload");
                    loaded.Update(46, false, 0, 0);
                    loaded.Update(0, true, 0, 0);
                    Check(!loaded.Find(defeated)->defeated, "Autonomous loser returns to duty");
                }
            }
        }
        Check(checkedSeparation && defeated != 0, "Autonomous duel can resolve to defeat");
        Check(std::all_of(skillSeen.begin(), skillSeen.end(), [](bool seen) { return seen; }),
              "Every non-merchant job uses its skill during autonomous duels");
        Check(neighborhood.Valid(), "Repeated autonomous duels preserve a valid NPC record");
    }

    void ResidentDuelWinnerBehavior()
    {
        echo::GameState state(false);
        state.realm = 1;
        auto& world = state.residents;
        echo::Npc winner;
        uint64_t defeated = 0;
        world.Update(0, true, 0, 0);
        for (int frame = 0; frame < 2000 && !winner.id; ++frame)
        {
            auto before = std::find_if(world.Nearby().begin(), world.Nearby().end(),
                                       [](const auto& npc) { return npc.rivalId && npc.id == 4; });
            const echo::Npc contender = before == world.Nearby().end() ? echo::Npc{} : *before;
            world.Update(.05, true, 0, 0);
            const auto* opponent = world.Find(contender.rivalId);
            const auto* after = world.Find(contender.id);
            if (opponent && opponent->defeated && after && !after->defeated)
            {
                winner = *after;
                defeated = opponent->id;
                Check(winner.health == contender.health && winner.health < winner.maxHealth,
                      "The winning guard keeps its reduced HP");
                const auto strike = std::find_if(world.SkillEffects().begin(),
                                                 world.SkillEffects().end(), [&](const auto& effect)
                                                 {
                                                     return effect.job == winner.job
                                                            && effect.started == world.WorldTime();
                                                 });
                Check(strike != world.SkillEffects().end()
                          && winner.x == strike->destination.x && winner.y == strike->destination.y,
                      "The winning guard stays at its actual final dash position");
            }
        }
        Check(winner.id && defeated && winner.catchingBreath && !winner.rivalId,
              "The survivor rests on scene without staying in combat");
        Check(world.Find(defeated)->health == 0 && world.RecoveryRemaining(defeated) > 44,
              "Only the loser enters the recovery countdown");
        View view;
        LevelManager levels;
        levels.Update(0, state, view);
        const auto actorId = "characters/residents/resident-" + std::to_string(winner.id);
        auto* actor = levels.Get(1).Graph().Find(actorId);
        Check(actor && actor->IsVisible() && actor->WorldPosition().x == winner.x
                  && actor->WorldPosition().y == winner.y,
              "Winner remains an interactive resident actor at the duel site");

        std::ostringstream saved;
        saved.precision(17);
        world.Write(saved);
        echo::NpcWorld loaded;
        std::istringstream input(saved.str());
        Check(loaded.Read(input), "Winner HP and the return path survive save and load");
        loaded.Update(0, true, 0, 0);
        const auto stillAtSite = [&]()
        {
            const auto* npc = loaded.Find(winner.id);
            return npc && npc->x == winner.x && npc->y == winner.y
                   && npc->health == winner.health && npc->catchingBreath;
        };
        Check(stillAtSite(), "Reload does not teleport or heal the injured winner");
        loaded.Update(0, true, 360, 36);
        Check(!loaded.Find(winner.id), "The winning NPC streams out with its region");
        loaded.Update(4.9, true, 0, 0);
        Check(stillAtSite(), "Injured winner stays in place through the rest window");
        loaded.Update(.2, true, 0, 0);
        const auto* walking = loaded.Find(winner.id);
        const double distance = std::hypot(walking->x - winner.x, walking->y - winner.y);
        Check(walking->moving && distance > 0 && distance <= .3 && walking->health == winner.health,
              "Winner walks back to its route while keeping injured HP");
        loaded.Update(10, false, 0, 0);
        loaded.Update(0, true, 0, 0);
        Check(loaded.Find(winner.id)->health == winner.health && !loaded.Find(winner.id)->catchingBreath,
              "Returning to work does not restore the winner's HP");
    }

    void RegionalMonsterPlacement()
    {
        using echo::CombatWorld;
        using echo::LumiaRegion;
        CombatWorld combat;
        combat.EnsureNearbyZones(0, 0);

        struct Encounter
        {
            int zoneX;
            int zoneY;
            LumiaRegion region;
            int first;
            int second;
        };

        const Encounter encounters[] = {{0, 0, LumiaRegion::Garden, 0, 1},
                                       {-1, 0, LumiaRegion::RecordStreet, 2, 4},
                                       {-1, -1, LumiaRegion::Grove, 5, 6},
                                       {0, -1, LumiaRegion::BroadcastRelay, 7, 8}};
        for (const auto& encounter : encounters)
        {
            int first = 0;
            int second = 0;
            for (const auto& monster : combat.monsters)
            {
                if (monster.zoneX != encounter.zoneX || monster.zoneY != encounter.zoneY || monster.boss)
                {
                    continue;
                }
                Check(CombatWorld::RegionAt(monster.homeX, monster.homeY) == encounter.region,
                      "Monster home is inside the encounter region");
                Check(monster.kind == encounter.first || monster.kind == encounter.second,
                      "Encounter only uses its regional species");
                first += monster.kind == encounter.first;
                second += monster.kind == encounter.second;
            }
            Check(first > 0 && second > 0 && first + second == 3, "Both species spawn in the region");
        }

        const auto isBoss = [](const echo::Monster& monster)
        {
            return monster.boss && monster.kind == echo::LastTransmitterKind;
        };
        const auto boss = std::find_if(combat.monsters.begin(), combat.monsters.end(), isBoss);
        Check(boss != combat.monsters.end() && boss->kind == echo::LastTransmitterKind
                  && CombatWorld::RegionAt(boss->homeX, boss->homeY) == LumiaRegion::SenderArena,
              "Last transmitter belongs to the sender arena");

        for (const auto& site : CombatWorld::StoryAreaBossEncounters())
        {
            combat.EnsureNearbyZones(site.x, site.y);
            const auto localBoss = std::find_if(combat.monsters.begin(), combat.monsters.end(),
                                                [&](const auto& monster)
                                                {
                                                    return monster.boss && monster.homeX == site.x
                                                           && monster.homeY == site.y;
                                                });
            Check(localBoss != combat.monsters.end() && localBoss->kind == site.kind,
                  "Each authored arena receives its regional boss");
        }

        combat.EnsureNearbyZones(-917, 521);
        const auto explored = combat.monsters;
        combat.EnsureNearbyZones(0, 0);
        combat.EnsureNearbyZones(-917, 521);
        Check(combat.monsters.size() == explored.size(), "Returning retains regional encounters");
        Check(std::count_if(combat.monsters.begin(), combat.monsters.end(), isBoss) == 1,
              "Exploration cannot duplicate the story boss");

        CombatWorld reverseOrder;
        reverseOrder.EnsureNearbyZones(-917, 521);
        for (const auto& monster : reverseOrder.monsters)
        {
            const auto found = std::find_if(explored.begin(), explored.end(), [&](const auto& saved)
                                            { return saved.id == monster.id; });
            Check(found != explored.end() && found->kind == monster.kind
                      && found->homeX == monster.homeX && found->homeY == monster.homeY,
                  "Exploration order does not change procedural encounters");
        }
    }

    void RegionalBossCombat()
    {
        using echo::CombatWorld;
        const auto& sites = CombatWorld::StoryAreaBossEncounters();
        const auto& rootArena = sites[3];
        const auto& rootAttack = CombatWorld::BossAttack(rootArena.kind);
        for (double distance : {rootAttack.safeRadius - .02, rootAttack.safeRadius + .02,
                                rootAttack.radius + .02})
        {
            CombatWorld combat;
            combat.EnsureNearbyZones(rootArena.x + distance, rootArena.y);
            for (auto& monster : combat.monsters)
            {
                if (monster.kind == rootArena.kind && monster.homeX == rootArena.x)
                {
                    monster.attackTimer = 0;
                }
                else
                {
                    monster.health = 0;
                }
            }
            combat.shotCooldown = 100;
            for (int frame = 0; frame < 40 && combat.bossPulses.empty(); ++frame)
            {
                combat.Update(.05, rootArena.x + distance, rootArena.y, false);
            }
            Check(combat.bossPulses.size() == 1 && combat.bossPulses.front().kind == rootArena.kind,
                  "The grove boss emits its own pulse");
            Check((combat.health < 100) == (distance >= rootAttack.safeRadius && distance < rootAttack.radius),
                  "The grove pulse matches the inner safe radius and outer damage boundary");
        }

        for (size_t index : {size_t{0}, size_t{1}})
        {
            CombatWorld combat;
            const auto& site = sites[index];
            combat.EnsureNearbyZones(site.x, site.y);
            combat.EnsureNearbyZones(-100, -100);
            for (auto& monster : combat.monsters)
            {
                const bool target = monster.kind == site.kind && monster.homeX == site.x
                                    && monster.homeY == site.y;
                monster.health = target ? .01f : 0;
                monster.attackTimer = 4;
            }
            const auto getBoss = [&]() -> const echo::Monster&
            {
                return *std::find_if(combat.monsters.begin(), combat.monsters.end(), [&](const auto& monster)
                                     { return monster.kind == site.kind && monster.homeX == site.x; });
            };
            for (int frame = 0; frame < 20 && getBoss().health > 0; ++frame)
            {
                combat.Update(.05, site.x + 1.8, site.y, false);
            }
            Check(getBoss().health == 0 && getBoss().respawnTimer > echo::BossRespawnSeconds - 1,
                  "A defeated boss receives a respawn countdown");
            Check(combat.growth.bosses == 1 && combat.growth.senderDefeated == (index == 0),
                  "Regional kills count toward the quest and only the sender unlocks its cinematic");
            const auto id = getBoss().id;
            for (int frame = 0; frame < 910 && getBoss().health <= 0; ++frame)
            {
                combat.Update(.1, -100, -100, false);
            }
            Check(getBoss().id == id && getBoss().health == getBoss().maxHealth
                      && getBoss().x == site.x && getBoss().y == site.y,
                  "A distant boss respawns at its arena with the same identity");
        }
    }

    void BossPulseBehavior()
    {
        for (double distance : {echo::BossPulseRadius - .01, echo::BossPulseRadius,
                                echo::BossPulseRadius + .01})
        {
            echo::GameState state(false);
            state.realm = 1;
            state.x = echo::BossHomeOffsetX + distance;
            state.y = echo::BossHomeOffsetY;
            auto& combat = state.combat;
            combat.EnsureNearbyZones(state.x, state.y);
            combat.shotCooldown = 10;
            uint64_t bossId = 0;
            for (auto& monster : combat.monsters)
            {
                if (monster.boss && monster.zoneX == 0 && monster.zoneY == 0)
                {
                    bossId = monster.id;
                    monster.attackTimer = 0;
                }
                else
                {
                    monster.health = 0;
                }
            }
            const auto telegraph = [&]()
            {
                return std::find_if(combat.monsters.begin(), combat.monsters.end(),
                                    [&](const auto& monster) { return monster.id == bossId; })
                    ->telegraph;
            };
            Check(bossId != 0, "Starting zone contains the last transmitter");
            const float originalHealth = combat.health;
            combat.Update(.05, state.x, state.y, false);
            Check(telegraph() == echo::BossPulseWindup && combat.bossPulses.empty()
                      && combat.health == originalHealth,
                  "The warning starts with the shared windup and no early damage");
            for (int i = 0; i < 30 && telegraph() > 0; ++i)
            {
                combat.Update(.05, state.x, state.y, false);
            }
            Check(telegraph() == 0 && combat.bossPulses.size() == 1,
                  "Detonation emits exactly one pulse and clears the warning");
            const auto& pulse = combat.bossPulses.front();
            Check(pulse.x == echo::BossHomeOffsetX && pulse.y == echo::BossHomeOffsetY,
                  "The visual pulse uses the actual center of damage");
            Check((combat.health < originalHealth) == (distance < echo::BossPulseRadius),
                  "Damage is confined to the original pulse boundary");

            View view;
            LevelManager levels;
            levels.Update(0, state, view);
            auto* effect = levels.Get(1).Graph().Find("boss-pulse-effects");
            Check(effect && effect->IsVisible(), "A detonation has a world effect actor");
            for (int i = 0; i < 8; ++i)
            {
                combat.Update(.1, state.x, state.y, false);
            }
            levels.Update(0, state, view);
            Check(combat.bossPulses.empty() && !effect->IsVisible(), "Boss pulse fades and stops drawing");
        }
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
        ResidentBehavior();
        ResidentDuelBehavior();
        ResidentDuelWinnerBehavior();
        RegionalMonsterPlacement();
        RegionalBossCombat();
        BossPulseBehavior();
        MainQuestReplayBehavior();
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
