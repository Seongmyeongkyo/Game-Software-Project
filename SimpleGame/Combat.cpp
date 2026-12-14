#include "stdafx.h"
#include "Combat.h"
#include "NpcWorld.h"
#include "Quests.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{
    constexpr int MaximumLevel = 1000;
    constexpr int MaximumCounter = 1000000000;
    constexpr size_t MaximumMonsters = 100000;
    constexpr size_t MaximumDrops = 250000;

    using echo::CombatZoneSize;
    using echo::LumiaRegion;

    enum MonsterKind
    {
        NoiseFragment,
        Sentinel,
        BrokenMask,
        LastTransmitter = echo::LastTransmitterKind,
        RewindStalker,
        LightrootBinder,
        AfterglowMoth,
        SignalJammer,
        SplitTransmitter,
        GardenWarden,
        RewindPursuer,
        RootSovereign,
        RelayController
    };

    struct MonsterDefinition
    {
        const wchar_t* name;
        float health;
        float damage;
        double speed;
        int experience;
        int fragments;
    };

    constexpr std::array<MonsterDefinition, echo::MonsterKindCount> MonsterDefinitions{{
        {L"잡음 편린", 32, 8, 1.05, 16, 3},
        {L"미련의 파수체", 40, 10, 1.05, 20, 4},
        {L"끊어진 가면", 48, 12, 1.60, 24, 5},
        {L"마지막 송신자", 140, 18, .85, 110, 25},
        {L"되감기 추적자", 44, 11, 1.65, 24, 5},
        {L"빛뿌리 결속체", 52, 12, .85, 24, 5},
        {L"잔광 나방", 34, 9, 1.55, 20, 4},
        {L"송출 차단기", 48, 10, .95, 24, 5},
        {L"분기 송신체", 52, 13, 1.00, 28, 6},
        {L"정원의 파수장", 150, 17, .85, 110, 25},
        {L"역재생 추적자", 125, 17, 1.55, 110, 25},
        {L"빛뿌리 군주", 175, 20, .72, 115, 27},
        {L"중계층 관제자", 155, 21, .95, 115, 27},
    }};

    constexpr echo::BossAttackProfile SenderAttack{echo::BossPulseRadius, 0.0,
                                                   echo::BossPulseWindup, 3.8f, 0xFF5D66, 0xFFD19C};
    constexpr std::array<echo::BossAttackProfile, 4> RegionalBossAttacks{{
        {3.2, 0.0, 1.0f, 3.5f, 0xF5BE55, 0xFFE7A7},
        {2.4, 0.0, .72f, 2.55f, 0xD682FF, 0xEAD4FF},
        {4.2, 1.45, 1.3f, 3.8f, 0x6CDE88, 0xDAFFC2},
        {4.0, 0.0, 1.25f, 3.9f, 0x53BFFF, 0xD5F8FF},
    }};
    constexpr std::array<MonsterKind, 4> RegionalBossModels{
        Sentinel, RewindStalker, LightrootBinder, SplitTransmitter};

    constexpr std::array<echo::BossEncounter, 5> AuthoredBosses{{
        {0, 0, LastTransmitter, echo::BossHomeOffsetX, echo::BossHomeOffsetY},
        {1, 0, GardenWarden, 18, 6},
        {-1, 1, RewindPursuer, -6, 18},
        {-1, -2, RootSovereign, -6, -18},
        {0, -2, RelayController, 6, -18},
    }};

    const MonsterDefinition& Definition(int kind)
    {
        return MonsterDefinitions[kind >= 0 && kind < echo::MonsterKindCount ? kind : NoiseFragment];
    }

    uint32_t RegionHash(int x, int y)
    {
        uint32_t value = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + 0x4151A577u;
        value = (value ^ (value >> 13)) * 1274126177u;
        return value ^ (value >> 16);
    }

    LumiaRegion RegionForZone(int x, int y)
    {
        if (y == -2 && x >= -1 && x <= 0)
        {
            return x == -1 ? LumiaRegion::Grove : LumiaRegion::BroadcastRelay;
        }
        if (x >= -1 && x <= 1 && y >= -1 && y <= 1)
        {
            if (x < 0)
            {
                return y < 0 ? LumiaRegion::Grove : LumiaRegion::RecordStreet;
            }
            return y < 0 ? LumiaRegion::BroadcastRelay : LumiaRegion::Garden;
        }

        const int regionX = int(std::floor((x + 1) / 3.0));
        const int regionY = int(std::floor((y + 1) / 3.0));
        return static_cast<LumiaRegion>(RegionHash(regionX, regionY) % 4);
    }

    struct SpawnPoint
    {
        double x;
        double y;
    };

    constexpr int NormalSlots = echo::BossMonsterSlot;
    constexpr std::array<SpawnPoint, NormalSlots> DefaultHomes{{{3.0, 2.5}, {6.8, 5.1}, {9.4, 8.3}}};
    constexpr std::array<SpawnPoint, NormalSlots> GardenHomes{{{3.4, 1.1}, {10.3, 2.3}, {5.8, 9.1}}};
    constexpr std::array<SpawnPoint, NormalSlots> RecordHomes{{{2.6, 5.5}, {5.2, 8.0}, {9.7, 7.1}}};
    constexpr std::array<SpawnPoint, NormalSlots> GroveHomes{{{2.8, 4.7}, {6.4, 3.1}, {1.8, 8.1}}};
    constexpr std::array<SpawnPoint, NormalSlots> RelayHomes{{{3.0, 2.6}, {6.6, 5.3}, {9.5, 8.7}}};
    constexpr std::array<SpawnPoint, NormalSlots> ArenaOutskirts{{{2.0, 2.0}, {10.0, 2.0}, {10.0, 10.0}}};
    constexpr std::array<std::array<MonsterKind, 2>, 4> RegionMonsters{{
        {NoiseFragment, Sentinel},
        {BrokenMask, RewindStalker},
        {LightrootBinder, AfterglowMoth},
        {SignalJammer, SplitTransmitter},
    }};

    SpawnPoint HomeOffset(int x, int y, int slot)
    {
        if (y == 0 && x == 0)
        {
            return GardenHomes[slot];
        }
        if (y == 0 && x == -1)
        {
            return RecordHomes[slot];
        }
        if (y == -1 && x == -1)
        {
            return GroveHomes[slot];
        }
        if (y == -1 && x == 0)
        {
            return RelayHomes[slot];
        }
        if (echo::CombatWorld::BossEncounterForZone(x, y))
        {
            return ArenaOutskirts[slot];
        }
        return DefaultHomes[slot];
    }

    void PlaceMonster(echo::Monster& monster, const std::optional<echo::BossEncounter>& encounter)
    {
        const int zx = monster.zoneX;
        const int zy = monster.zoneY;
        monster.boss = monster.slot == echo::BossMonsterSlot;
        if (monster.boss)
        {
            monster.kind = encounter->kind;
            monster.homeX = encounter->x;
            monster.homeY = encounter->y;
        }
        else
        {
            const auto offset = HomeOffset(zx, zy, monster.slot);
            const auto& roster = RegionMonsters[static_cast<size_t>(RegionForZone(zx, zy))];
            const auto variant = monster.slot < 2 ? monster.slot : RegionHash(zx, zy) % roster.size();
            monster.kind = roster[variant];
            monster.homeX = zx * double(CombatZoneSize) + offset.x;
            monster.homeY = zy * double(CombatZoneSize) + offset.y;
        }
        monster.x = monster.homeX;
        monster.y = monster.homeY;
    }

    int AddBounded(int value, int amount)
    {
        return int(std::clamp(static_cast<long long>(value) + amount,
                              0LL,
                              static_cast<long long>(MaximumCounter)));
    }

    double Distance(double ax, double ay, double bx, double by)
    {
        return std::hypot(ax - bx, ay - by);
    }

    uint64_t Zigzag(int value)
    {
        const int64_t wide = value;
        return uint64_t(wide >= 0 ? wide * 2 : -wide * 2 - 1);
    }

    uint64_t MonsterId(int zoneX, int zoneY, int slot)
    {
        // The prototype's +/-1e7 coordinate limit fits each signed zone in 22 bits.
        return (Zigzag(zoneX) << 25) | (Zigzag(zoneY) << 3) | uint64_t(slot + 1);
    }

    float MonsterAttackDamage(const echo::Monster& monster)
    {
        const int zoneLevel = echo::CombatWorld::ZoneLevel(monster.zoneX, monster.zoneY);
        const int adaptation = std::max(0, monster.level - zoneLevel);
        const float base = Definition(monster.kind).damage;
        return monster.boss ? base + 3.0f * (zoneLevel - 1) + .8f * adaptation
                            : base + 1.5f * (zoneLevel - 1) + .45f * adaptation;
    }

    bool NearLumiaQuestAnchor(double x, double y)
    {
        if (std::abs(x) >= CombatZoneSize || std::abs(y) >= CombatZoneSize)
        {
            return false;
        }

        for (const auto& anchor : echo::QuestAnchors())
        {
            if (anchor.realm == 1 && Distance(x, y, anchor.x, anchor.y) < 2.6)
            {
                return true;
            }
        }
        return false;
    }

    void RecordProjectileTrail(echo::Projectile& projectile)
    {
        constexpr double spacing = 0.08;
        constexpr size_t maximumSamples = 23;
        const double dx = projectile.x - projectile.previousX;
        const double dy = projectile.y - projectile.previousY;
        const double distance = std::hypot(dx, dy);

        if (distance <= 0.000001)
        {
            return;
        }

        double consumed = 0.0;
        double needed = spacing - projectile.trailSampleDistance;

        while (consumed + needed <= distance)
        {
            consumed += needed;
            const double fraction = consumed / distance;
            projectile.trail.push_back(
                {projectile.previousX + dx * fraction, projectile.previousY + dy * fraction});
            projectile.trailSampleDistance = 0.0;
            needed = spacing;
        }

        projectile.trailSampleDistance =
            std::clamp(projectile.trailSampleDistance + distance - consumed, 0.0, spacing);

        if (projectile.trail.size() > maximumSamples)
        {
            projectile.trail.erase(projectile.trail.begin(),
                                   projectile.trail.end() - maximumSamples);
        }
    }
} // namespace

