#pragma once
#include "Level.h"
#include <map>
#include <memory>

namespace prototype
{
    class LevelManager
    {
    public:
        LevelManager();
        void Register(std::unique_ptr<Level> level);
        Level& Get(int realm);
        void Update(double dt, const echo::GameState& state, const View& view);
        void Render(Renderer& renderer, const echo::GameState& state, const View& view);
        bool IsBlocked(double x, double y, int realm);
        std::vector<InteractionHit> Interactions(const echo::GameState& state, const View& view);

    private:
        Level& Activate(int realm);
        std::map<int, std::unique_ptr<Level>> m_Levels;
        Level* m_Active = nullptr;
    };
} // namespace prototype
