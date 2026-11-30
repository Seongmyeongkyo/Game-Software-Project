#pragma once
#include "Level.h"

namespace prototype
{
    class LumiaLevel : public Level
    {
    public:
        LumiaLevel();

    protected:
        void PopulateCell(Actor& cell, int x, int y) override;
        void SynchronizeEntities(const echo::GameState& state) override;
    };
} // namespace prototype
