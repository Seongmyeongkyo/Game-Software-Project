#include "stdafx.h"
#include "GameState.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

namespace
{
    const size_t MaxEchoes = 100000;
    const size_t MaxDiscoveries = 250000;
    const size_t MaxMonsters = 100000;
    const size_t MaxLootDrops = 250000;
    const LONGLONG MaxSaveBytes = 64LL * 1024LL * 1024LL;

    // These bit assignments are part of the save file format.
    constexpr uint64_t CityNpcContactBit(echo::QuestTarget target)
    {
        using echo::QuestTarget;
        switch (target)
        {
        case QuestTarget::Sea:
            return 1ULL << 0;
        case QuestTarget::Mion:
            return 1ULL << 1;
        case QuestTarget::Yunseo:
            return 1ULL << 2;
        case QuestTarget::Ihyeon:
            return 1ULL << 3;
        default:
            return 0;
        }
    }

    uint64_t CityNpcContactMask()
    {
        uint64_t mask = 0;
        for (const auto* npc : echo::CityNpcAnchors())
        {
            mask |= CityNpcContactBit(npc->target);
        }
        return mask;
    }

    std::wstring SaveDirectory()
    {
        std::vector<wchar_t> path(32768, L'\0');
        const DWORD length =
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0 || length >= path.size())
        {
            return std::wstring();
        }
        std::wstring directory(path.data(), length);
        const size_t slash = directory.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
        {
            return std::wstring();
        }
        return directory.substr(0, slash + 1) + L"Saves";
    }

    bool ValidCoordinate(double value)
    {
        // Prototype tiles currently use 32-bit cell coordinates. This is a numeric
        // safety limit for this renderer, not a final boundary for the game world.
        return std::isfinite(value) && std::abs(value) < 1.0e7;
    }

    bool ValidProfile(float protection, float aggression, float curiosity)
    {
        const float sum = protection + aggression + curiosity;
        return std::isfinite(protection) && std::isfinite(aggression) && std::isfinite(curiosity)
               && protection >= 0.0f && protection <= 1.0f && aggression >= 0.0f
               && aggression <= 1.0f && curiosity >= 0.0f && curiosity <= 1.0f && sum > 0.99f
               && sum < 1.01f;
    }

    bool ValidTimer(float value, float maximum)
    {
        return std::isfinite(value) && value >= 0.0f && value <= maximum;
    }

    uint64_t MonsterIdentity(int zoneX, int zoneY, int slot)
    {
        auto zigzag = [](int coordinate)
        {
            const int64_t value = coordinate;
            return static_cast<uint64_t>(value >= 0 ? value * 2 : -value * 2 - 1);
        };

        return (zigzag(zoneX) << 25) | (zigzag(zoneY) << 3) | static_cast<uint64_t>(slot + 1);
    }

    enum class MonsterStatsFormat
    {
        RegionBase,
        Scaled
    };

    constexpr int SaveVersion = 7;

    bool ValidCombat(const echo::CombatWorld& combat, MonsterStatsFormat format,
                     int version = SaveVersion)
    {
        const auto& growth = combat.growth;
        auto validCounter = [](int value)
        {
            return value >= 0 && value <= 1000000000;
        };

        if (growth.level < 1 || growth.level > 1000 || !validCounter(growth.xp)
            || !validCounter(growth.fragments) || !validCounter(growth.cores)
            || !validCounter(growth.kills) || !validCounter(growth.bosses)
            || growth.bosses > growth.kills || growth.focusRank < 0 || growth.focusRank > 30
            || growth.magnetRank < 0 || growth.magnetRank > 12 || growth.vitalityRank < 0
            || growth.vitalityRank > 20 || combat.monsters.size() > MaxMonsters
            || combat.drops.size() > MaxLootDrops || combat.nextDropId == 0
            || combat.nextDropId == (std::numeric_limits<uint64_t>::max)())
        {
            return false;
        }

        const bool scaled = format == MonsterStatsFormat::Scaled;
        const int levelOffset = growth.level - 1;
        // Earlier saves may contain enough earned XP to level up under the lower thresholds.
        const int previousRequiredXP = 40 + 20 * growth.level + 3 * levelOffset * levelOffset;
        const int requiredXP = scaled ? combat.RequiredXP() : previousRequiredXP;
        if ((growth.level == 1000 && growth.xp != 0)
            || (growth.level < 1000 && growth.xp >= requiredXP) || !std::isfinite(combat.health)
            || combat.health < 0.0f || combat.health > combat.Stats().maxHealth)
        {
            return false;
        }

        std::set<uint64_t> monsterIds;
        const int adaptation = scaled ? combat.MonsterLevelBonus() : 0;
        const float normalScale = scaled ? combat.MonsterHealthScale(false) : 1.0f;
        const float bossScale = scaled ? combat.MonsterHealthScale(true) : 1.0f;

        for (const auto& monster : combat.monsters)
        {
            const int zoneLevel = echo::CombatWorld::ZoneLevel(monster.zoneX, monster.zoneY);
            if (monster.zoneX < -833334 || monster.zoneX > 833334 || monster.zoneY < -833334
                || monster.zoneY > 833334 || monster.slot < 0 || monster.slot > echo::BossMonsterSlot
                || monster.kind < 0 || monster.kind >= echo::MonsterKindCount
                || monster.boss != (monster.slot == echo::BossMonsterSlot)
                || (!monster.boss && echo::CombatWorld::MonsterModelKind(monster.kind) != monster.kind)
                || (!monster.boss && monster.kind == echo::LastTransmitterKind)
                || (version < 6 && monster.kind > echo::LastTransmitterKind)
                || monster.id != MonsterIdentity(monster.zoneX, monster.zoneY, monster.slot)
                || !monsterIds.insert(monster.id).second || monster.level != zoneLevel + adaptation
                || !ValidCoordinate(monster.x) || !ValidCoordinate(monster.y)
                || !ValidCoordinate(monster.homeX) || !ValidCoordinate(monster.homeY)
                || !std::isfinite(monster.maxHealth) || !std::isfinite(monster.health)
                || monster.health < 0.0f || monster.health > monster.maxHealth
                || !ValidTimer(monster.respawnTimer, monster.boss ? echo::BossRespawnSeconds : 25.0f)
                || !ValidTimer(monster.attackTimer, 4.0f)
                || !ValidTimer(monster.telegraph, echo::CombatWorld::BossAttack(monster.kind).windup))
            {
                return false;
            }

            if (monster.boss)
            {
                if (version < 7)
                {
                    if (monster.kind != echo::LastTransmitterKind || monster.respawnTimer != 0.0f
                        || (version == 6 && !echo::CombatWorld::IsSenderZone(monster.zoneX, monster.zoneY)))
                    {
                        return false;
                    }
                }
                else
                {
                    const auto arena = echo::CombatWorld::BossEncounterForZone(monster.zoneX, monster.zoneY);
                    if (!arena || arena->kind != monster.kind || arena->x != monster.homeX
                        || arena->y != monster.homeY)
                    {
                        return false;
                    }
                }
            }

            const float expectedHealth = echo::CombatWorld::MonsterBaseHealth(monster, zoneLevel)
                                         * (monster.boss ? bossScale : normalScale);

            if (monster.maxHealth != expectedHealth)
            {
                return false;
            }
        }

        std::set<uint64_t> dropIds;

        for (const auto& drop : combat.drops)
        {
            if (drop.id == 0 || drop.id >= combat.nextDropId || !dropIds.insert(drop.id).second
                || !ValidCoordinate(drop.x) || !ValidCoordinate(drop.y) || drop.kind < 0
                || drop.kind > 2 || drop.amount <= 0 || drop.amount > 1000000)
            {
                return false;
            }
        }

        return true;
    }

    bool ValidQuests(const echo::QuestState& quests)
    {
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::setprecision(17);
        quests.Write(output);
        std::istringstream input(output.str());
        input.imbue(std::locale::classic());
        echo::QuestState checked;

        if (!checked.Read(input))
        {
            return false;
        }

        input >> std::ws;
        return input.eof();
    }

    void WriteCombat(std::ostream& output, const echo::CombatWorld& combat)
    {
        const auto& growth = combat.growth;
        output << "COMBAT " << growth.level << ' ' << growth.xp << ' ' << growth.fragments << ' '
               << growth.cores << ' ' << growth.focusRank << ' ' << growth.magnetRank << ' '
               << growth.vitalityRank << ' ' << growth.kills << ' ' << growth.bosses << ' '
               << combat.health << ' ' << combat.nextDropId << ' ' << int(growth.senderDefeated) << '\n';
        output << "MONSTERS " << combat.monsters.size() << '\n';

        for (const auto& monster : combat.monsters)
        {
            // Store regional stats so player growth can be reapplied when loading old or new saves.
            const int zoneLevel = echo::CombatWorld::ZoneLevel(monster.zoneX, monster.zoneY);
            const float baseHealth = echo::CombatWorld::MonsterBaseHealth(monster, zoneLevel);
            const double savedHealth =
                static_cast<double>(monster.health) / monster.maxHealth * baseHealth;
            output << monster.id << ' ' << monster.zoneX << ' ' << monster.zoneY << ' '
                   << monster.slot << ' ' << monster.kind << ' ' << zoneLevel << ' '
                   << (monster.boss ? 1 : 0) << ' ' << monster.x << ' ' << monster.y << ' '
                   << monster.homeX << ' ' << monster.homeY << ' ' << savedHealth << ' '
                   << baseHealth << ' ' << monster.respawnTimer << ' ' << monster.attackTimer << ' '
                   << monster.telegraph << '\n';
        }

        output << "LOOT " << combat.drops.size() << '\n';

        for (const auto& drop : combat.drops)
        {
            output << drop.id << ' ' << drop.x << ' ' << drop.y << ' ' << drop.kind << ' '
                   << drop.amount << '\n';
        }
    }

    bool ReadCombat(std::istream& input, echo::CombatWorld& combat, int version)
    {
        std::string token;
        auto& growth = combat.growth;
        bool valid = static_cast<bool>(input >> token) && token == "COMBAT"
                     && static_cast<bool>(input >> growth.level >> growth.xp >> growth.fragments
                                          >> growth.cores >> growth.focusRank >> growth.magnetRank
                                          >> growth.vitalityRank >> growth.kills >> growth.bosses
                                          >> combat.health >> combat.nextDropId);
        if (valid && version >= 7)
        {
            int senderDefeated = 0;
            valid = static_cast<bool>(input >> senderDefeated) && (senderDefeated == 0 || senderDefeated == 1);
            growth.senderDefeated = senderDefeated == 1;
        }
        size_t monsterCount = 0;
        valid = valid && static_cast<bool>(input >> token >> monsterCount) && token == "MONSTERS"
                && monsterCount <= MaxMonsters;

        if (valid)
        {
            combat.monsters.reserve(monsterCount);
        }

        for (size_t i = 0; valid && i < monsterCount; ++i)
        {
            echo::Monster monster{};
            int boss = 0;
            valid = static_cast<bool>(input >> monster.id >> monster.zoneX >> monster.zoneY
                                      >> monster.slot >> monster.kind >> monster.level >> boss
                                      >> monster.x >> monster.y >> monster.homeX >> monster.homeY
                                      >> monster.health >> monster.maxHealth >> monster.respawnTimer
                                      >> monster.attackTimer >> monster.telegraph)
                    && (boss == 0 || boss == 1);
            monster.boss = boss == 1;

            if (valid)
            {
                combat.monsters.push_back(monster);
            }
        }

        size_t dropCount = 0;
        valid = valid && static_cast<bool>(input >> token >> dropCount) && token == "LOOT"
                && dropCount <= MaxLootDrops;

        if (valid)
        {
            combat.drops.reserve(dropCount);
        }

        for (size_t i = 0; valid && i < dropCount; ++i)
        {
            echo::LootDrop drop{};
            valid =
                static_cast<bool>(input >> drop.id >> drop.x >> drop.y >> drop.kind >> drop.amount);

            if (valid)
            {
                combat.drops.push_back(drop);
            }
        }

        if (!valid || !ValidCombat(combat, MonsterStatsFormat::RegionBase, version))
        {
            return false;
        }

        if (version < 6)
        {
            combat.UpdateLegacyMonsterPlacement();
        }
        if (version < 7)
        {
            combat.UpdateLegacyBossEncounters();
        }
        combat.RestoreProgression();
        return true;
    }

    std::wstring BackupSuffix()
    {
        SYSTEMTIME time;
        GetLocalTime(&time);
        std::wostringstream name;
        name << L".unreadable_" << std::setfill(L'0') << std::setw(4) << time.wYear << std::setw(2)
             << time.wMonth << std::setw(2) << time.wDay << L"_" << std::setw(2) << time.wHour
             << std::setw(2) << time.wMinute << std::setw(2) << time.wSecond << L"_" << std::setw(3)
             << time.wMilliseconds << L"_" << GetCurrentProcessId() << L".bak";
        return name.str();
    }
} // namespace

