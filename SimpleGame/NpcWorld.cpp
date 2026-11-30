#include "stdafx.h"
#include "NpcWorld.h"
#include "Combat.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <iterator>
#include <ostream>
#include <utility>

namespace
{
    using echo::Npc;
    using echo::NpcJob;

    constexpr double RegionSize = 36;
    constexpr int RegionLimit = 277777;
    constexpr uint64_t RegionWidth = 2 * RegionLimit + 1;
    constexpr uint64_t FirstRegionalId = 100;
    constexpr size_t RecordLimit = 25000;
    constexpr double PhaseSeconds = 12;
    constexpr double ShiftSeconds = 4 * PhaseSeconds;
    constexpr double RecoverySeconds = 45;
    constexpr double MaxWorldTime = 1.0e12;
    constexpr unsigned DefeatLimit = 1000000000;
    constexpr int CurrencyLimit = 1000000000;

    struct Stop
    {
        double x;
        double y;
        const wchar_t* action;
    };

    struct JobInfo
    {
        const wchar_t* name;
        const wchar_t* goal;
        std::array<Stop, 4> route;
        double walkSpeed;
        float health;
        float damage;
        double range;
        double attackPeriod;
    };

    constexpr JobInfo Jobs[] = {
        {L"기억 상인",
         L"버려진 기록을 거래해 돌아갈 곳을 잃은 이들의 쉼터를 마련하고 싶어요.",
         {{{0, 0, L"노점에서 거래 중"},
           {.6, 1.2, L"새 보급품 검수"},
           {0, 0, L"노점에서 거래 중"},
           {1.2, .3, L"장부 정리"}}},
         .9,
         78,
         9,
         2.7,
         1.5},
        {L"잔향 회수꾼",
         L"곧 사라질 생활 기록을 모아 잊힌 사람들의 목소리를 돌려주고 싶어요.",
         {{{0, 0, L"회수 장비 점검"},
           {2, -1, L"기억 조각 채집"},
           {2.7, 1.6, L"흩어진 잔향 회수"},
           {.5, .8, L"회수 기록 인계"}}},
         1.15,
         86,
         10,
         1.55,
         1.3},
        {L"경계 측량사",
         L"루미아 가장자리의 길을 재서 아무도 돌아오는 길을 잃지 않게 하고 싶어요.",
         {{{0, 0, L"지도 교정"},
           {2.7, 1.4, L"경계 좌표 측정"},
           {-1.8, 2.2, L"안전 경로 표식"},
           {-1.1, .4, L"측량 자료 정리"}}},
         1.25,
         82,
         11,
         3.1,
         1.65},
        {L"연결 순찰대",
         L"낯선 연결 경로에서도 유실체와 탐험가가 안전하게 지나가도록 지키고 싶어요.",
         {{{0, 0, L"순찰 준비"},
           {2.5, .4, L"진입로 경계"},
           {1.8, 2.9, L"귀환로 감시"},
           {-1.7, 1.6, L"순찰 보고"}}},
         1.4,
         115,
         16,
         1.35,
         1.0},
        {L"기록 복원사",
         L"망가진 기록을 복원해도 그 안의 사람을 마음대로 바꾸지 않는 방법을 찾고 있어요.",
         {{{0, 0, L"복원 도구 조율"},
           {-2, .8, L"손상된 단말 수리"},
           {-1.2, 2.7, L"복원 결과 검증"},
           {1.3, 1.1, L"복구본 백업"}}},
         .95,
         92,
         13,
         2.35,
         1.55}};

    const JobInfo& Info(NpcJob job)
    {
        return Jobs[static_cast<unsigned>(job)];
    }

    constexpr Npc Starter[] = {{1, NpcJob::Merchant, L"나린", 3.6, -2.8},
                               {2, NpcJob::Salvager, L"유진", 7.5, -4.5},
                               {3, NpcJob::Surveyor, L"렌", -7.5, 5.8},
                               {4, NpcJob::Guard, L"시온", 4.5, 2.8},
                               {5, NpcJob::Restorer, L"로아", -9.5, -5.5}};

