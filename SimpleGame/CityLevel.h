#pragma once
#include "Level.h"

namespace prototype
{
    class CityLevel : public Level
    {
    public:
        CityLevel();

    protected:
        void PopulateCell(Actor& cell, int x, int y) override;
    };
} // namespace prototype
