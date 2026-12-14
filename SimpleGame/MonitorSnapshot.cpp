#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "LocalMonitor.h"
#include "GameState.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace
{
    void JsonString(std::ostream& output, std::string_view text)
    {
        static constexpr char Hex[] = "0123456789abcdef";
        output << '"';
        for (unsigned char c : text)
        {
            switch (c)
            {
            case '"':
                output << "\\\"";
                break;
            case '\\':
                output << "\\\\";
                break;
            default:
                if (c < 0x20)
                {
                    output << "\\u00" << Hex[c >> 4] << Hex[c & 15];
                }
                else
                {
                    output << static_cast<char>(c);
                }
                break;
            }
        }
        output << '"';
    }

    std::string Utf8(std::wstring_view text)
    {
        const int length = WideCharToMultiByte(CP_UTF8,
                                               0,
                                               text.data(),
                                               static_cast<int>(text.size()),
                                               nullptr,
                                               0,
                                               nullptr,
                                               nullptr);
        std::string utf8(static_cast<size_t>(length), '\0');
        if (length > 0)
        {
            WideCharToMultiByte(CP_UTF8,
                                0,
                                text.data(),
                                static_cast<int>(text.size()),
                                utf8.data(),
                                length,
                                nullptr,
                                nullptr);
        }
        return utf8;
    }

    void JsonText(std::ostream& output, std::wstring_view text)
    {
        JsonString(output, Utf8(text));
    }

    bool NearbyMonster(const MonitorSnapshot& snapshot, const echo::Monster& monster)
    {
        return snapshot.inLumia
               && std::hypot(monster.x - snapshot.playerX, monster.y - snapshot.playerY)
                      <= echo::MonsterSimulationRadius;
    }

    std::string_view MonsterStatus(const echo::Monster& monster)
    {
        if (monster.health <= 0.0f)
        {
            return monster.respawnTimer > 0.0f ? "respawning" : "defeated";
        }
        return monster.boss && monster.telegraph > 0.0f ? "charging" : "alive";
    }

    std::string_view MonsterName(int kind)
    {
        static const auto names = []
        {
            std::array<std::string, echo::MonsterKindCount + 1> result;
            for (int index = 0; index < echo::MonsterKindCount; ++index)
            {
                result[index] = Utf8(echo::CombatWorld::MonsterName(index));
            }
            result.back() = Utf8(echo::CombatWorld::MonsterName(-1));
            return result;
        }();
        return kind >= 0 && kind < echo::MonsterKindCount ? names[kind] : names.back();
    }

    void WriteMonster(std::ostream& out,
                      const MonitorSnapshot& snapshot,
                      const echo::Monster& monster)
    {
        const auto status = MonsterStatus(monster);
        const bool nearby = NearbyMonster(snapshot, monster);
        const bool simulated = snapshot.combatRunning && status != "defeated"
                               && (nearby || (monster.boss && status == "respawning"));
        const bool targeted =
            snapshot.combatRunning && monster.health > 0.0f && monster.id == snapshot.targetId;
        out << "{\"id\":\"" << monster.id << "\",\"name\":";
        JsonString(out, MonsterName(monster.kind));
        out << ",\"region\":";
        JsonText(out, echo::CombatWorld::RegionName(
                          echo::CombatWorld::RegionAt(monster.homeX, monster.homeY)));
        out << ",\"kind\":" << monster.kind << ",\"boss\":" << monster.boss
            << ",\"level\":" << monster.level << ",\"status\":\"" << status << '"'
            << ",\"health\":" << monster.health << ",\"max_health\":" << monster.maxHealth
            << ",\"x\":" << monster.x << ",\"y\":" << monster.y << ",\"zone_x\":" << monster.zoneX
            << ",\"zone_y\":" << monster.zoneY << ",\"nearby\":" << nearby
            << ",\"simulated\":" << simulated << ",\"targeted\":" << targeted
            << ",\"respawn_seconds\":" << monster.respawnTimer
            << ",\"telegraph_seconds\":" << monster.telegraph << '}';
    }

    struct WorldCounts
    {
        size_t npcCount = 0;
        size_t residentCount = 0;
        size_t simulatedResidents = 0;
        size_t monsterRecords = 0;
        size_t aliveMonsters = 0;
        size_t nearbyMonsters = 0;
        size_t aliveBosses = 0;
        size_t discoveries = 0;
    };

    const char* Status(const echo::Npc& npc)
    {
        if (npc.defeated)
        {
            return "recovering";
        }
        if (npc.hostile || npc.rivalId)
        {
            return "combat";
        }
        return npc.moving ? "moving" : "working";
    }

    void WriteResident(std::ostream& out, const echo::GameState& state, const echo::Npc& npc)
    {
        out << "{\"id\":\"resident:" << npc.id << "\",\"kind\":\"resident\",\"name\":";
        JsonText(out, npc.name);
        out << ",\"job\":";
        JsonText(out, echo::NpcWorld::JobName(npc.job));
        out << ",\"goal\":";
        JsonText(out, echo::NpcWorld::Goal(npc.job));
        out << ",\"activity\":";
        JsonText(out, echo::NpcWorld::Activity(npc));
        const auto simulated = state.realm == 1 && state.residents.Find(npc.id) != nullptr;
        out << ",\"status\":\"" << Status(npc) << "\",\"simulated\":" << simulated
            << ",\"x\":" << npc.x << ",\"y\":" << npc.y << ",\"health\":" << npc.health
            << ",\"max_health\":" << npc.maxHealth << ",\"work_progress\":" << npc.workProgress
            << ",\"completed_routes\":" << npc.completedRoutes
            << ",\"recovery_seconds\":" << state.residents.RecoveryRemaining(npc.id);
        if (npc.rivalId)
        {
            out << ",\"duel_target\":\"resident:" << npc.rivalId << '"';
        }
        else if (npc.hostile)
        {
            out << ",\"duel_target\":\"player\"";
        }
        if (npc.castProgress >= 0 || npc.skillFlash > 0)
        {
            out << ",\"active_skill\":";
            JsonText(out, echo::NpcWorld::SkillName(npc.job));
        }
        if (npc.job == echo::NpcJob::Merchant)
        {
            const auto stock = state.residents.Stock(npc.id);
            out << ",\"stock\":{\"kits\":" << stock.kits << ",\"cores\":" << stock.cores << '}';
        }
        out << '}';
    }

    void WriteAnchor(std::ostream& out,
                     const echo::GameState& state,
                     const echo::QuestAnchor& anchor,
                     const echo::QuestEntry& tracked)
    {
        const bool current = tracked.target == anchor.target;
        out << "{\"id\":\"quest:" << static_cast<int>(anchor.target)
            << "\",\"kind\":\"quest\",\"name\":";
        JsonText(out, anchor.name);
        out << ",\"job\":";
        JsonText(out, L"스토리 NPC");
        out << ",\"status\":\"stationed\",\"activity\":";
        if (current)
        {
            JsonText(out, tracked.objective);
        }
        else
        {
            JsonText(out, L"지정된 거점에 대기");
        }
        out << ",\"x\":" << anchor.x << ",\"y\":" << anchor.y
            << ",\"simulated\":" << (state.realm == anchor.realm)
            << ",\"health\":null,\"max_health\":null,\"work_progress\":null}";
    }
} // namespace