    double Distance(double x, double y, double otherX, double otherY)
    {
        return std::hypot(x - otherX, y - otherY);
    }

    uint64_t RegionalId(int regionX, int regionY, unsigned slot)
    {
        return FirstRegionalId
               + 2
                     * (uint64_t(regionX + RegionLimit) * RegionWidth
                        + uint64_t(regionY + RegionLimit))
               + slot;
    }

    bool ValidId(uint64_t id)
    {
        if (id >= 1 && id <= std::size(Starter))
        {
            return true;
        }
        if (id < FirstRegionalId || id >= FirstRegionalId + 2 * RegionWidth * RegionWidth)
        {
            return false;
        }
        // Region (0, 0) uses named residents rather than a generated outpost.
        return id != RegionalId(0, 0, 0) && id != RegionalId(0, 0, 1);
    }

    bool IsMerchant(uint64_t id)
    {
        return id == 1 || (id >= FirstRegionalId && (id - FirstRegionalId) % 2 == 0);
    }

    void BuildRoster(std::vector<Npc>& roster, int regionX, int regionY)
    {
        roster.clear();
        roster.reserve(23);
        constexpr const wchar_t* Names[] =
            {L"이루", L"모아", L"시리", L"온유", L"서린", L"루엔", L"가람"};
        for (int cy = std::max(-RegionLimit, regionY - 1); cy <= std::min(RegionLimit, regionY + 1);
             ++cy)
        {
            for (int cx = std::max(-RegionLimit, regionX - 1);
                 cx <= std::min(RegionLimit, regionX + 1);
                 ++cx)
            {
                if (cx == 0 && cy == 0)
                {
                    roster.insert(roster.end(), std::begin(Starter), std::end(Starter));
                    continue;
                }
                const uint64_t id = RegionalId(cx, cy, 0);
                const uint64_t hash = uint32_t(cx) * 374761393u ^ uint32_t(cy) * 668265263u;
                const auto job = static_cast<NpcJob>(1 + (hash >> 8) % 4);
                roster.push_back({id,
                                  NpcJob::Merchant,
                                  Names[hash % std::size(Names)],
                                  cx * RegionSize + 3,
                                  cy * RegionSize - 2});
                roster.push_back({id + 1,
                                  job,
                                  Names[(hash + 3) % std::size(Names)],
                                  cx * RegionSize - 4,
                                  cy * RegionSize + 3});
            }
        }
    }

    void EvaluateSchedule(Npc& npc, double time)
    {
        const auto& job = Info(npc.job);
        const double elapsed = time + (npc.job == NpcJob::Merchant ? 6.0 : double(npc.id % 37));
        npc.completedRoutes = static_cast<uint64_t>(elapsed / ShiftSeconds);
        const double shiftElapsed = std::fmod(elapsed, ShiftSeconds);
        npc.station = static_cast<unsigned>(shiftElapsed / PhaseSeconds);
        const Stop& from = job.route[(npc.station + 3) % 4];
        const Stop& to = job.route[npc.station];
        const double travel = Distance(from.x, from.y, to.x, to.y) / job.walkSpeed;
        const double inPhase = std::fmod(shiftElapsed, PhaseSeconds);
        const double fraction = travel > 0 ? std::min(1.0, inPhase / travel) : 1;
        npc.moving = fraction < 1;
        npc.workProgress = static_cast<float>(
            std::clamp((inPhase - travel) / std::max(.001, PhaseSeconds - travel), 0.0, 1.0));
        npc.x = npc.homeX + from.x + (to.x - from.x) * fraction;
        npc.y = npc.homeY + from.y + (to.y - from.y) * fraction;
    }
} // namespace

namespace echo
{
    const wchar_t* NpcWorld::JobName(NpcJob job)
    {
        return Info(job).name;
    }

    const wchar_t* NpcWorld::Goal(NpcJob job)
    {
        return Info(job).goal;
    }