namespace echo
{
    CombatStats CombatWorld::Stats() const
    {
        const int level = std::clamp(growth.level, 1, MaximumLevel);
        const int focus = std::clamp(growth.focusRank, 0, 30);
        const int magnet = std::clamp(growth.magnetRank, 0, 12);
        const int vitality = std::clamp(growth.vitalityRank, 0, 20);
        CombatStats result;
        result.maxHealth = 100.0f + 6.0f * (level - 1) + 15.0f * vitality;
        result.damage += 2.5f * (level - 1) + 2.0f * focus;
        result.cooldown =
            std::max(0.18f, result.cooldown / (1.0f + 0.045f * (level - 1) + 0.07f * focus));
        result.range = 6.0f + std::min(3.0f, 0.035f * (level - 1));
        result.pickupRadius = 1.5f + 0.35f * magnet;
        result.moveSpeed = 3.0f + 0.03f * std::min(15, level - 1);
        return result;
    }

    int CombatWorld::RequiredXP() const
    {
        const int level = std::clamp(growth.level, 1, MaximumLevel);
        return 28 + 12 * level + 2 * (level - 1) * (level - 1);
    }

    int CombatWorld::UpgradeCost(int index) const
    {
        switch (index)
        {
        case 1:
            return 8 + 5 * growth.focusRank;
        case 2:
            return 6 + 5 * growth.magnetRank;
        case 3:
            return 1 + growth.vitalityRank / 10;
        default:
            return 0;
        }
    }

