#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <Windows.h>
#include "LocalMonitor.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>
#include <utility>

#pragma comment(lib, "Ws2_32.lib")

namespace
{
    constexpr size_t MaxHeaderBytes = 8192;
    using Clock = std::chrono::steady_clock;

    std::string LoadDashboard()
    {
        wchar_t executable[32768];
        const DWORD size = GetModuleFileNameW(nullptr, executable, _countof(executable));
        if (size && size < _countof(executable))
        {
            const auto path = std::filesystem::path(executable).parent_path() / L"Assets"
                              / L"Monitor" / L"index.html";
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            const auto bytes = input.tellg();
            if (bytes > 0 && bytes < 256 * 1024)
            {
                std::string page(static_cast<size_t>(bytes), '\0');
                input.seekg(0);
                if (input.read(page.data(), static_cast<std::streamsize>(page.size())))
                {
                    return page;
                }
            }
        }
        return "<!doctype html><meta charset=utf-8><title>Local monitor</title>"
               "<p>Monitor HTML is missing. <a href='/api/status'>Open JSON status</a>.</p>";
    }

    bool WaitFor(SOCKET socket, bool write, Clock::time_point deadline)
    {
        const auto remaining =
            std::chrono::duration_cast<std::chrono::microseconds>(deadline - Clock::now()).count();
        if (remaining <= 0)
        {
            return false;
        }
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(socket, &ready);
        timeval wait{static_cast<long>(remaining / 1000000),
                     static_cast<long>(remaining % 1000000)};
        return select(0, write ? nullptr : &ready, write ? &ready : nullptr, nullptr, &wait) > 0;
    }

    std::string ReadHeader(SOCKET client)
    {
        std::string request;
        const auto deadline = Clock::now() + std::chrono::milliseconds(300);
        char chunk[1024];
        while (request.size() < MaxHeaderBytes && WaitFor(client, false, deadline))
        {
            const int count =
                recv(client,
                     chunk,
                     static_cast<int>(std::min(sizeof(chunk), MaxHeaderBytes - request.size())),
                     0);
            if (count <= 0)
            {
                break;
            }
            request.append(chunk, count);
            const size_t end = request.find("\r\n\r\n");
            if (end != std::string::npos)
            {
                request.resize(end + 2);
                return request;
            }
        }
        return {};
    }

    std::string LowerAscii(std::string_view text)
    {
        std::string result(text);
        for (char& c : result)
        {
            if (c >= 'A' && c <= 'Z')
            {
                c = static_cast<char>(c - 'A' + 'a');
            }
        }
        return result;
    }

    bool ValidHost(std::string_view request, uint16_t port)
    {
        const auto suffix = ":" + std::to_string(port);
        bool found = false;
        size_t start = request.find("\r\n") + 2;
        while (start < request.size())
        {
            const size_t end = request.find("\r\n", start);
            if (end == std::string_view::npos)
            {
                return false;
            }
            auto line = request.substr(start, end - start);
            const auto colon = line.find(':');
            if (colon != std::string_view::npos && LowerAscii(line.substr(0, colon)) == "host")
            {
                if (found)
                {
                    return false;
                }
                line.remove_prefix(colon + 1);
                const auto first = line.find_first_not_of(" \t");
                if (first == std::string_view::npos)
                {
                    return false;
                }
                line = line.substr(first, line.find_last_not_of(" \t") - first + 1);
                const auto host = LowerAscii(line);
                if (host != "127.0.0.1" + suffix && host != "localhost" + suffix)
                {
                    return false;
                }
                found = true;
            }
            start = end + 2;
        }
        return found;
    }

    bool ReadSearch(std::string_view value, std::string& search)
    {
        constexpr size_t MaxSearchBytes = 160;
        search.clear();
        while (!value.empty() && search.size() < MaxSearchBytes)
        {
            const char c = value.front();
            value.remove_prefix(1);
            if (c == '%')
            {
                if (value.size() < 2)
                {
                    return false;
                }
                unsigned byte = 0;
                const auto end = value.data() + 2;
                const auto parsed = std::from_chars(value.data(), end, byte, 16);
                if (parsed.ec != std::errc() || parsed.ptr != end)
                {
                    return false;
                }
                search.push_back(static_cast<char>(byte));
                value.remove_prefix(2);
            }
            else
            {
                search.push_back(c == '+' ? ' ' : c);
            }
        }
        return value.empty();
    }