namespace echo
{
    GameState::GameState(bool loadSaved)
        : message(L"2050년, 현실의 하루와 루미아의 모험이 시작됩니다.")
    {
        if (loadSaved)
        {
            Load();
        }
        const std::wstring startupMessage = message;
        UpdateQuests(0.0);
        message = startupMessage;
    }

    void GameState::NormalizeProfile()
    {
        protection = std::max(0.0f, protection);
        aggression = std::max(0.0f, aggression);
        curiosity = std::max(0.0f, curiosity);
        const float total = protection + aggression + curiosity;
        if (total > 0.00001f)
        {
            protection /= total;
            aggression /= total;
            curiosity /= total;
        }
        else
        {
            protection = 0.4f;
            aggression = 0.2f;
            curiosity = 0.4f;
        }
    }

    void GameState::Update(double elapsed, float moveX, float moveY, bool sprint)
    {
        if (!std::isfinite(elapsed) || !std::isfinite(moveX) || !std::isfinite(moveY))
        {
            return;
        }
        const double dt = std::clamp(elapsed, 0.0, .05);
        const double length =
            std::sqrt(static_cast<double>(moveX) * moveX + static_cast<double>(moveY) * moveY);
        if (length > 0.00001)
        {
            const double speed = realm == 1 ? combat.Stats().moveSpeed : 3.0;
            const double distance = speed * (sprint ? 1.8 : 1.0) * dt;
            const double nextX = x + (moveX / length) * distance;
            const double nextY = y + (moveY / length) * distance;
            if (ValidCoordinate(nextX) && ValidCoordinate(nextY))
            {
                x = nextX;
                y = nextY;
                travelled += distance;
                curiosity += static_cast<float>(distance * 0.002);
                NormalizeProfile();
            }
        }
        residents.Update(elapsed, realm == 1, x, y);
        const bool questsChanged = UpdateQuests(dt);
        saveTimer += dt;
        if (questsChanged || saveTimer >= 10.0)
        {
            saveTimer = 0.0;
            Save();
        }
    }

