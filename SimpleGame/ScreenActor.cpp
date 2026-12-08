#include "stdafx.h"
#include "ScreenActor.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"

namespace prototype
{
    ScreenActor::ScreenActor(std::string name, ScreenElement element, double order)
        : Actor(std::move(name), ActorLayer::Overlay),
          m_Element(element)
    {
        SetScreenSpace(true);
        SetSortOrder(order);
    }

    void ScreenActor::Update(double, const SceneContext& context)
    {
        const auto& view = context.view;
        const bool cinematic = view.dialogueOpen && view.dialogue.CinematicActive();
        const bool panelOpen = view.dialogueOpen || view.questsOpen || view.mapOpen
                               || view.journalOpen || view.helpOpen || view.shopNpc != 0;
        switch (m_Element)
        {
        case ScreenElement::Hud:
        case ScreenElement::Minimap:
        case ScreenElement::QuestTracker:
            SetContentVisible(!panelOpen);
            break;
        case ScreenElement::AreaMap:
            SetContentVisible(!cinematic && view.mapOpen);
            break;
        case ScreenElement::CombatHud:
            SetContentVisible(!panelOpen && context.state.realm == 1);
            break;
        case ScreenElement::DeathFlash:
            SetContentVisible(!cinematic && view.deathFlash > 0);
            break;
        case ScreenElement::QuestJournal:
            SetContentVisible(!cinematic && view.questsOpen);
            break;
        case ScreenElement::Dialogue:
            SetContentVisible(view.dialogueOpen);
            break;
        case ScreenElement::Journal:
            SetContentVisible(!cinematic && !view.questsOpen
                              && (view.journalOpen || view.helpOpen));
            break;
        case ScreenElement::Shop:
            SetContentVisible(view.shopNpc != 0 && context.state.realm == 1);
            break;
        }
    }

    void ScreenActor::Draw(RenderContext& context) const
    {
        SceneDrawing drawing(context);
        switch (m_Element)
        {
        case ScreenElement::Hud:
            drawing.Hud();
            break;
        case ScreenElement::QuestTracker:
            drawing.QuestTracker();
            break;
        case ScreenElement::Minimap:
            drawing.Minimap();
            break;
        case ScreenElement::AreaMap:
            drawing.AreaMap();
            break;
        case ScreenElement::CombatHud:
            combat_visuals::DrawHud(context.renderer, context.state.combat);
            break;
        case ScreenElement::DeathFlash:
            context.renderer.Rect(0,
                                  0,
                                  1440,
                                  900,
                                  layout::C(0x9BE8DD, context.view.deathFlash * .18f));
            break;
        case ScreenElement::QuestJournal:
            drawing.QuestJournal();
            break;
        case ScreenElement::Dialogue:
            narrative::Draw(context.renderer, context.view.dialogue, context.view.time,
                            context.state.realm == 1);
            break;
        case ScreenElement::Journal:
            drawing.JournalPanel();
            break;
        case ScreenElement::Shop:
            drawing.Shop();
            break;
        }
    }
} // namespace prototype