    bool ReadMonsterQuery(std::string_view parameters, MonsterMonitorQuery& query)
    {
        while (!parameters.empty())
        {
            const auto separator = parameters.find('&');
            const auto parameter = parameters.substr(0, separator);
            parameters = separator == std::string_view::npos ? std::string_view()
                                                             : parameters.substr(separator + 1);
            const auto equals = parameter.find('=');
            if (equals == std::string_view::npos)
            {
                return false;
            }
            const auto name = parameter.substr(0, equals);
            const auto value = parameter.substr(equals + 1);
            if (name == "page")
            {
                const auto end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, query.page);
                if (parsed.ec != std::errc() || parsed.ptr != end || query.page == 0)
                {
                    return false;
                }
            }
            else if (name == "status")
            {
                if (value != "all" && value != "alive" && value != "charging"
                    && value != "respawning" && value != "defeated")
                {
                    return false;
                }
                query.status = value == "all" ? std::string_view() : value;
            }
            else if (name == "kind")
            {
                if (value != "all" && value != "boss" && value != "normal")
                {
                    return false;
                }
                query.kind = value;
            }
            else if (name == "scope")
            {
                if (value != "all" && value != "nearby")
                {
                    return false;
                }
                query.nearbyOnly = value == "nearby";
            }
            else if (name == "q" && !ReadSearch(value, query.search))
            {
                return false;
            }
        }
        return true;
    }

    void Reply(SOCKET client, const char* status, const char* type, std::string_view body)
    {
        std::ostringstream headers;
        headers
            << "HTTP/1.1 " << status << "\r\nContent-Type: " << type
            << "\r\nContent-Length: " << body.size()
            << "\r\nCache-Control: no-store\r\nConnection: close\r\n"
               "X-Content-Type-Options: nosniff\r\n"
               "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
               "style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'\r\n\r\n";
        const auto deadline = Clock::now() + std::chrono::milliseconds(300);
        const auto prefix = headers.str();
        for (auto piece : {std::string_view(prefix), body})
        {
            while (!piece.empty())
            {
                if (!WaitFor(client, true, deadline))
                {
                    return;
                }
                const int count = send(client,
                                       piece.data(),
                                       static_cast<int>(std::min<size_t>(piece.size(), 16384)),
                                       0);
                if (count <= 0)
                {
                    if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
                    {
                        continue;
                    }
                    return;
                }
                piece.remove_prefix(count);
            }
        }
    }
} // namespace

struct LocalMonitor::Server
{
    ~Server()
    {
        running = false;
        if (worker.joinable())
        {
            worker.join();
        }
        if (listener != INVALID_SOCKET)
        {
            closesocket(listener);
        }
        if (winsockReady)
        {
            WSACleanup();
        }
    }