    void GameState::UpdateCombat(double dt, bool guarding)
    {
        if (realm != 1)
        {
            return;
        }

        const CombatOutcome outcome = combat.Update(dt, x, y, guarding, &residents);

        if (outcome.shotsFired > 0)
        {
            aggression += 0.002f * outcome.shotsFired;
            NormalizeProfile();
        }

        if (!combat.announcement.empty())
        {
            message = combat.announcement;
        }

        if (outcome.playerDied)
        {
            Die();
        }
        else
        {
            const bool questsChanged = UpdateQuests(0.0);

            if (outcome.changed || questsChanged)
            {
                Save();
            }
        }
    }

    bool GameState::ChallengeNpc(uint64_t id)
    {
        return realm == 1 && residents.Challenge(id, x, y, message);
    }

    bool GameState::TradeNpc(uint64_t id, unsigned option)
    {
        if (realm != 1 || !residents.Trade(id, option, x, y, combat.growth, message))
        {
            return false;
        }
        Save();
        return true;
    }

    bool GameState::UseRecoveryKit()
    {
        if (realm != 1 || !residents.UseKit(combat.health, combat.Stats().maxHealth, message))
        {
            return false;
        }
        Save();
        return true;
    }

    bool GameState::UpgradeResonance(int index)
    {
        if (realm != 1)
        {
            message = L"공명 성장은 루미아에서 진행할 수 있습니다.";
            return false;
        }

        const bool upgraded = combat.Upgrade(index);
        message = combat.announcement;

        if (upgraded)
        {
            Save();
        }

        return upgraded;
    }

