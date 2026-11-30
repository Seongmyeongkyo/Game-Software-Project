#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace echo
{
    class GameState;
}

// Build on the game thread. The HTTP worker only reads immutable JSON strings.
std::string MakeMonitorSnapshot(const echo::GameState& state,
                                std::string_view screen,
                                uint64_t sequence);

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
    void Publish(std::string snapshot);

private:
    struct Server;
    std::unique_ptr<Server> m_Server;
};