    bool Listen(uint16_t port)
    {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        {
            return false;
        }
        winsockReady = true;
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener == INVALID_SOCKET)
        {
            return false;
        }
        const BOOL exclusive = TRUE;
        if (setsockopt(listener,
                       SOL_SOCKET,
                       SO_EXCLUSIVEADDRUSE,
                       reinterpret_cast<const char*>(&exclusive),
                       sizeof(exclusive))
            == SOCKET_ERROR)
        {
            return false;
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(port);
        if (bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address))
            == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();
            if (port == 0 || (error != WSAEADDRINUSE && error != WSAEACCES))
            {
                return false;
            }
            address.sin_port = 0;
            if (bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address))
                == SOCKET_ERROR)
            {
                return false;
            }
        }
        int size = sizeof(address);
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size) == SOCKET_ERROR
            || listen(listener, SOMAXCONN) == SOCKET_ERROR)
        {
            return false;
        }
        boundPort = ntohs(address.sin_port);
        page = LoadDashboard();
        running = true;
        worker = std::thread(
            [this]
            {
                Serve();
            });
        return true;
    }

    void Serve()
    {
        while (running)
        {
            if (!WaitFor(listener, false, Clock::now() + std::chrono::milliseconds(100)))
            {
                continue;
            }
            const auto client = accept(listener, nullptr, nullptr);
            if (client == INVALID_SOCKET)
            {
                continue;
            }
            u_long nonblocking = 1;
            if (ioctlsocket(client, FIONBIO, &nonblocking) == 0)
            {
                Handle(client);
            }
            closesocket(client);
        }
    }

    void Handle(SOCKET client)
    {
        constexpr auto Json = "application/json; charset=utf-8";
        const auto request = ReadHeader(client);
        const auto end = request.find("\r\n");
        if (end == std::string::npos || !ValidHost(request, boundPort))
        {
            Reply(client, "400 Bad Request", Json, R"({"error":"invalid_request"})");
            return;
        }
        std::istringstream line(request.substr(0, end));
        std::string method, target, version, extra;
        if (!(line >> method >> target >> version) || (line >> extra)
            || (version != "HTTP/1.1" && version != "HTTP/1.0"))
        {
            Reply(client, "400 Bad Request", Json, R"({"error":"invalid_request"})");
            return;
        }
        if (method != "GET")
        {
            Reply(client, "405 Method Not Allowed", Json, R"({"error":"get_only"})");
            return;
        }

        const std::string_view url(target);
        const auto separator = url.find('?');
        const auto path = url.substr(0, separator);
        if (path == "/" || path == "/index.html")
        {
            Reply(client, "200 OK", "text/html; charset=utf-8", page);
        }
        else if (path == "/api/status" || path == "/api/monsters")
        {
            std::shared_ptr<const MonitorSnapshot> current;
            {
                const std::lock_guard<std::mutex> lock(snapshotMutex);
                current = snapshot;
            }
            if (!current)
            {
                Reply(client, "503 Service Unavailable", Json, R"({"error":"snapshot_pending"})");
            }
            else if (path == "/api/status")
            {
                Reply(client, "200 OK", Json, current->worldStatus);
            }
            else
            {
                MonsterMonitorQuery query;
                if (separator != std::string_view::npos
                    && !ReadMonsterQuery(url.substr(separator + 1), query))
                {
                    Reply(client, "400 Bad Request", Json, R"({"error":"invalid_monster_query"})");
                    return;
                }
                Reply(client, "200 OK", Json, MakeMonsterMonitorPage(*current, query));
            }
        }
        else
        {
            Reply(client, "404 Not Found", Json, R"({"error":"not_found"})");
        }
    }

    std::atomic<bool> running{false};
    bool winsockReady = false;
    SOCKET listener = INVALID_SOCKET;
    uint16_t boundPort = 0;
    std::string page;
    std::thread worker;
    std::mutex snapshotMutex;
    std::shared_ptr<const MonitorSnapshot> snapshot;
};

LocalMonitor::LocalMonitor() = default;
LocalMonitor::~LocalMonitor() = default;

bool LocalMonitor::Start(uint16_t preferredPort)
{
    if (m_Server)
    {
        return true;
    }
    try
    {
        auto server = std::make_unique<Server>();
        if (!server->Listen(preferredPort))
        {
            return false;
        }
        m_Server = std::move(server);
        return true;
    }
    catch (const std::system_error&)
    {
        return false;
    }
}

void LocalMonitor::Stop()
{
    m_Server.reset();
}

uint16_t LocalMonitor::Port() const
{
    return m_Server ? m_Server->boundPort : 0;
}

void LocalMonitor::Publish(MonitorSnapshot snapshot)
{
    if (m_Server)
    {
        auto payload = std::make_shared<const MonitorSnapshot>(std::move(snapshot));
        const std::lock_guard<std::mutex> lock(m_Server->snapshotMutex);
        m_Server->snapshot.swap(payload);
    }
}