MonitorSnapshot MakeMonitorSnapshot(const echo::GameState& state,
                                    std::string_view screen,
                                    uint64_t sequence)
{
    MonitorSnapshot snapshot;
    snapshot.sequence = sequence;
    snapshot.timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
    snapshot.playerX = state.x;
    snapshot.playerY = state.y;
    snapshot.inLumia = state.realm == 1;
    snapshot.combatRunning = snapshot.inLumia && screen == "play" && state.combat.health > 0.0f;
    snapshot.targetId = state.combat.targetId;
    snapshot.monsters = state.combat.monsters;

    const auto residents = state.residents.MonitorRoster();
    const auto tracked = state.quests.Tracked();
    WorldCounts counts[2];
    for (const auto& anchor : echo::QuestAnchors())
    {
        if (anchor.npc)
        {
            ++counts[anchor.realm].npcCount;
        }
    }
    auto& lumia = counts[1];
    lumia.residentCount = residents.size();
    lumia.npcCount += residents.size();
    lumia.simulatedResidents = state.realm == 1 ? state.residents.Nearby().size() : 0;
    lumia.monsterRecords = snapshot.monsters.size();
    for (const auto& monster : snapshot.monsters)
    {
        if (monster.health <= 0)
        {
            continue;
        }
        ++lumia.aliveMonsters;
        lumia.aliveBosses += monster.boss;
        if (NearbyMonster(snapshot, monster))
        {
            ++lumia.nearbyMonsters;
        }
    }
    for (const auto& discovery : state.discoveries)
    {
        ++counts[discovery.realm].discoveries;
    }

    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::fixed << std::setprecision(3)
        << "{\"schema_version\":1,\"type\":\"world_status\",\"sequence\":" << sequence
        << ",\"timestamp_ms\":" << snapshot.timestampMs << ",\"screen\":";
    JsonString(out, screen);
    out << ",\"broadcasting\":" << state.broadcasting << ",\"player\":{\"world_id\":\""
        << (state.realm == 1 ? "lumia" : "reality") << "\",\"x\":" << state.x
        << ",\"y\":" << state.y << ",\"level\":" << state.combat.growth.level
        << ",\"health\":" << state.combat.health
        << ",\"max_health\":" << state.combat.Stats().maxHealth << ",\"deaths\":" << state.deaths
        << ",\"danger_level\":";
    if (snapshot.inLumia)
    {
        out << state.combat.DangerAt(state.x, state.y);
    }
    else
    {
        out << "null";
    }
    out << "},\"tracked_quest\":{\"title\":";
    JsonText(out, tracked.title);
    out << ",\"objective\":";
    JsonText(out, tracked.objective);
    out << ",\"progress\":" << tracked.progress << ",\"required\":" << tracked.required
        << ",\"episode_complete\":" << state.quests.EpisodeFinished()
        << "},\"monster_endpoint\":\"/api/monsters\",\"worlds\":[";

    for (int realm = 0; realm < 2; ++realm)
    {
        if (realm == 1)
        {
            out << ',';
        }
        const auto& count = counts[realm];
        out << "{\"id\":\"" << (realm ? "lumia" : "reality") << "\",\"name\":";
        JsonText(out, realm ? L"루미아" : L"현실 도시");
        out << ",\"active\":" << (state.realm == realm) << ",\"world_time_seconds\":";
        if (realm == 1)
        {
            out << state.residents.WorldTime();
        }
        else
        {
            out << "null";
        }
        out << ",\"counts\":{\"npcs\":" << count.npcCount
            << ",\"resident_npcs\":" << count.residentCount
            << ",\"simulated_residents\":" << count.simulatedResidents
            << ",\"monster_records\":" << count.monsterRecords
            << ",\"monsters_alive\":" << count.aliveMonsters
            << ",\"monsters_defeated\":" << count.monsterRecords - count.aliveMonsters
            << ",\"monsters_nearby\":" << count.nearbyMonsters
            << ",\"bosses_alive\":" << count.aliveBosses << ",\"discoveries\":" << count.discoveries
            << ",\"echoes\":" << (realm ? state.echoes.size() : 0)
            << ",\"loot_drops\":" << (realm ? state.combat.drops.size() : 0) << "},\"npcs\":[";
        bool comma = false;
        for (const auto& anchor : echo::QuestAnchors())
        {
            if (anchor.realm != realm || !anchor.npc)
            {
                continue;
            }
            if (comma)
            {
                out << ',';
            }
            WriteAnchor(out, state, anchor, tracked);
            comma = true;
        }
        if (realm == 1)
        {
            for (const auto& npc : residents)
            {
                if (comma)
                {
                    out << ',';
                }
                WriteResident(out, state, npc);
                comma = true;
            }
        }
        out << "]}";
    }
    out << "]}";
    snapshot.worldStatus = out.str();
    return snapshot;
}