    const wchar_t* NpcWorld::Activity(const Npc& npc)
    {
        if (npc.defeated)
        {
            return L"기록 복구 중";
        }
        if (npc.hostile)
        {
            return L"교전 중";
        }
        return npc.moving ? L"작업 지점으로 이동" : Info(npc.job).route[npc.station].action;
    }

    const wchar_t* NpcWorld::CompletedWork(NpcJob job)
    {
        constexpr const wchar_t* labels[] = {L"보급 점검",
                                             L"회수 기록 인계",
                                             L"경계 구역 측량",
                                             L"순찰 보고",
                                             L"복구본 백업"};
        return labels[static_cast<unsigned>(job)];
    }

    const std::array<TradeOption, 3>& NpcWorld::TradeOptions()
    {
        static const std::array<TradeOption, 3> options{
            {{L"복원 키트 구매", L"[H] 사용 시 생명력 최대 35 회복", 8},
             {L"공명핵 구매", L"기억 그릇 강화에 사용하는 공명핵 1개", 36},
             {L"공명핵 판매", L"소지한 공명핵 1개를 기억 파편으로 교환", 22}}};
        return options;
    }

    double NpcWorld::WorldTime() const
    {
        return m_Time;
    }

    int NpcWorld::Kits() const
    {
        return m_Kits;
    }

    const std::vector<Npc>& NpcWorld::Nearby() const
    {
        return m_Nearby;
    }

    const Npc* NpcWorld::Find(uint64_t id) const
    {
        const auto found = std::find_if(m_Nearby.begin(),
                                        m_Nearby.end(),
                                        [id](const Npc& npc)
                                        {
                                            return npc.id == id;
                                        });
        return found == m_Nearby.end() ? nullptr : &*found;
    }

    Npc* NpcWorld::FindMutable(uint64_t id)
    {
        return const_cast<Npc*>(static_cast<const NpcWorld&>(*this).Find(id));
    }

    void NpcWorld::RefreshRoster(int regionX, int regionY)
    {
        Npc active;
        if (const Npc* enemy = Enemy())
        {
            active = *enemy;
        }
        m_RegionX = regionX;
        m_RegionY = regionY;
        m_RosterReady = true;
        m_RegionVisited = true;
        BuildRoster(m_Nearby, regionX, regionY);
        if (active.id)
        {
            if (Npc* retained = FindMutable(active.id))
            {
                *retained = active;
            }
            else
            {
                EndConflict();
            }
        }
    }

    void NpcWorld::Update(double dt, bool inLumia, double playerX, double playerY)
    {
        if (!std::isfinite(dt) || !std::isfinite(playerX) || !std::isfinite(playerY))
        {
            return;
        }
        // Distant regions can evaluate their schedule without replaying each update.
        m_Time = std::min(MaxWorldTime, m_Time + std::max(0.0, dt));
        if (!inLumia)
        {
            EndConflict();
            m_Nearby.clear();
            m_RosterReady = false;
            return;
        }
        const auto region = [](double coordinate)
        {
            return static_cast<int>(std::clamp(std::floor(coordinate / RegionSize + .5),
                                               -double(RegionLimit),
                                               double(RegionLimit)));
        };
        const int regionX = region(playerX);
        const int regionY = region(playerY);
        if (!m_RosterReady || regionX != m_RegionX || regionY != m_RegionY)
        {
            RefreshRoster(regionX, regionY);
        }
        if (const Npc* enemy = Enemy())
        {
            if (Distance(playerX, playerY, enemy->x, enemy->y) > 9
                || Distance(playerX, playerY, 0, 0) < echo::ResonanceHubRadius)
            {
                EndConflict();
            }
        }
        for (auto& npc : m_Nearby)
        {
            if (npc.id == m_EnemyId)
            {
                continue;
            }
            EvaluateResident(npc);
        }
    }