    int CombatWorld::ZoneLevel(int zx, int zy)
    {
        const double distance = std::hypot(double(zx), double(zy));
        return int(std::clamp(1.0 + std::floor(distance * 0.75), 1.0, 50.0));
    }

    LumiaRegion CombatWorld::RegionAt(double x, double y)
    {
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) >= 1.0e7 || std::abs(y) >= 1.0e7)
        {
            return LumiaRegion::Garden;
        }
        if (Distance(x, y, BossHomeOffsetX, BossHomeOffsetY) <= BossPulseRadius)
        {
            return LumiaRegion::SenderArena;
        }
        if (Distance(x, y, 0.0, 0.0) < ResonanceHubRadius)
        {
            return LumiaRegion::Garden;
        }
        return RegionForZone(int(std::floor(x / CombatZoneSize)), int(std::floor(y / CombatZoneSize)));
    }

    const wchar_t* CombatWorld::RegionName(LumiaRegion region)
    {
        switch (region)
        {
        case LumiaRegion::Garden:
            return L"잔향 정원";
        case LumiaRegion::RecordStreet:
            return L"기록 거리";
        case LumiaRegion::Grove:
            return L"빛이 머무는 숲";
        case LumiaRegion::BroadcastRelay:
            return L"비공개 송출 중계층";
        case LumiaRegion::SenderArena:
            return L"송신자 경기장";
        }
        return L"루미아";
    }

    bool CombatWorld::IsSenderZone(int zx, int zy)
    {
        return zx == 0 && zy == 0;
    }

    const std::array<BossEncounter, 5>& CombatWorld::StoryAreaBossEncounters()
    {
        return AuthoredBosses;
    }

    std::optional<BossEncounter> CombatWorld::BossEncounterForZone(int zx, int zy)
    {
        for (const auto& arena : AuthoredBosses)
        {
            if (zx == arena.zoneX && zy == arena.zoneY)
            {
                return arena;
            }
        }

        // Each generated 3x3 region has one arena. The authored hub and southern
        // approach use their fixed sites instead.
        if (zx % 3 != 0 || zy % 3 != 0 || (zx == 0 && (zy == 0 || zy == -3)))
        {
            return std::nullopt;
        }
        const int kind = GardenWarden + static_cast<int>(RegionForZone(zx, zy));
        return BossEncounter{zx, zy, kind, zx * double(CombatZoneSize) + 6,
                             zy * double(CombatZoneSize) + 6};
    }

    const BossAttackProfile& CombatWorld::BossAttack(int kind)
    {
        return kind >= GardenWarden && kind <= RelayController ? RegionalBossAttacks[kind - GardenWarden]
                                                               : SenderAttack;
    }

    int CombatWorld::MonsterModelKind(int kind)
    {
        return kind >= GardenWarden && kind <= RelayController ? RegionalBossModels[kind - GardenWarden]
                                                               : kind;
    }

    int CombatWorld::MonsterLevelBonus() const
    {
        return std::clamp(growth.level, 1, MaximumLevel) - 1 + std::clamp(growth.focusRank, 0, 30)
               + std::clamp(growth.vitalityRank, 0, 20);
    }

    int CombatWorld::DangerAt(double x, double y) const
    {
        const int zoneX = static_cast<int>(std::floor(x / CombatZoneSize));
        const int zoneY = static_cast<int>(std::floor(y / CombatZoneSize));
        return ZoneLevel(zoneX, zoneY) + MonsterLevelBonus();
    }

    float CombatWorld::MonsterBaseHealth(const Monster& monster, int zoneLevel)
    {
        const int levelBonus = zoneLevel - 1;
        const float base = Definition(monster.kind).health;
        return base + (monster.boss ? 24.0f : 11.0f) * levelBonus;
    }

    float CombatWorld::MonsterHealthScale(bool boss) const
    {
        constexpr CombatStats baseline;
        const CombatStats current = Stats();
        const float damageRate =
            (current.damage / baseline.damage) * (baseline.cooldown / current.cooldown);
        const float response = boss ? 0.70f : 0.50f;
        const float vitalityScale = 1.0f + .02f * std::clamp(growth.vitalityRank, 0, 20);
        return (1.0f + (damageRate - 1.0f) * response) * vitalityScale;
    }

    void CombatWorld::RefreshMonsterStats()
    {
        const int adaptation = MonsterLevelBonus();
        const float normalScale = MonsterHealthScale(false);
        const float bossScale = MonsterHealthScale(true);

        for (Monster& monster : monsters)
        {
            const int zoneLevel = ZoneLevel(monster.zoneX, monster.zoneY);
            monster.level = zoneLevel + adaptation;
            const float maximum =
                MonsterBaseHealth(monster, zoneLevel) * (monster.boss ? bossScale : normalScale);
            if (maximum == monster.maxHealth)
            {
                continue;
            }

            if (monster.health > 0.0f)
            {
                const double remaining = static_cast<double>(monster.health) / monster.maxHealth;
                monster.health = static_cast<float>(remaining * maximum);
            }
            monster.maxHealth = maximum;
        }
    }

    std::wstring CombatWorld::MonsterName(int kind)
    {
        return kind >= 0 && kind < MonsterKindCount ? Definition(kind).name : L"손상된 기록";
    }

    void CombatWorld::EnsureNearbyZones(double px, double py)
    {
        if (!std::isfinite(px) || !std::isfinite(py) || std::abs(px) >= 1.0e7
            || std::abs(py) >= 1.0e7)
        {
            return;
        }

        const int centerX = int(std::floor(px / CombatZoneSize));
        const int centerY = int(std::floor(py / CombatZoneSize));
        const int adaptation = MonsterLevelBonus();
        const float normalScale = MonsterHealthScale(false);
        const float bossScale = MonsterHealthScale(true);
        std::array<std::array<unsigned, 3>, 3> present{};

        for (const Monster& monster : monsters)
        {
            const int x = monster.zoneX - centerX + 1;
            const int y = monster.zoneY - centerY + 1;
            if (x >= 0 && x < 3 && y >= 0 && y < 3)
            {
                present[x][y] |= 1u << monster.slot;
            }
        }

        for (int zx = centerX - 1; zx <= centerX + 1; ++zx)
        {
            for (int zy = centerY - 1; zy <= centerY + 1; ++zy)
            {
                const auto arena = BossEncounterForZone(zx, zy);
                const int count = NormalSlots + (arena ? 1 : 0);
                const unsigned occupied = present[zx - centerX + 1][zy - centerY + 1];
                const unsigned required = (1u << count) - 1u;
                if ((occupied & required) == required)
                {
                    continue;
                }

                const int zoneLevel = ZoneLevel(zx, zy);
                std::array<Monster, NormalSlots + 1> group{};
                auto end = group.begin();
                for (int slot = 0; slot < count; ++slot)
                {
                    if (occupied & (1u << slot))
                    {
                        continue;
                    }
                    Monster& monster = *end++;
                    monster.id = MonsterId(zx, zy, slot);
                    monster.zoneX = zx;
                    monster.zoneY = zy;
                    monster.slot = slot;
                    monster.level = zoneLevel + adaptation;
                    PlaceMonster(monster, arena);
                    monster.maxHealth = MonsterBaseHealth(monster, zoneLevel)
                                        * (monster.boss ? bossScale : normalScale);
                    monster.health = monster.maxHealth;
                    monster.attackTimer = 1.0f;
                }

                if (std::any_of(group.begin(), end, [](const Monster& monster)
                                { return std::abs(monster.x) >= 1.0e7 || std::abs(monster.y) >= 1.0e7; }))
                {
                    continue;
                }

                if (monsters.size() + size_t(end - group.begin()) > MaximumMonsters)
                {
                    announcement =
                        L"프로토타입 지역 보존 한계에 도달했습니다. 기존 구역은 유지됩니다.";
                    return;
                }

                monsters.insert(monsters.end(), group.begin(), end);
                dirty = true;
            }
        }
    }

    int CombatWorld::ApplyLevelUps()
    {
        const int previousLevel = growth.level;
        while (growth.level < MaximumLevel && growth.xp >= RequiredXP())
        {
            growth.xp -= RequiredXP();
            ++growth.level;
        }

        if (growth.level >= MaximumLevel)
        {
            growth.level = MaximumLevel;
            growth.xp = 0;
        }

        return growth.level - previousLevel;
    }

    void CombatWorld::RestoreProgression()
    {
        ApplyLevelUps();
        RefreshMonsterStats();
    }

    void CombatWorld::UpdateLegacyMonsterPlacement()
    {
        monsters.erase(std::remove_if(monsters.begin(), monsters.end(), [](const Monster& monster)
                                      {
                                          return monster.boss
                                                 && !IsSenderZone(monster.zoneX, monster.zoneY);
                                      }),
                       monsters.end());

        for (Monster& monster : monsters)
        {
            if (monster.boss)
            {
                continue;
            }

            const double remaining = static_cast<double>(monster.health) / monster.maxHealth;
            PlaceMonster(monster, std::nullopt);
            monster.maxHealth = MonsterBaseHealth(monster, ZoneLevel(monster.zoneX, monster.zoneY));
            monster.health = static_cast<float>(remaining * monster.maxHealth);
        }
    }

    void CombatWorld::UpdateLegacyBossEncounters()
    {
        for (Monster& monster : monsters)
        {
            if (monster.boss)
            {
                if (monster.health <= 0)
                {
                    growth.senderDefeated = true;
                    monster.health = monster.maxHealth;
                    monster.attackTimer = 1.0f;
                    monster.telegraph = 0;
                    monster.x = monster.homeX;
                    monster.y = monster.homeY;
                }
                continue;
            }

            if (!IsSenderZone(monster.zoneX, monster.zoneY)
                && BossEncounterForZone(monster.zoneX, monster.zoneY))
            {
                const auto offset = HomeOffset(monster.zoneX, monster.zoneY, monster.slot);
                monster.x = monster.homeX = monster.zoneX * double(CombatZoneSize) + offset.x;
                monster.y = monster.homeY = monster.zoneY * double(CombatZoneSize) + offset.y;
            }
        }
    }

    void CombatWorld::AddExperience(int amount)
    {
        if (amount <= 0)
        {
            return;
        }

        const float previousMaximum = Stats().maxHealth;
        growth.xp = AddBounded(growth.xp, amount);
        const int levelsGained = ApplyLevelUps();
        if (levelsGained > 0)
        {
            RefreshMonsterStats();
            health =
                std::min(Stats().maxHealth, health + Stats().maxHealth - previousMaximum + 20.0f);
            announcement = L"공명 레벨 " + std::to_wstring(growth.level)
                           + L" · 위력·공격 속도·생명력 증가 · 루미아 위험도 +"
                           + std::to_wstring(levelsGained);
        }
        dirty = true;
    }

    void CombatWorld::DropLoot(double x, double y, int kind, int amount)
    {
        if (drops.size() >= MaximumDrops)
        {
            announcement =
                L"프로토타입 아이템 보존 한계에 도달했습니다. 남겨진 아이템을 먼저 수집해주세요.";
            return;
        }
        if (nextDropId == (std::numeric_limits<uint64_t>::max)())
        {
            announcement = L"아이템 기록 한계에 도달했습니다. 기존 아이템은 보존됩니다.";
            return;
        }

        LootDrop drop;
        drop.id = nextDropId++;
        drop.x = x;
        drop.y = y;
        drop.kind = kind;
        drop.amount = amount;
        drops.push_back(drop);
        dirty = true;
    }

    void CombatWorld::Defeat(Monster& monster)
    {
        monster.health = 0.0f;
        monster.telegraph = 0.0f;
        monster.attackTimer = 0.0f;
        monster.respawnTimer = monster.boss ? BossRespawnSeconds : 25.0f;
        growth.kills = AddBounded(growth.kills, 1);
        const int zoneLevel = ZoneLevel(monster.zoneX, monster.zoneY);
        const auto& definition = Definition(monster.kind);
        const int baseExperience = definition.experience + monster.level * (monster.boss ? 10 : 3);
        constexpr int BonusCapLevels = 20;
        constexpr int BonusPercentPerLevel = 5;
        const int levelGap = std::clamp(monster.level - growth.level, 0, BonusCapLevels);
        const int experience =
            baseExperience + baseExperience * levelGap * BonusPercentPerLevel / 100;
        const int fragments = definition.fragments + zoneLevel * (monster.boss ? 4 : 1);
        const auto experienceNotice = L"공명 경험 +" + std::to_wstring(experience);
        const int previousLevel = growth.level;
        announcement = MonsterName(monster.kind) + L" 정화 · " + experienceNotice;
        AddExperience(experience);
        const bool levelUp = previousLevel != growth.level;
        if (levelUp)
        {
            announcement += L" · " + experienceNotice;
        }
        DropLoot(monster.x, monster.y, 0, fragments);

        if (monster.boss)
        {
            growth.bosses = AddBounded(growth.bosses, 1);
            if (monster.kind == LastTransmitterKind)
            {
                growth.senderDefeated = true;
            }
            DropLoot(monster.x + 0.3, monster.y - 0.2, 1, 1);
            DropLoot(monster.x - 0.3, monster.y + 0.2, 2, 35);
            if (!levelUp)
            {
                announcement = MonsterName(monster.kind) + L" 정화 · " + experienceNotice
                               + L" · 공명핵을 회수할 수 있습니다.";
            }
        }
        else if (monster.id % 3 == 0)
        {
            DropLoot(monster.x + 0.2, monster.y, 2, 18);
        }
        dirty = true;
    }

    bool CombatWorld::Upgrade(int index)
    {
        const int cost = UpgradeCost(index);
        if (index == 1)
        {
            if (growth.focusRank >= 30 || growth.fragments < cost)
            {
                announcement = growth.focusRank >= 30
                                   ? L"잔향탄 조율이 최대 단계입니다."
                                   : L"잔향탄 조율 강화에 기억 파편 " + std::to_wstring(cost)
                                         + L"개가 필요합니다.";
                return false;
            }
            growth.fragments -= cost;
            ++growth.focusRank;
            RefreshMonsterStats();
            announcement = L"잔향탄 조율 강화 · 위력·공격 속도 증가 · 루미아 위험도 +1";
        }
        else if (index == 2)
        {
            if (growth.magnetRank >= 12 || growth.fragments < cost)
            {
                announcement = growth.magnetRank >= 12
                                   ? L"공명 인력이 최대 단계입니다."
                                   : L"공명 인력 강화에 기억 파편 " + std::to_wstring(cost)
                                         + L"개가 필요합니다.";
                return false;
            }
            growth.fragments -= cost;
            ++growth.magnetRank;
            announcement = L"공명 인력 강화 · 기억 파편과 공명핵을 더 먼 곳에서 끌어옵니다.";
        }
        else if (index == 3)
        {
            if (growth.vitalityRank >= 20 || growth.cores < cost)
            {
                announcement =
                    growth.vitalityRank >= 20
                        ? L"기억 그릇이 최대 단계입니다."
                        : L"기억 그릇 강화에 공명핵 " + std::to_wstring(cost) + L"개가 필요합니다.";
                return false;
            }
            growth.cores -= cost;
            ++growth.vitalityRank;
            RefreshMonsterStats();
            health = std::min(Stats().maxHealth, health + 15.0f);
            announcement = L"기억 그릇 강화 · 최대 생명력 +15 · 루미아 위험도 +1";
        }
        else
        {
            return false;
        }

        dirty = true;
        return true;
    }

    void CombatWorld::OnRealmChanged()
    {
        projectiles.clear();
        bossPulses.clear();
        targetId = 0;
        shotCooldown = 0.0f;
        invulnerability = 0.0f;
        pickupFlash = 0.0f;
        announcement.clear();
        deathReported = false;
    }

    void CombatWorld::ResetAfterDeath()
    {
        OnRealmChanged();
        health = Stats().maxHealth;
        invulnerability = 2.0f;
        dirty = true;
    }

    CombatOutcome CombatWorld::Update(double dt,
                                      double playerX,
                                      double playerY,
                                      bool guarding,
                                      NpcWorld* residents)
    {
        CombatOutcome outcome;
        announcement.clear();
        if (!std::isfinite(dt) || !std::isfinite(playerX) || !std::isfinite(playerY))
        {
            return outcome;
        }

        dt = std::clamp(dt, 0.0, 0.1);
        if (health <= 0.0f)
        {
            if (!deathReported)
            {
                deathReported = true;
                outcome.playerDied = true;
                outcome.changed = true;
            }
            return outcome;
        }

        for (auto& pulse : bossPulses)
        {
            pulse.remaining -= static_cast<float>(dt);
        }
        bossPulses.erase(std::remove_if(bossPulses.begin(), bossPulses.end(),
                                        [](const BossPulse& pulse) { return pulse.remaining <= 0; }),
                         bossPulses.end());

        const size_t originalMonsters = monsters.size();
        EnsureNearbyZones(playerX, playerY);
        outcome.changed = monsters.size() != originalMonsters;
        const CombatStats stats = Stats();
        shotCooldown = std::max(0.0f, shotCooldown - float(dt));
        invulnerability = std::max(0.0f, invulnerability - float(dt));
        pickupFlash = std::max(0.0f, pickupFlash - float(dt));

        Monster* target = nullptr;
        double nearest = stats.range;
        const Npc* enemy = residents ? residents->Enemy() : nullptr;
        if (!enemy)
        {
            for (Monster& monster : monsters)
            {
                if (monster.health <= 0.0f)
                {
                    continue;
                }
                const double distance = Distance(playerX, playerY, monster.x, monster.y);
                if (distance <= nearest)
                {
                    target = &monster;
                    nearest = distance;
                }
            }
        }
        targetId = target ? target->id : 0;
        const bool npcInRange =
            enemy && Distance(playerX, playerY, enemy->x, enemy->y) <= stats.range;

        if ((target || npcInRange) && shotCooldown <= 0.0f)
        {
            Projectile projectile;
            projectile.id = nextProjectileId++;
            projectile.x = projectile.previousX = playerX;
            projectile.y = projectile.previousY = playerY;
            projectile.targetId = npcInRange ? enemy->id : target->id;
            projectile.npcTarget = npcInRange;
            projectile.damage = stats.damage;
            projectile.life = 2.0f;
            projectile.trail.push_back({playerX, playerY});
            projectiles.push_back(projectile);
            shotCooldown = stats.cooldown;
            ++outcome.shotsFired;
        }

        for (auto projectile = projectiles.begin(); projectile != projectiles.end();)
        {
            Monster* destination = nullptr;
            const Npc* resident = nullptr;
            if (projectile->npcTarget)
            {
                const Npc* active = residents ? residents->Enemy() : nullptr;
                if (active && active->id == projectile->targetId)
                {
                    resident = active;
                }
            }
            else
            {
                const auto found = std::find_if(monsters.begin(),
                                                monsters.end(),
                                                [&](const Monster& monster)
                                                {
                                                    return monster.id == projectile->targetId;
                                                });
                if (found != monsters.end() && found->health > 0)
                {
                    destination = &*found;
                }
            }
            projectile->life -= float(dt);
            projectile->age += float(dt);
            if (projectile->life <= 0.0f || (!destination && !resident))
            {
                projectile = projectiles.erase(projectile);
                continue;
            }

            projectile->previousX = projectile->x;
            projectile->previousY = projectile->y;
            const double aimX = resident ? resident->x : destination->x;
            const double aimY = resident ? resident->y : destination->y;
            const double distance = Distance(projectile->x, projectile->y, aimX, aimY);
            const double travel = dt * 12.0;
            if (distance <= travel + 0.2)
            {
                if (resident)
                {
                    if (residents->DamageEnemy(resident->id, projectile->damage, announcement))
                    {
                        outcome.changed = true;
                    }
                    projectile = projectiles.erase(projectile);
                    continue;
                }
                const bool lethal = destination->health <= projectile->damage;
                const size_t dropCount = destination->boss ? 3 : (destination->id % 3 == 0 ? 2 : 1);
                if (lethal
                    && (drops.size() + dropCount > MaximumDrops
                        || nextDropId > (std::numeric_limits<uint64_t>::max)() - dropCount))
                {
                    // Preserve earned rewards: wait for storage space rather than killing an
                    // enemy and silently discarding its guaranteed drop.
                    announcement =
                        L"남겨진 아이템을 먼저 수집해주세요. 드랍을 보존하기 위해 정화를 잠시 멈춥니다.";
                    projectile = projectiles.erase(projectile);
                    continue;
                }
                destination->health = std::max(0.0f, destination->health - projectile->damage);
                dirty = true;
                if (destination->health <= 0.0f)
                {
                    Defeat(*destination);
                    outcome.changed = true;
                }
                projectile = projectiles.erase(projectile);
            }
            else
            {
                projectile->x += (aimX - projectile->x) / distance * travel;
                projectile->y += (aimY - projectile->y) / distance * travel;
                RecordProjectileTrail(*projectile);
                ++projectile;
            }
        }

        auto hurtPlayer = [&](float damage)
        {
            if (invulnerability > 0.0f || Distance(playerX, playerY, 0.0, 0.0) < ResonanceHubRadius)
            {
                return;
            }
            health = std::max(0.0f, health - damage * (guarding ? 0.35f : 1.0f));
            invulnerability = 0.65f;
            dirty = true;
        };

        const auto playerRegion = RegionAt(playerX, playerY);
        for (Monster& monster : monsters)
        {
            const double distance = Distance(playerX, playerY, monster.x, monster.y);
            if (monster.health <= 0.0f)
            {
                if (monster.respawnTimer > 0.0f && (monster.boss || distance <= MonsterSimulationRadius))
                {
                    monster.respawnTimer = std::max(0.0f, monster.respawnTimer - float(dt));
                    dirty = true;
                    if (monster.respawnTimer <= 0.0f)
                    {
                        monster.health = monster.maxHealth;
                        monster.x = monster.homeX;
                        monster.y = monster.homeY;
                        monster.attackTimer = 1.0f;
                        outcome.changed = true;
                    }
                }
                continue;
            }
            if (distance > MonsterSimulationRadius)
            {
                continue;
            }

            if (monster.attackTimer > 0.0f)
            {
                monster.attackTimer = std::max(0.0f, monster.attackTimer - float(dt));
                dirty = true;
            }

            if (monster.boss)
            {
                const auto& attack = BossAttack(monster.kind);
                if (monster.telegraph <= 0.0f)
                {
                    if (monster.attackTimer <= 0.0f && distance < attack.radius + 1.2)
                    {
                        monster.telegraph = attack.windup;
                        dirty = true;
                    }
                }
                else
                {
                    monster.telegraph = std::max(0.0f, monster.telegraph - float(dt));
                    dirty = true;
                    if (monster.telegraph <= 0.0f)
                    {
                        bossPulses.push_back({monster.x, monster.y, BossPulse::Duration, monster.kind});
                        if (distance >= attack.safeRadius && distance < attack.radius)
                        {
                            hurtPlayer(MonsterAttackDamage(monster));
                        }
                        monster.attackTimer = attack.cooldown;
                    }
                    continue;
                }
            }
            else if (distance < 0.8 && monster.attackTimer <= 0.0f)
            {
                hurtPlayer(MonsterAttackDamage(monster));
                monster.attackTimer = 1.1f;
                dirty = true;
            }

            double destinationX = monster.homeX;
            double destinationY = monster.homeY;
            const double homeDistance =
                Distance(monster.x, monster.y, monster.homeX, monster.homeY);
            const auto homeRegion = RegionAt(monster.homeX, monster.homeY);
            if (monster.telegraph > 0.0f)
            {
                continue;
            }
            if (distance < 6.0 && homeDistance < 6.0 && playerRegion == homeRegion)
            {
                destinationX = playerX;
                destinationY = playerY;
            }

            const double remaining = Distance(monster.x, monster.y, destinationX, destinationY);
            if (remaining > 0.55)
            {
                const double speed = Definition(monster.kind).speed;
                const double step = std::min(remaining, dt * speed);
                const double nextX = monster.x + (destinationX - monster.x) / remaining * step;
                const double nextY = monster.y + (destinationY - monster.y) / remaining * step;
                const bool returning = destinationX == monster.homeX && destinationY == monster.homeY;
                if (Distance(nextX, nextY, 0.0, 0.0) >= ResonanceHubRadius
                    && (returning || (RegionAt(nextX, nextY) == homeRegion
                                      && !NearLumiaQuestAnchor(nextX, nextY)
                                      && (!monster.boss
                                          || Distance(nextX, nextY, monster.homeX, monster.homeY) < 2.8))))
                {
                    monster.x = nextX;
                    monster.y = nextY;
                    dirty = true;
                }
            }
        }

        if (residents && health > 0.0f)
        {
            const float damage = residents->Counterattack(dt, playerX, playerY, invulnerability <= 0);
            if (damage > 0.0f)
            {
                hurtPlayer(damage);
            }
        }

        if (health <= 0.0f)
        {
            deathReported = true;
            outcome.playerDied = true;
            outcome.changed = true;
            projectiles.clear();
            return outcome;
        }

        int collectedFragments = 0;
        int collectedCores = 0;
        int collectedHealing = 0;
        for (auto drop = drops.begin(); drop != drops.end();)
        {
            const double distance = Distance(playerX, playerY, drop->x, drop->y);
            if (distance > stats.pickupRadius)
            {
                ++drop;
                continue;
            }

            const double speed = 5.0 + 12.0 * (1.0 - distance / stats.pickupRadius);
            const double travel = speed * dt;
            if (distance <= std::max(0.3, travel))
            {
                if (drop->kind == 0)
                {
                    growth.fragments = AddBounded(growth.fragments, drop->amount);
                    collectedFragments = AddBounded(collectedFragments, drop->amount);
                }
                else if (drop->kind == 1)
                {
                    growth.cores = AddBounded(growth.cores, drop->amount);
                    collectedCores = AddBounded(collectedCores, drop->amount);
                }
                else
                {
                    health = std::min(Stats().maxHealth, health + drop->amount);
                    collectedHealing = AddBounded(collectedHealing, drop->amount);
                }
                drop = drops.erase(drop);
                outcome.changed = true;
                pickupFlash = 1.0f;
                dirty = true;
            }
            else
            {
                drop->x += (playerX - drop->x) / distance * travel;
                drop->y += (playerY - drop->y) / distance * travel;
                dirty = true;
                ++drop;
            }
        }

        if (collectedFragments > 0 || collectedCores > 0 || collectedHealing > 0)
        {
            const bool levelUp = announcement.find(L"공명 레벨") != std::wstring::npos;
            if (!levelUp)
            {
                announcement = L"자동 수집 · 기억 파편 +" + std::to_wstring(collectedFragments)
                               + L"  공명핵 +" + std::to_wstring(collectedCores);
                if (collectedHealing > 0)
                {
                    announcement += L"  회복 잔광 +" + std::to_wstring(collectedHealing);
                }
            }
        }
        return outcome;
    }
} // namespace echo