    void GameState::SwitchRealm()
    {
        realm = realm == 0 ? 1 : 0;
        combat.OnRealmChanged();
        residents.EndConflict();
        residents.Update(0, realm == 1, x, y);
        message = realm == 1 ? L"루미아 접속 완료 · 현실에서 이어진 선택이 이곳에도 남습니다."
                             : L"현실 도시로 돌아왔습니다 · 루미아의 존재와 발견은 보존됩니다.";
        UpdateQuests(0.0);
        Save();
    }

    void GameState::Die()
    {
        if (echoes.size() >= MaxEchoes || nextEchoId >= (std::numeric_limits<int>::max)())
        {
            message = L"프로토타입 보존 용량에 도달해 사망 처리를 중단했습니다.";
            return;
        }
        NormalizeProfile();
        EchoLife life;
        life.id = nextEchoId++;
        life.x = x;
        life.y = y;
        life.protection = protection;
        life.aggression = aggression;
        life.curiosity = curiosity;
        echoes.push_back(life);
        ++deaths;
        // Keep the new life at the death position and return the player beside it,
        // rather than covering both silhouettes when the death occurred at the hub.
        x = -1.0;
        y = 1.0;
        if (std::hypot(life.x - x, life.y - y) < 1.2)
        {
            x = 1.0;
            y = -1.0;
        }
        combat.ResetAfterDeath();
        residents.EndConflict();
        residents.Update(0, realm == 1, x, y);
        message = L"하나의 죽음, 하나의 생명 · 유실체 #" + std::to_wstring(life.id)
                  + L"가 당신의 성향을 이어받아 루미아에 태어났습니다.";
        UpdateQuests(0.0);
        Save();
    }