    void NpcWorld::EvaluateResident(Npc& npc) const
    {
        const auto record = m_Records.find(npc.id);
        npc.defeated = record != m_Records.end() && record->second.recoveryUntil > m_Time;
        npc.maxHealth = Info(npc.job).health;
        npc.health = npc.defeated ? 0 : npc.maxHealth;
        npc.hostile = false;
        const double paused = record == m_Records.end() ? 0 : record->second.pausedWork;
        const double remaining = npc.defeated ? record->second.recoveryUntil - m_Time : 0;
        EvaluateSchedule(npc, std::max(0.0, m_Time - paused + remaining));
        if (npc.defeated)
        {
            npc.x = record->second.defeatedX;
            npc.y = record->second.defeatedY;
            npc.moving = false;
        }
    }

    std::vector<Npc> NpcWorld::MonitorRoster() const
    {
        auto roster = m_Nearby;
        if (!m_RosterReady && m_RegionVisited)
        {
            BuildRoster(roster, m_RegionX, m_RegionY);
        }
        for (const auto& starter : Starter)
        {
            if (!std::any_of(roster.begin(),
                             roster.end(),
                             [&](const Npc& npc)
                             {
                                 return npc.id == starter.id;
                             }))
            {
                roster.push_back(starter);
            }
        }
        for (auto& npc : roster)
        {
            // Reuse the same evaluator for inactive residents. Leave the live
            // duel snapshot intact so the monitor sees its actual HP and pose.
            if (npc.id != m_EnemyId)
            {
                EvaluateResident(npc);
            }
        }
        return roster;
    }

    double NpcWorld::RecoveryRemaining(uint64_t id) const
    {
        const auto record = m_Records.find(id);
        return record == m_Records.end() ? 0 : std::max(0.0, record->second.recoveryUntil - m_Time);
    }

    bool NpcWorld::Challenge(uint64_t id, double playerX, double playerY, std::wstring& message)
    {
        Npc* npc = FindMutable(id);
        if (!npc || npc->defeated || Distance(playerX, playerY, npc->x, npc->y) >= InteractionRange)
        {
            message = L"근처에 교전할 직업 NPC가 없습니다.";
            return false;
        }
        if (m_EnemyId != 0)
        {
            message = L"진행 중인 NPC 교전을 먼저 끝내세요.";
            return false;
        }
        if (Distance(playerX, playerY, 0, 0) < echo::ResonanceHubRadius
            || Distance(npc->x, npc->y, 0, 0) < echo::ResonanceHubRadius)
        {
            message = L"공명 거점 안에서는 NPC를 공격할 수 없습니다.";
            return false;
        }
        if (m_Records.size() >= RecordLimit && m_Records.find(id) == m_Records.end())
        {
            message = L"이 NPC의 교전 기록을 더 추가할 수 없습니다.";
            return false;
        }
        m_EnemyId = id;
        m_Records.try_emplace(id);
        m_ConflictStarted = m_Time;
        m_AttackCooldown = .75;
        npc->hostile = true;
        message = std::wstring(npc->name) + L" · 교전 시작 · 잔향탄 자동 발사";
        return true;
    }

    const Npc* NpcWorld::Enemy() const
    {
        return m_EnemyId ? Find(m_EnemyId) : nullptr;
    }

    bool NpcWorld::DamageEnemy(uint64_t id, float damage, std::wstring& message)
    {
        Npc* npc = id != 0 && id == m_EnemyId ? FindMutable(id) : nullptr;
        if (!npc || npc->defeated || !std::isfinite(damage) || damage <= 0)
        {
            return false;
        }
        npc->health = std::max(0.0f, npc->health - damage);
        if (npc->health > 0)
        {
            return false;
        }
        auto& record = m_Records[id];
        record.recoveryUntil = m_Time + RecoverySeconds;
        record.defeatedX = npc->x;
        record.defeatedY = npc->y;
        record.pausedWork += (m_Time - m_ConflictStarted) + RecoverySeconds;
        record.defeats = std::min(DefeatLimit, record.defeats + 1);
        npc->defeated = true;
        npc->hostile = false;
        m_EnemyId = 0;
        message = std::wstring(npc->name) + L" 제압 · 45초 뒤 기록에서 복구됩니다.";
        return true;
    }

