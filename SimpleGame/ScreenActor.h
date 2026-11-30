#pragma once
#include "Actor.h"

namespace prototype
{
    enum class ScreenElement
    {
        Hud,
        QuestTracker,
        Minimap,
        AreaMap,
        CombatHud,
        DeathFlash,
        QuestJournal,
        Dialogue,
        Journal,
        Shop
    };

    class ScreenActor : public Actor
    {
    public:
        ScreenActor(std::string name, ScreenElement element, double order);
        void Update(double dt, const SceneContext& context) override;
        void Draw(RenderContext& context) const override;

    private:
        ScreenElement m_Element;
    };
} // namespace prototype
