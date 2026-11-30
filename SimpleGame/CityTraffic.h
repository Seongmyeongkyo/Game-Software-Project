#pragma once

#include "Actor.h"

namespace prototype
{
    class CityTraffic : public Actor
    {
    public:
        CityTraffic();
        void Update(double dt, const SceneContext& context) override;

    private:
        int m_DistrictX = 0;
        int m_DistrictY = 0;
        bool m_Ready = false;
    };
} // namespace prototype