    float NpcWorld::Counterattack(double dt, double playerX, double playerY)
    {
        Npc* npc = m_EnemyId ? FindMutable(m_EnemyId) : nullptr;
        if (!npc)
        {
            return 0;
        }
        const auto& job = Info(npc->job);
        m_AttackCooldown = std::max(0.0, m_AttackCooldown - dt);
        const double distance = Distance(npc->x, npc->y, playerX, playerY);
        const double preferred = job.range * .82;
        if (distance > .001 && std::abs(distance - preferred) > .15)
        {
            const double travel =
                std::clamp(distance - preferred, -dt * job.walkSpeed, dt * job.walkSpeed);
            const double x = npc->x + (playerX - npc->x) / distance * travel;
            const double y = npc->y + (playerY - npc->y) / distance * travel;
            if (Distance(x, y, 0, 0) >= echo::ResonanceHubRadius
                && Distance(x, y, npc->homeX, npc->homeY) < 14)
            {
                npc->x = x;
                npc->y = y;
            }
        }
        if (m_AttackCooldown <= 0 && Distance(npc->x, npc->y, playerX, playerY) <= job.range)
        {
            m_AttackCooldown = job.attackPeriod;
            return job.damage;
        }
        return 0;
    }

    void NpcWorld::EndConflict()
    {
        const auto record = m_Records.find(m_EnemyId);
        if (record != m_Records.end())
        {
            record->second.pausedWork += m_Time - m_ConflictStarted;
        }
        if (Npc* npc = m_EnemyId ? FindMutable(m_EnemyId) : nullptr)
        {
            npc->hostile = false;
            npc->health = npc->maxHealth;
            const double paused = record == m_Records.end() ? 0 : record->second.pausedWork;
            EvaluateSchedule(*npc, std::max(0.0, m_Time - paused));
        }
        m_EnemyId = 0;
        m_AttackCooldown = 0;
    }

    bool NpcWorld::CanTrade(uint64_t id, double playerX, double playerY) const
    {
        const Npc* npc = Find(id);
        return m_EnemyId == 0 && npc && npc->job == NpcJob::Merchant && !npc->defeated
               && Distance(playerX, playerY, npc->x, npc->y) < InteractionRange;
    }

    uint64_t NpcWorld::StockCycle() const
    {
        return static_cast<uint64_t>(m_Time / ShiftSeconds);
    }

    ShopStock NpcWorld::Stock(uint64_t id) const
    {
        const auto record = m_Records.find(id);
        return record != m_Records.end() && record->second.stockCycle == StockCycle()
                   ? record->second.stock
                   : ShopStock{};
    }

    bool NpcWorld::OfferAvailable(uint64_t id, unsigned option, const Growth& growth) const
    {
        if (option >= TradeOptions().size())
        {
            return false;
        }
        const auto stock = Stock(id);
        const int price = TradeOptions()[option].fragments;
        switch (option)
        {
        case 0:
            return stock.kits > 0 && m_Kits < KitLimit && growth.fragments >= price;
        case 1:
            return stock.cores > 0 && growth.cores < CurrencyLimit && growth.fragments >= price;
        case 2:
            return growth.cores > 0 && stock.cores < 3 && growth.fragments <= CurrencyLimit - price;
        default:
            return false;
        }
    }

    bool NpcWorld::Trade(uint64_t id,
                         unsigned option,
                         double playerX,
                         double playerY,
                         Growth& growth,
                         std::wstring& message)
    {
        if (!CanTrade(id, playerX, playerY) || option >= TradeOptions().size())
        {
            message = L"거래하려면 교전이 끝난 뒤 상인에게 가까이 가세요.";
            return false;
        }
        if (m_Records.size() >= RecordLimit && m_Records.find(id) == m_Records.end())
        {
            message = L"이 상점의 거래 기록을 더 추가할 수 없습니다.";
            return false;
        }
        if (!OfferAvailable(id, option, growth))
        {
            message = L"거래 불가 · 보유 재화, 소지 한도 및 상점 재고를 확인하세요.";
            return false;
        }
        auto stock = Stock(id);
        const int fragments = TradeOptions()[option].fragments;
        switch (option)
        {
        case 0:
            --stock.kits;
            ++m_Kits;
            growth.fragments -= fragments;
            break;
        case 1:
            --stock.cores;
            ++growth.cores;
            growth.fragments -= fragments;
            break;
        case 2:
            ++stock.cores;
            --growth.cores;
            growth.fragments += fragments;
            break;
        }
        auto& record = m_Records[id];
        record.stockCycle = StockCycle();
        record.stock = stock;
        message = std::wstring(TradeOptions()[option].name) + L" 완료";
        return true;
    }

