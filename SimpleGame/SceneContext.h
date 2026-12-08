#pragma once

#include <cstddef>
#include "GameState.h"
#include "Dialogue.h"

class Renderer;

namespace prototype
{
    class SceneGraph;

    struct View
    {
        double cameraX = 0;
        double cameraY = 0;
        double time = 0;
        float attack = 0;
        float deathFlash = 0;
        bool dialogueOpen = false;
        bool journalOpen = false;
        bool helpOpen = false;
        bool questsOpen = false;
        int questTab = 0;
        bool questRestartPending = false;
        bool mapOpen = false;
        bool mapMonsters = false;
        size_t mapSelection = 0;
        bool guarding = false;
        uint64_t shopNpc = 0;
        narrative::DialogueState dialogue;
    };

    struct SceneContext
    {
        const echo::GameState& state;
        const View& view;
    };

    struct RenderContext
    {
        Renderer& renderer;
        const echo::GameState& state;
        const View& view;
        const SceneGraph& graph;
    };
} // namespace prototype