    void GameState::Act(bool protect)
    {
        if (protect)
        {
            protection += 0.12f;
            message = L"보호 행동을 기록했습니다 · 다음 생명에 이 성향이 이어집니다.";
        }
        else
        {
            aggression += 0.12f;
            message = L"돌파 행동을 기록했습니다 · 다음 생명에 이 패턴이 이어집니다.";
        }
        NormalizeProfile();
        Save();
    }

    bool GameState::HasDiscovery(int worldRealm, int cx, int cy) const
    {
        for (const Discovery& discovery : discoveries)
        {
            if (discovery.realm == worldRealm && discovery.cellX == cx && discovery.cellY == cy)
            {
                return true;
            }
        }
        return false;
    }

    bool GameState::Discover(int worldRealm, int cx, int cy)
    {
        if ((worldRealm != 0 && worldRealm != 1) || HasDiscovery(worldRealm, cx, cy))
        {
            return false;
        }
        if (discoveries.size() >= MaxDiscoveries)
        {
            message = L"프로토타입 발견 기록 용량에 도달했습니다.";
            return false;
        }
        Discovery discovery;
        discovery.realm = worldRealm;
        discovery.cellX = cx;
        discovery.cellY = cy;
        discoveries.push_back(discovery);
        curiosity += 0.08f;
        NormalizeProfile();
        if (worldRealm == 1)
        {
            combat.AddExperience(12);
        }
        message = worldRealm == 0
                      ? L"현실의 숨겨진 흔적을 발견했습니다 · 이 발견은 세계에 남습니다."
                      : L"루미아의 잔향을 발견했습니다 · 이 장소와 발견 기록이 보존됩니다.";
        UpdateQuests(0.0);
        Save();
        return true;
    }

    void GameState::ApplyQuestReward(const QuestReward& reward)
    {
        constexpr int maximumCurrency = 1000000000;
        const int experience = std::clamp(reward.xp, 0, maximumCurrency);
        const int fragments = std::clamp(reward.fragments, 0, maximumCurrency);
        const int cores = std::clamp(reward.cores, 0, maximumCurrency);
        combat.AddExperience(experience);
        combat.growth.fragments += std::min(fragments, maximumCurrency - combat.growth.fragments);
        combat.growth.cores += std::min(cores, maximumCurrency - combat.growth.cores);

        if (experience > 0 || fragments > 0 || cores > 0)
        {
            combat.dirty = true;
        }
    }

    bool GameState::UpdateQuests(double dt)
    {
        QuestMetrics metrics;
        metrics.realm = realm;
        metrics.kills = combat.growth.kills;
        metrics.bosses = combat.growth.bosses;
        metrics.discoveries = static_cast<int>(discoveries.size());
        metrics.deaths = deaths;
        metrics.today = QuestState::CurrentDay();
        metrics.broadcasting = broadcasting;
        metrics.dt = dt;
        QuestReward reward;
        quests.notification.clear();
        const bool changed = quests.Update(metrics, reward);

        if (changed)
        {
            ApplyQuestReward(reward);

            if (!quests.notification.empty())
            {
                message = quests.notification;
            }
        }

        return changed;
    }

    void GameState::MeetCityNpc(QuestTarget target)
    {
        const uint64_t bit = CityNpcContactBit(target);
        if (realm == 0 && bit && !(metCityNpcs & bit))
        {
            metCityNpcs |= bit;
            Save();
        }
    }

    bool GameState::HasMetCityNpc(QuestTarget target) const
    {
        return (metCityNpcs & CityNpcContactBit(target)) != 0;
    }

