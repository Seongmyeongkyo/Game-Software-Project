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
    constexpr double DuelRestSeconds = 5;
    constexpr double MaxAftermathSeconds = 60;
    constexpr double DuelInterval = 14;
    constexpr double DuelTimeout = 36;
    constexpr double DuelViewDistance = 20;
    constexpr double DuelLeash = 28;
    constexpr double ShotWidth = .60;
    constexpr double GuardDash = 2.5;
    constexpr double GuardReach = 1.35;
    constexpr double RestorationRadius = 1.0;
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
        const wchar_t* skill;
        float damage;
        double range;
        double windup;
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
         L"노점 방어",
         9,
         2.7,
         0,
         1.5},
        {L"잔향 회수꾼",
         L"곧 사라질 생활 기록을 모아 잊힌 사람들의 목소리를 돌려주고 싶어요.",
         {{{0, 0, L"회수 장비 점검"},
           {2, -1, L"기억 조각 채집"},
           {2.7, 1.6, L"흩어진 잔향 회수"},
           {.5, .8, L"회수 기록 인계"}}},
         1.15,
         86,
         L"회수 펄스",
         12,
         1.9,
         .42,
         1.55},
        {L"경계 측량사",
         L"루미아 가장자리의 길을 재서 아무도 돌아오는 길을 잃지 않게 하고 싶어요.",
         {{{0, 0, L"지도 교정"},
           {2.7, 1.4, L"경계 좌표 측정"},
           {-1.8, 2.2, L"안전 경로 표식"},
           {-1.1, .4, L"측량 자료 정리"}}},
         1.25,
         82,
         L"경계 관통탄",
         15,
         5.5,
         .60,
         1.85},
        {L"연결 순찰대",
         L"낯선 연결 경로에서도 유실체와 탐험가가 안전하게 지나가도록 지키고 싶어요.",
         {{{0, 0, L"순찰 준비"},
           {2.5, .4, L"진입로 경계"},
           {1.8, 2.9, L"귀환로 감시"},
           {-1.7, 1.6, L"순찰 보고"}}},
         1.4,
         115,
         L"연결 돌진",
         17,
         GuardDash + GuardReach,
         .48,
         1.65},
        {L"기록 복원사",
         L"망가진 기록을 복원해도 그 안의 사람을 마음대로 바꾸지 않는 방법을 찾고 있어요.",
         {{{0, 0, L"복원 도구 조율"},
           {-2, .8, L"손상된 단말 수리"},
           {-1.2, 2.7, L"복원 결과 검증"},
           {1.3, 1.1, L"복구본 백업"}}},
         .95,
         92,
         L"기록 역류",
         11,
         3.2,
         .55,
         1.75}};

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

    double SegmentDistance(double x, double y, double ax, double ay, double bx, double by)
    {
        const double dx = bx - ax;
        const double dy = by - ay;
        const double lengthSquared = dx * dx + dy * dy;
        const double along = lengthSquared > .000001
                                 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / lengthSquared,
                                              0.0, 1.0)
                                 : 0;
        return Distance(x, y, ax + along * dx, ay + along * dy);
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
        if (npc.catchingBreath)
        {
            return L"결투 후 숨 고르는 중";
        }
        if (npc.castProgress >= 0 || npc.skillFlash > 0)
        {
            return SkillName(npc.job);
        }
        if (npc.rivalId)
        {
            return L"NPC 결투 중";
        }
        if (npc.hostile)
        {
            return L"교전 중";
        }
        return npc.moving ? L"작업 지점으로 이동" : Info(npc.job).route[npc.station].action;
    }

    const wchar_t* NpcWorld::SkillName(NpcJob job)
    {
        return Info(job).skill;
    }

    double NpcWorld::SkillRadius(NpcJob job)
    {
        return job == NpcJob::Restorer ? RestorationRadius : Info(job).range;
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

    const std::vector<NpcSkillEffect>& NpcWorld::SkillEffects() const
    {
        return m_SkillEffects;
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
        EndResidentDuel();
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
        if (!inLumia)
        {
            EndConflict();
            EndResidentDuel();
        }
        // Distant regions can evaluate their schedule without replaying each update.
        m_Time = std::min(MaxWorldTime, m_Time + std::max(0.0, dt));
        if (!inLumia)
        {
            m_Nearby.clear();
            m_SkillEffects.clear();
            m_RosterReady = false;
            return;
        }
        m_SkillEffects.erase(
            std::remove_if(m_SkillEffects.begin(), m_SkillEffects.end(), [&](const auto& effect)
                           { return m_Time - effect.started >= NpcSkillEffect::Duration; }),
            m_SkillEffects.end());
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
            if (npc.id == m_EnemyId || npc.rivalId)
            {
                continue;
            }
            EvaluateResident(npc);
        }
        UpdateResidentDuel(dt, playerX, playerY);
    }

    double NpcWorld::AftermathPause(const Record& record) const
    {
        return record.aftermath
                   ? std::min(m_Time - record.aftermath->since, record.aftermath->duration) : 0;
    }

    void NpcWorld::AccountForAftermath(Record& record) const
    {
        if (record.aftermath)
        {
            record.pausedWork += AftermathPause(record);
            record.aftermath->duration = 0;
        }
    }

    void NpcWorld::EvaluateResident(Npc& npc) const
    {
        const auto found = m_Records.find(npc.id);
        const Record* record = found == m_Records.end() ? nullptr : &found->second;
        const auto& job = Info(npc.job);
        npc.defeated = record && record->recoveryUntil > m_Time;
        npc.maxHealth = job.health;
        npc.health = npc.defeated ? 0 : npc.maxHealth;
        npc.catchingBreath = false;
        npc.hostile = false;
        npc.rivalId = 0;
        npc.castProgress = -1;
        npc.skillFlash = 0;
        const double paused = record ? record->pausedWork + AftermathPause(*record) : 0;
        const double remaining = npc.defeated ? record->recoveryUntil - m_Time : 0;
        EvaluateSchedule(npc, std::max(0.0, m_Time - paused + remaining));
        if (npc.defeated)
        {
            npc.x = record->defeatedX;
            npc.y = record->defeatedY;
            npc.moving = false;
        }
        else if (record && record->aftermath)
        {
            const auto& after = *record->aftermath;
            npc.health = std::min(npc.maxHealth, after.health);
            const double elapsed = m_Time - after.since;
            if (elapsed < after.duration)
            {
                // The work clock remains paused at the route position reached before the duel.
                const double walk = std::max(0.0, elapsed - DuelRestSeconds);
                const double duration = after.duration - DuelRestSeconds;
                const double fraction = duration > 0 ? std::min(1.0, walk / duration) : 0;
                npc.x = after.x + (npc.x - after.x) * fraction;
                npc.y = after.y + (npc.y - after.y) * fraction;
                npc.catchingBreath = elapsed < DuelRestSeconds;
                npc.moving = !npc.catchingBreath;
            }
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
            if (npc.id != m_EnemyId && !npc.rivalId)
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
        if (npc->rivalId)
        {
            message = L"이 NPC는 다른 주민과 결투 중입니다.";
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
        AccountForAftermath(m_Records.try_emplace(id).first->second);
        m_ConflictStarted = m_Time;
        m_PlayerAttack = {};
        npc->hostile = true;
        npc->catchingBreath = false;
        npc->moving = false;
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
        EndConflict();
        message = std::wstring(npc->name) + L" 제압 · 45초 뒤 기록에서 복구됩니다.";
        return true;
    }

    float NpcWorld::Counterattack(double dt, double playerX, double playerY, bool playerVulnerable)
    {
        Npc* npc = m_EnemyId ? FindMutable(m_EnemyId) : nullptr;
        return npc ? AdvanceAttack(*npc, m_PlayerAttack, dt, playerX, playerY, true, playerVulnerable)
                   : 0;
    }

    float NpcWorld::AdvanceAttack(Npc& npc, Attack& attack, double dt, double targetX,
                                 double targetY, bool againstPlayer, bool targetVulnerable)
    {
        if (dt <= 0 || Distance(targetX, targetY, 0, 0) < ResonanceHubRadius)
        {
            return 0;
        }
        const auto& job = Info(npc.job);
        const double leash = againstPlayer ? 14 : DuelLeash;
        const auto move = [&](double x, double y, double travel)
        {
            const double gap = Distance(npc.x, npc.y, x, y);
            if (gap <= .001 || std::abs(travel) <= .001)
            {
                return;
            }
            const double fraction = std::min(1.0, travel / gap);
            const double nextX = npc.x + (x - npc.x) * fraction;
            const double nextY = npc.y + (y - npc.y) * fraction;
            if (SegmentDistance(0, 0, npc.x, npc.y, nextX, nextY) >= ResonanceHubRadius
                && Distance(nextX, nextY, npc.homeX, npc.homeY) < leash)
            {
                npc.x = nextX;
                npc.y = nextY;
                npc.moving = true;
            }
        };
        npc.moving = false;
        npc.skillFlash = std::max(0.f, npc.skillFlash - static_cast<float>(dt / .32));
        attack.cooldown = std::max(0.0, attack.cooldown - dt);
        if (attack.windup > 0)
        {
            attack.windup = std::max(0.0, attack.windup - dt);
            if (attack.windup > 0)
            {
                npc.castProgress = static_cast<float>(1.0 - attack.windup / job.windup);
                return 0;
            }

            npc.castProgress = -1;
            npc.skillFlash = 1;
            attack.cooldown = job.attackPeriod;
            NpcSkillEffect effect{npc.job, {npc.skillOriginX, npc.skillOriginY},
                                  {npc.aimX, npc.aimY}, m_Time, std::nullopt, false};
            bool hit = false;
            switch (npc.job)
            {
            case NpcJob::Salvager:
                effect.destination = effect.origin;
                hit = Distance(npc.x, npc.y, targetX, targetY) <= job.range;
                break;
            case NpcJob::Surveyor:
                hit = SegmentDistance(targetX, targetY, npc.x, npc.y, npc.aimX, npc.aimY)
                      <= ShotWidth;
                break;
            case NpcJob::Guard:
                move(npc.aimX, npc.aimY,
                     std::clamp(Distance(npc.x, npc.y, npc.aimX, npc.aimY) - .7, 0.0, GuardDash));
                effect.destination = {npc.x, npc.y};
                hit = Distance(npc.x, npc.y, targetX, targetY) <= GuardReach;
                break;
            case NpcJob::Restorer:
                effect.restored = npc.health < npc.maxHealth;
                npc.health = std::min(npc.maxHealth, npc.health + 6);
                hit = Distance(npc.aimX, npc.aimY, targetX, targetY) <= RestorationRadius;
                break;
            case NpcJob::Merchant:
                return 0;
            }
            if (hit && targetVulnerable)
            {
                effect.impact = NpcSkillEffect::Point{targetX, targetY};
            }
            // At most three combatants can release skills in the same update.
            constexpr size_t MaxVisibleEffects = 8;
            if (m_SkillEffects.size() == MaxVisibleEffects)
            {
                m_SkillEffects.erase(m_SkillEffects.begin());
            }
            m_SkillEffects.push_back(effect);
            return hit ? job.damage : 0;
        }
        const double step = dt * job.walkSpeed;
        const double spacing = Distance(npc.x, npc.y, targetX, targetY) - job.range * .82;
        if (std::abs(spacing) > .15)
        {
            move(targetX, targetY, std::clamp(spacing, againstPlayer ? -step : 0.0, step));
        }
        if (attack.cooldown > 0 || Distance(npc.x, npc.y, targetX, targetY) > job.range
            || SegmentDistance(0, 0, npc.x, npc.y, targetX, targetY) < ResonanceHubRadius)
        {
            return 0;
        }
        npc.aimX = targetX;
        npc.aimY = targetY;
        npc.skillOriginX = npc.x;
        npc.skillOriginY = npc.y;
        if (job.windup == 0)
        {
            attack.cooldown = job.attackPeriod;
            npc.skillFlash = 1;
            return job.damage;
        }
        attack.windup = job.windup;
        npc.castProgress = 0;
        npc.moving = false;
        return 0;
    }

    void NpcWorld::StartResidentDuel(double playerX, double playerY)
    {
        m_NextDuel = m_Time + 3;
        const auto eligible = [&](const Npc& npc)
        {
            return npc.job != NpcJob::Merchant && !npc.hostile && !npc.defeated && !npc.catchingBreath
                   && Distance(npc.x, npc.y, playerX, playerY) <= DuelViewDistance
                   && Distance(npc.x, npc.y, 0, 0) >= ResonanceHubRadius;
        };
        const auto repeatPenalty = [&](uint64_t id)
        {
            return id == m_LastDuel[0] || id == m_LastDuel[1] ? 16.0 : 0.0;
        };
        Npc* first = nullptr;
        Npc* second = nullptr;
        double best = 100;
        for (size_t i = 0; i < m_Nearby.size(); ++i)
        {
            auto& a = m_Nearby[i];
            if (!eligible(a))
            {
                continue;
            }
            for (size_t j = i + 1; j < m_Nearby.size(); ++j)
            {
                auto& b = m_Nearby[j];
                if (!eligible(b) || SegmentDistance(0, 0, a.x, a.y, b.x, b.y) < ResonanceHubRadius)
                {
                    continue;
                }
                const size_t needed = (m_Records.count(a.id) == 0) + (m_Records.count(b.id) == 0);
                const double score = Distance(a.x, a.y, b.x, b.y)
                                     + repeatPenalty(a.id) + repeatPenalty(b.id);
                if (score < best && m_Records.size() + needed <= RecordLimit)
                {
                    first = &a;
                    second = &b;
                    best = score;
                }
            }
        }
        if (first && second)
        {
            m_Duel = {first->id, second->id};
            first->rivalId = second->id;
            second->rivalId = first->id;
            AccountForAftermath(m_Records.try_emplace(first->id).first->second);
            AccountForAftermath(m_Records.try_emplace(second->id).first->second);
            m_DuelAttacks = {};
            m_DuelStarted = m_Time;
        }
    }

    void NpcWorld::UpdateResidentDuel(double dt, double playerX, double playerY)
    {
        if (dt <= 0)
        {
            return;
        }
        if (!m_Duel[0] && m_Time >= m_NextDuel)
        {
            StartResidentDuel(playerX, playerY);
        }
        if (!m_Duel[0])
        {
            return;
        }
        Npc* first = FindMutable(m_Duel[0]);
        Npc* second = FindMutable(m_Duel[1]);
        if (!first || !second || m_Time - m_DuelStarted >= DuelTimeout
            || Distance(first->x, first->y, playerX, playerY) > DuelViewDistance + 4
            || Distance(second->x, second->y, playerX, playerY) > DuelViewDistance + 4)
        {
            EndResidentDuel();
            return;
        }

        // Both attacks resolve before knockouts are applied, including a simultaneous hit.
        const double tick = std::min(.05, dt);
        const float firstHit = AdvanceAttack(*first, m_DuelAttacks[0], tick, second->x, second->y, false);
        const float secondHit = AdvanceAttack(*second, m_DuelAttacks[1], tick, first->x, first->y, false);
        first->health = std::max(0.f, first->health - secondHit);
        second->health = std::max(0.f, second->health - firstHit);
        if (first->health == 0 || second->health == 0)
        {
            const uint64_t winner = first->health > 0 ? first->id : (second->health > 0 ? second->id : 0);
            EndResidentDuel(winner);
        }
    }

    void NpcWorld::FinishCombatant(uint64_t id, double started, bool wonDuel)
    {
        const auto found = m_Records.find(id);
        if (found == m_Records.end())
        {
            return;
        }
        auto& record = found->second;
        record.pausedWork += m_Time - started;
        if (Npc* npc = FindMutable(id))
        {
            if (npc->health <= 0)
            {
                record.recoveryUntil = m_Time + RecoverySeconds;
                record.defeatedX = npc->x;
                record.defeatedY = npc->y;
                record.pausedWork += RecoverySeconds;
                record.defeats = std::min(DefeatLimit, record.defeats + 1);
                record.aftermath.reset();
            }
            else if (wonDuel)
            {
                Npc route = *npc;
                EvaluateSchedule(route, std::max(0.0, m_Time - record.pausedWork));
                const double walk = Distance(npc->x, npc->y, route.x, route.y)
                                    / Info(npc->job).walkSpeed;
                record.aftermath = Record::Aftermath{npc->x, npc->y, m_Time, DuelRestSeconds + walk,
                                                      npc->health};
            }
            EvaluateResident(*npc);
        }
    }

    void NpcWorld::EndResidentDuel(uint64_t winner)
    {
        if (m_Duel[0])
        {
            FinishCombatant(m_Duel[0], m_DuelStarted, m_Duel[0] == winner);
            FinishCombatant(m_Duel[1], m_DuelStarted, m_Duel[1] == winner);
            m_LastDuel = m_Duel;
            m_Duel = {};
            m_NextDuel = m_Time + DuelInterval;
        }
    }

    void NpcWorld::EndConflict()
    {
        FinishCombatant(m_EnemyId, m_ConflictStarted);
        m_EnemyId = 0;
        m_PlayerAttack = {};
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
            if (record.aftermath)
            {
                const auto& after = *record.aftermath;
                if (IsMerchant(entry.first) || record.recoveryUntil > m_Time
                    || !std::isfinite(after.health) || after.health <= 0
                    || !std::isfinite(after.x) || std::abs(after.x) >= 1.0e7
                    || !std::isfinite(after.y) || std::abs(after.y) >= 1.0e7
                    || !std::isfinite(after.since) || after.since < 0 || after.since > m_Time
                    || !std::isfinite(after.duration) || after.duration < 0
                    || (after.duration > 0 && after.duration < DuelRestSeconds)
                    || after.duration > MaxAftermathSeconds)
                {
                    return false;
                }
            }
        }
        return true;
    }

    void NpcWorld::Write(std::ostream& output) const
    {
        const bool extended = std::any_of(m_Records.begin(), m_Records.end(),
                                          [](const auto& entry) { return entry.second.aftermath.has_value(); });
        output << (extended ? "NPC_WORLD_V2 " : "NPC_WORLD ") << m_Time << ' ' << m_Kits
               << ' ' << m_Records.size() << '\n';
        for (const auto& entry : m_Records)
        {
            const auto& record = entry.second;
            // Save the time already spent in an encounter even though the
            // encounter itself ends when the player leaves or reloads.
            double activePause = 0;
            if (entry.first == m_EnemyId)
            {
                activePause = m_Time - m_ConflictStarted;
            }
            else if (entry.first == m_Duel[0] || entry.first == m_Duel[1])
            {
                activePause = m_Time - m_DuelStarted;
            }
            output << entry.first << ' ' << record.recoveryUntil << ' ' << record.defeatedX << ' '
                   << record.defeatedY << ' ' << record.pausedWork + activePause << ' '
                   << record.defeats << ' ' << record.stockCycle << ' ' << record.stock.kits << ' '
                   << record.stock.cores;
            if (extended)
            {
                output << ' ' << (record.aftermath ? 1 : 0);
                if (record.aftermath)
                {
                    const auto& after = *record.aftermath;
                    output << ' ' << after.x << ' ' << after.y << ' ' << after.since << ' '
                           << after.duration << ' ' << after.health;
                }
            }
            output << '\n';
        }
    }

    bool NpcWorld::Read(std::istream& input)
    {
        NpcWorld candidate;
        std::string token;
        size_t count = 0;
        if (!(input >> token >> candidate.m_Time >> candidate.m_Kits >> count)
            || (token != "NPC_WORLD" && token != "NPC_WORLD_V2") || count > RecordLimit)
        {
            return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            uint64_t id = 0;
            Record record;
            if (!(input >> id >> record.recoveryUntil >> record.defeatedX >> record.defeatedY
                  >> record.pausedWork >> record.defeats >> record.stockCycle >> record.stock.kits
                  >> record.stock.cores))
            {
                return false;
            }
            if (token == "NPC_WORLD_V2")
            {
                int present = 0;
                if (!(input >> present) || (present != 0 && present != 1))
                {
                    return false;
                }
                if (present)
                {
                    Record::Aftermath after{};
                    if (!(input >> after.x >> after.y >> after.since >> after.duration >> after.health))
                    {
                        return false;
                    }
                    record.aftermath = after;
                }
            }
            if (!candidate.m_Records.emplace(id, record).second)
            {
                return false;
            }
        }
        if (!candidate.Valid())
        {
            return false;
        }
        candidate.m_NextDuel = candidate.m_Time + OpeningDuelDelay;
        *this = std::move(candidate);
        return true;
    }
} // namespace echo
