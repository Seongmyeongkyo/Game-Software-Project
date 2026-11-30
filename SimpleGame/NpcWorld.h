#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace echo
{
    struct Growth;

    enum class NpcJob
    {
        Merchant,
        Salvager,
        Surveyor,
        Guard,
        Restorer
    };

    struct Npc
    {
        uint64_t id = 0;
        NpcJob job = NpcJob::Merchant;
        const wchar_t* name = L"";
        double homeX = 0;
        double homeY = 0;
        double x = 0;
        double y = 0;
        float health = 0;
        float maxHealth = 0;
        unsigned station = 0;
        uint64_t completedRoutes = 0;
        float workProgress = 0;
        bool moving = false;
        bool defeated = false;
        bool hostile = false;
    };

    struct TradeOption
    {
        const wchar_t* name;
        const wchar_t* detail;
        int fragments;
    };

    struct ShopStock
    {
        int kits = 3;
        int cores = 1;
    };

    class NpcWorld
    {
    public:
        static constexpr double InteractionRange = 2.2;
        static constexpr int KitLimit = 99;
        static constexpr int KitHealing = 35;

        void Update(double dt, bool inLumia, double playerX, double playerY);
        const std::vector<Npc>& Nearby() const;
        std::vector<Npc> MonitorRoster() const;
        double RecoveryRemaining(uint64_t id) const;
        const Npc* Find(uint64_t id) const;
        static const wchar_t* JobName(NpcJob job);
        static const wchar_t* Goal(NpcJob job);
        static const wchar_t* Activity(const Npc& npc);
        static const wchar_t* CompletedWork(NpcJob job);
        static const std::array<TradeOption, 3>& TradeOptions();
        double WorldTime() const;
        int Kits() const;

        bool Challenge(uint64_t id, double playerX, double playerY, std::wstring& message);
        const Npc* Enemy() const;
        bool DamageEnemy(uint64_t id, float damage, std::wstring& message);
        float Counterattack(double dt, double playerX, double playerY);
        void EndConflict();

        bool CanTrade(uint64_t id, double playerX, double playerY) const;
        ShopStock Stock(uint64_t id) const;
        bool OfferAvailable(uint64_t id, unsigned option, const Growth& growth) const;
        bool Trade(uint64_t id,
                   unsigned option,
                   double playerX,
                   double playerY,
                   Growth& growth,
                   std::wstring& message);
        bool UseKit(float& health, float maximumHealth, std::wstring& message);

        bool Valid() const;
        void Write(std::ostream& output) const;
        bool Read(std::istream& input);

    private:
        struct Record
        {
            double recoveryUntil = 0;
            double defeatedX = 0;
            double defeatedY = 0;
            double pausedWork = 0;
            unsigned defeats = 0;
            uint64_t stockCycle = 0;
            ShopStock stock;
        };

        Npc* FindMutable(uint64_t id);
        void RefreshRoster(int regionX, int regionY);
        void EvaluateResident(Npc& npc) const;
        uint64_t StockCycle() const;

        std::map<uint64_t, Record> m_Records;
        std::vector<Npc> m_Nearby;
        double m_Time = 0;
        int m_Kits = 0;
        int m_RegionX = 0;
        int m_RegionY = 0;
        bool m_RosterReady = false;
        bool m_RegionVisited = false;
        uint64_t m_EnemyId = 0;
        double m_ConflictStarted = 0;
        double m_AttackCooldown = 0;
    };
} // namespace echo
