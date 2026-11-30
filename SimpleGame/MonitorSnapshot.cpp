#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "LocalMonitor.h"
#include "GameState.h"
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

    void JsonText(std::ostream& output, std::wstring_view text)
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
        JsonString(output, utf8);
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
        if (npc.hostile)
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

std::string MakeMonitorSnapshot(const echo::GameState& state,
                                std::string_view screen,
                                uint64_t sequence)
{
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
    lumia.monsterRecords = state.combat.monsters.size();
    for (const auto& monster : state.combat.monsters)
    {
        if (monster.health <= 0)
        {
            continue;
        }
        ++lumia.aliveMonsters;
        lumia.aliveBosses += monster.boss;
        if (state.realm == 1 && std::hypot(monster.x - state.x, monster.y - state.y) <= 20)
        {
            ++lumia.nearbyMonsters;
        }
    }
    for (const auto& discovery : state.discoveries)
    {
        ++counts[discovery.realm].discoveries;
    }

    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::fixed << std::setprecision(3)
        << "{\"schema_version\":1,\"type\":\"world_status\",\"sequence\":" << sequence
        << ",\"timestamp_ms\":" << timestamp << ",\"screen\":";
    JsonString(out, screen);
    out << ",\"broadcasting\":" << state.broadcasting << ",\"player\":{\"world_id\":\""
        << (state.realm == 1 ? "lumia" : "reality") << "\",\"x\":" << state.x
        << ",\"y\":" << state.y << ",\"level\":" << state.combat.growth.level
        << ",\"health\":" << state.combat.health
        << ",\"max_health\":" << state.combat.Stats().maxHealth << ",\"deaths\":" << state.deaths
        << "},\"tracked_quest\":{\"title\":";
    JsonText(out, tracked.title);
    out << ",\"objective\":";
    JsonText(out, tracked.objective);
    out << ",\"progress\":" << tracked.progress << ",\"required\":" << tracked.required
        << ",\"episode_complete\":" << state.quests.EpisodeFinished() << "},\"worlds\":[";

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
    return out.str();
}