std::string MakeMonsterMonitorPage(const MonitorSnapshot& snapshot,
                                   const MonsterMonitorQuery& query)
{
    constexpr size_t PageSize = 30;
    const bool searchId =
        !query.search.empty() && query.search.find_first_not_of("0123456789") == std::string::npos;
    std::vector<const echo::Monster*> matches;
    matches.reserve(snapshot.monsters.size());
    for (const auto& monster : snapshot.monsters)
    {
        if ((query.kind == "boss" && !monster.boss) || (query.kind == "normal" && monster.boss)
            || (query.nearbyOnly && !NearbyMonster(snapshot, monster)))
        {
            continue;
        }
        if (!query.status.empty()
            && (query.status == "alive" ? monster.health <= 0.0f
                                        : MonsterStatus(monster) != query.status))
        {
            continue;
        }
        if (searchId)
        {
            char id[20];
            const auto parsed = std::to_chars(id, id + sizeof(id), monster.id);
            const std::string_view identity(id, static_cast<size_t>(parsed.ptr - id));
            if (identity.find(query.search) == std::string_view::npos)
            {
                continue;
            }
        }
        else if (!query.search.empty()
                 && MonsterName(monster.kind).find(query.search) == std::string_view::npos)
        {
            continue;
        }
        matches.push_back(&monster);
    }

    const auto pageCount = std::max<size_t>(1, (matches.size() + PageSize - 1) / PageSize);
    const auto page = std::clamp(query.page, size_t{1}, pageCount);
    const auto start = (page - 1) * PageSize;
    const auto end = std::min(start + PageSize, matches.size());
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::fixed << std::setprecision(3)
        << "{\"schema_version\":1,\"type\":\"monster_status\",\"sequence\":" << snapshot.sequence
        << ",\"timestamp_ms\":" << snapshot.timestampMs
        << ",\"world_id\":\"lumia\",\"page\":" << page << ",\"page_size\":" << PageSize
        << ",\"total_records\":" << snapshot.monsters.size()
        << ",\"total_matches\":" << matches.size() << ",\"monsters\":[";
    for (size_t index = start; index < end; ++index)
    {
        if (index != start)
        {
            out << ',';
        }
        WriteMonster(out, snapshot, *matches[index]);
    }
    out << "]}";
    return out.str();
}