    const QuestAnchor* GameState::TrackedCityNpc() const
    {
        if (realm != 0)
        {
            return nullptr;
        }

        const auto tracked = quests.Tracked();
        if (!tracked.complete && tracked.realm == 0)
        {
            for (const auto* npc : CityNpcAnchors())
            {
                if (npc->target == tracked.target)
                {
                    return npc;
                }
            }
        }
        return nullptr;
    }

    bool GameState::CompleteQuest(QuestTarget target, int choice)
    {
        const bool refreshed = UpdateQuests(0.0);
        QuestReward reward;
        quests.notification.clear();
        const bool completed = quests.Complete(target, choice, reward);

        if (completed)
        {
            ApplyQuestReward(reward);

            if (!quests.notification.empty())
            {
                message = quests.notification;
            }
        }

        if (completed || refreshed)
        {
            Save();
        }

        return completed;
    }

    bool GameState::RestartMainQuest()
    {
        if (!quests.CanRestartMain())
        {
            return false;
        }

        QuestState previous = quests;
        quests.RestartMain();
        if (!Save())
        {
            quests = std::move(previous);
            message = L"메인 퀘스트 재시작을 저장하지 못해 이전 진행을 유지했습니다.";
            return false;
        }

        message = L"메인 퀘스트를 처음부터 시작합니다 · ";
        if (realm == 1)
        {
            message += L"[TAB] 현실로 돌아가기 · ";
        }
        message += quests.Tracked().objective;
        return true;
    }

    bool GameState::ClaimDailyQuest(size_t index)
    {
        const bool refreshed = UpdateQuests(0.0);
        QuestReward reward;
        quests.notification.clear();
        const bool claimed = quests.ClaimDaily(index, reward);

        if (claimed)
        {
            ApplyQuestReward(reward);

            if (!quests.notification.empty())
            {
                message = quests.notification;
            }
        }

        if (claimed || refreshed)
        {
            Save();
        }

        return claimed;
    }

    std::wstring GameState::ProfileName() const
    {
        if (protection >= aggression && protection >= curiosity)
        {
            return L"보호자";
        }
        if (aggression >= curiosity)
        {
            return L"돌파자";
        }
        return L"탐험가";
    }

