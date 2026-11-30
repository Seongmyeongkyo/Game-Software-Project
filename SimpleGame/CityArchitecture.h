#pragma once

#include "Actor.h"

namespace prototype
{
    class CityBuilding : public Actor
    {
    public:
        CityBuilding(int cellX, int cellY);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        uint32_t m_Seed;
        const char* m_ModelKey;
        float m_RoofHeight;
    };

    void AddPostOfficeHologram(Actor& building);
} // namespace prototype
