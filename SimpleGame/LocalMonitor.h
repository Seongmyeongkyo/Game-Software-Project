#pragma once

#include "Combat.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace echo
{
    class GameState;
}

struct MonitorSnapshot
{
    std::string worldStatus;
    std::vector<echo::Monster> monsters;
    uint64_t sequence = 0;
    int64_t timestampMs = 0;
    double playerX = 0.0;
    double playerY = 0.0;
    uint64_t targetId = 0;
    bool inLumia = false;
    bool combatRunning = false;
};

struct MonsterMonitorQuery
{
    size_t page = 1;
    std::string status;
    std::string kind;
    std::string search;
    bool nearbyOnly = false;
};

// The game thread captures state. The HTTP worker builds pages from the immutable snapshot.
MonitorSnapshot MakeMonitorSnapshot(const echo::GameState& state,
                                    std::string_view screen,
                                    uint64_t sequence);
std::string MakeMonsterMonitorPage(const MonitorSnapshot& snapshot,
                                   const MonsterMonitorQuery& query);

class LocalMonitor
{
public:
    LocalMonitor();
    ~LocalMonitor();
    LocalMonitor(const LocalMonitor&) = delete;
    LocalMonitor& operator=(const LocalMonitor&) = delete;

    bool Start(uint16_t preferredPort = 8765);
    void Stop();
    uint16_t Port() const;
    void Publish(MonitorSnapshot snapshot);

private:
    struct Server;
    std::unique_ptr<Server> m_Server;
};