    bool GameState::Save()
    {
        if (saveBlocked)
        {
            message = L"기존 저장 파일 보호 중 · 파일을 보관하지 못해 자동 저장이 중지되었습니다.";
            return false;
        }
        const std::wstring directory = SaveDirectory();
        if (directory.empty()
            || (!CreateDirectoryW(directory.c_str(), nullptr)
                && GetLastError() != ERROR_ALREADY_EXISTS))
        {
            message = L"저장 폴더에 접근할 수 없습니다. 현재 진행은 메모리에 유지됩니다.";
            return false;
        }
        if (!ValidCoordinate(x) || !ValidCoordinate(y) || !std::isfinite(travelled)
            || travelled < 0.0 || (realm != 0 && realm != 1) || deaths < 0
            || static_cast<size_t>(deaths) != echoes.size() || echoes.size() > MaxEchoes
            || discoveries.size() > MaxDiscoveries
            || !ValidProfile(protection, aggression, curiosity)
            || !ValidCombat(combat, MonsterStatsFormat::Scaled) || !ValidQuests(quests)
            || !residents.Valid())
        {
            message = L"현재 상태 검증에 실패해 이전 저장 파일을 유지했습니다.";
            return false;
        }

        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::setprecision(17) << "ECHO_PROTO_SAVE " << SaveVersion << '\n'
               << "STATE " << realm << ' ' << x << ' ' << y << ' ' << travelled << ' ' << deaths
               << ' ' << protection << ' ' << aggression << ' ' << curiosity << ' '
               << (broadcasting ? 1 : 0) << ' ' << nextEchoId << '\n'
               << "ECHOES " << echoes.size() << '\n';
        std::set<int> ids;
        for (const EchoLife& life : echoes)
        {
            if (life.id <= 0 || life.id >= nextEchoId || !ids.insert(life.id).second
                || !ValidCoordinate(life.x) || !ValidCoordinate(life.y)
                || !ValidProfile(life.protection, life.aggression, life.curiosity))
            {
                message = L"유실체 기록 검증에 실패해 이전 저장 파일을 유지했습니다.";
                return false;
            }
            output << life.id << ' ' << life.x << ' ' << life.y << ' ' << life.protection << ' '
                   << life.aggression << ' ' << life.curiosity << '\n';
        }
        output << "DISCOVERIES " << discoveries.size() << '\n';
        std::set<std::tuple<int, int, int>> discoveryKeys;
        for (const Discovery& discovery : discoveries)
        {
            if ((discovery.realm != 0 && discovery.realm != 1)
                || !discoveryKeys
                        .insert(std::make_tuple(discovery.realm, discovery.cellX, discovery.cellY))
                        .second)
            {
                message = L"발견 기록 검증에 실패해 이전 저장 파일을 유지했습니다.";
                return false;
            }
            output << discovery.realm << ' ' << discovery.cellX << ' ' << discovery.cellY << '\n';
        }
        WriteCombat(output, combat);
        quests.Write(output);
        residents.Write(output);
        output << "CITY_CONTACTS " << metCityNpcs << '\n';
        output << "END\n";
        const std::string data = output.str();
        if (data.size() > static_cast<size_t>(MaxSaveBytes))
        {
            message = L"프로토타입 저장 용량을 초과해 이전 저장 파일을 유지했습니다.";
            return false;
        }
        const std::wstring destination = directory + L"\\prototype.save";
        const std::wstring temporary =
            destination + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        HANDLE file = CreateFileW(temporary.c_str(),
                                  GENERIC_WRITE,
                                  0,
                                  nullptr,
                                  CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL,
                                  nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            message = L"저장 파일을 열 수 없습니다. 현재 진행은 메모리에 유지됩니다.";
            return false;
        }
        DWORD written = 0;
        const bool writeSucceeded =
            WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
            && written == data.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (!writeSucceeded
            || !MoveFileExW(temporary.c_str(),
                            destination.c_str(),
                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(temporary.c_str());
            message = L"저장을 완료하지 못했습니다. 이전 저장 파일은 유지됩니다.";
            return false;
        }
        saveTimer = 0.0;
        combat.dirty = false;
        return true;
    }

    void GameState::PreserveUnreadableSave(const std::wstring& path)
    {
        const std::wstring backup = path + BackupSuffix();
        if (MoveFileExW(path.c_str(), backup.c_str(), MOVEFILE_WRITE_THROUGH))
        {
            saveBlocked = false;
            message = L"읽을 수 없는 이전 저장 파일을 .bak으로 보관했습니다. 새 기록을 시작합니다.";
        }
        else
        {
            saveBlocked = true;
            message = L"기존 저장 파일을 보호하기 위해 자동 저장을 중지했습니다.";
        }
    }

    bool GameState::Load()
    {
        const std::wstring directory = SaveDirectory();
        if (directory.empty())
        {
            saveBlocked = true;
            message = L"실행 경로를 확인하지 못해 저장을 중지했습니다.";
            return false;
        }
        const std::wstring path = directory + L"\\prototype.save";
        HANDLE file = CreateFileW(path.c_str(),
                                  GENERIC_READ,
                                  FILE_SHARE_READ,
                                  nullptr,
                                  OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL,
                                  nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            {
                saveBlocked = true;
                message = L"기존 저장 파일에 접근할 수 없어 자동 저장을 중지했습니다.";
            }
            return false;
        }
        LARGE_INTEGER size;
        if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > MaxSaveBytes)
        {
            CloseHandle(file);
            PreserveUnreadableSave(path);
            return false;
        }
        std::string data(static_cast<size_t>(size.QuadPart), '\0');
        DWORD read = 0;
        const bool readSucceeded =
            ReadFile(file, &data[0], static_cast<DWORD>(data.size()), &read, nullptr)
            && read == data.size();
        CloseHandle(file);
        if (!readSucceeded)
        {
            saveBlocked = true;
            message = L"저장 파일 읽기를 완료하지 못해 자동 저장을 중지했습니다.";
            return false;
        }

        std::istringstream input(data);
        input.imbue(std::locale::classic());
        std::string token;
        int version = 0;
        int savedRealm = 0;
        int savedDeaths = 0;
        int savedBroadcasting = 0;
        int savedNextId = 1;
        double savedX = 0.0;
        double savedY = 0.0;
        double savedTravelled = 0.0;
        float savedProtection = 0.0f;
        float savedAggression = 0.0f;
        float savedCuriosity = 0.0f;
        size_t echoCount = 0;
        size_t discoveryCount = 0;
        std::vector<EchoLife> savedEchoes;
        std::vector<Discovery> savedDiscoveries;
        CombatWorld savedCombat;
        QuestState savedQuests;
        NpcWorld savedResidents;
        uint64_t savedCityNpcs = 0;
        bool valid = static_cast<bool>(input >> token >> version) && token == "ECHO_PROTO_SAVE"
                     && (version >= 1 && version <= SaveVersion);
        valid = valid && static_cast<bool>(input >> token) && token == "STATE"
                && static_cast<bool>(input >> savedRealm >> savedX >> savedY >> savedTravelled
                                     >> savedDeaths >> savedProtection >> savedAggression
                                     >> savedCuriosity >> savedBroadcasting >> savedNextId);
        valid = valid && (savedRealm == 0 || savedRealm == 1) && ValidCoordinate(savedX)
                && ValidCoordinate(savedY) && std::isfinite(savedTravelled) && savedTravelled >= 0.0
                && savedDeaths >= 0 && savedNextId > 0
                && (savedBroadcasting == 0 || savedBroadcasting == 1)
                && ValidProfile(savedProtection, savedAggression, savedCuriosity);
        valid = valid && static_cast<bool>(input >> token >> echoCount) && token == "ECHOES"
                && echoCount <= MaxEchoes && echoCount == static_cast<size_t>(savedDeaths);
        std::set<int> ids;
        if (valid)
        {
            savedEchoes.reserve(echoCount);
        }
        for (size_t i = 0; valid && i < echoCount; ++i)
        {
            EchoLife life;
            valid = static_cast<bool>(input >> life.id >> life.x >> life.y >> life.protection
                                      >> life.aggression >> life.curiosity)
                    && life.id > 0 && life.id < savedNextId && ids.insert(life.id).second
                    && ValidCoordinate(life.x) && ValidCoordinate(life.y)
                    && ValidProfile(life.protection, life.aggression, life.curiosity);
            if (valid)
            {
                savedEchoes.push_back(life);
            }
        }
        valid = valid && static_cast<bool>(input >> token >> discoveryCount)
                && token == "DISCOVERIES" && discoveryCount <= MaxDiscoveries;
        std::set<std::tuple<int, int, int>> discoveryKeys;
        if (valid)
        {
            savedDiscoveries.reserve(discoveryCount);
        }
        for (size_t i = 0; valid && i < discoveryCount; ++i)
        {
            Discovery discovery;
            valid =
                static_cast<bool>(input >> discovery.realm >> discovery.cellX >> discovery.cellY)
                && (discovery.realm == 0 || discovery.realm == 1)
                && discoveryKeys
                       .insert(std::make_tuple(discovery.realm, discovery.cellX, discovery.cellY))
                       .second;
            if (valid)
            {
                savedDiscoveries.push_back(discovery);
            }
        }
        if (valid && version >= 2)
        {
            valid = ReadCombat(input, savedCombat, version);
        }

        if (valid && version >= 3)
        {
            valid = savedQuests.Read(input);
        }

        if (valid && version >= 4)
        {
            valid = savedResidents.Read(input);
        }

        if (valid && version >= 5)
        {
            valid = static_cast<bool>(input >> token >> savedCityNpcs) && token == "CITY_CONTACTS"
                    && (savedCityNpcs & ~CityNpcContactMask()) == 0;
        }
        else if (valid)
        {
            for (const auto* npc : CityNpcAnchors())
            {
                if (savedQuests.HasCompletedDialogueWith(npc->target))
                {
                    savedCityNpcs |= CityNpcContactBit(npc->target);
                }
            }
        }

        valid = valid && static_cast<bool>(input >> token) && token == "END";
        if (valid)
        {
            input >> std::ws;
            valid = input.eof();
        }
        if (!valid)
        {
            PreserveUnreadableSave(path);
            return false;
        }

        realm = savedRealm;
        x = savedX;
        y = savedY;
        travelled = savedTravelled;
        deaths = savedDeaths;
        protection = savedProtection;
        aggression = savedAggression;
        curiosity = savedCuriosity;
        broadcasting = savedBroadcasting != 0;
        nextEchoId = savedNextId;
        echoes.swap(savedEchoes);
        discoveries.swap(savedDiscoveries);
        combat = std::move(savedCombat);
        quests = std::move(savedQuests);
        residents = std::move(savedResidents);
        metCityNpcs = savedCityNpcs;
        residents.Update(0, realm == 1, x, y);
        combat.OnRealmChanged();
        combat.dirty = false;
        saveTimer = 0.0;
        saveBlocked = false;
        UpdateQuests(0.0);
        message = L"이전 여정을 이어갑니다 · 세계 기록과 퀘스트 진행이 보존되어 있습니다.";
        return true;
    }
} // namespace echo