    bool NpcWorld::UseKit(float& health, float maximumHealth, std::wstring& message)
    {
        if (m_Kits == 0 || health <= 0 || health >= maximumHealth)
        {
            message = L"복원 키트를 사용할 수 없습니다 · 소지 수량과 생명력을 확인하세요.";
            return false;
        }
        --m_Kits;
        health = std::min(maximumHealth, health + KitHealing);
        message = L"복원 키트 사용 · 남은 수량 " + std::to_wstring(m_Kits);
        return true;
    }

    bool NpcWorld::Valid() const
    {
        if (!std::isfinite(m_Time) || m_Time < 0 || m_Time > MaxWorldTime || m_Kits < 0
            || m_Kits > KitLimit || m_Records.size() > RecordLimit)
        {
            return false;
        }
        for (const auto& entry : m_Records)
        {
            const auto& record = entry.second;
            if (!ValidId(entry.first) || !std::isfinite(record.recoveryUntil)
                || !std::isfinite(record.pausedWork) || record.pausedWork < 0
                || record.pausedWork > m_Time + RecoverySeconds + .0001
                || !std::isfinite(record.defeatedX) || std::abs(record.defeatedX) >= 1.0e7
                || !std::isfinite(record.defeatedY) || std::abs(record.defeatedY) >= 1.0e7
                || record.recoveryUntil < 0 || record.recoveryUntil > m_Time + RecoverySeconds
                || record.defeats > DefeatLimit
                || (record.defeats == 0 && record.recoveryUntil != 0)
                || (record.defeats > 0 && record.recoveryUntil < RecoverySeconds)
                || record.stockCycle > StockCycle() || record.stock.kits < 0
                || record.stock.kits > 3 || record.stock.cores < 0 || record.stock.cores > 3
                || (!IsMerchant(entry.first)
                    && (record.stockCycle != 0 || record.stock.kits != 3
                        || record.stock.cores != 1)))
            {
                return false;
            }
        }
        return true;
    }

    void NpcWorld::Write(std::ostream& output) const
    {
        output << "NPC_WORLD " << m_Time << ' ' << m_Kits << ' ' << m_Records.size() << '\n';
        for (const auto& entry : m_Records)
        {
            const auto& record = entry.second;
            // Save the time already spent in an encounter even though the
            // encounter itself ends when the player leaves or reloads.
            const double activePause = entry.first == m_EnemyId ? m_Time - m_ConflictStarted : 0;
            output << entry.first << ' ' << record.recoveryUntil << ' ' << record.defeatedX << ' '
                   << record.defeatedY << ' ' << record.pausedWork + activePause << ' '
                   << record.defeats << ' ' << record.stockCycle << ' ' << record.stock.kits << ' '
                   << record.stock.cores << '\n';
        }
    }

    bool NpcWorld::Read(std::istream& input)
    {
        NpcWorld candidate;
        std::string token;
        size_t count = 0;
        if (!(input >> token >> candidate.m_Time >> candidate.m_Kits >> count)
            || token != "NPC_WORLD" || count > RecordLimit)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            uint64_t id = 0;
            Record record;
            if (!(input >> id >> record.recoveryUntil >> record.defeatedX >> record.defeatedY
                  >> record.pausedWork >> record.defeats >> record.stockCycle >> record.stock.kits
                  >> record.stock.cores)
                || !candidate.m_Records.emplace(id, record).second)
            {
                return false;
            }
        }
        if (!candidate.Valid())
        {
            return false;
        }
        *this = std::move(candidate);
        return true;
    }
} // namespace echo
