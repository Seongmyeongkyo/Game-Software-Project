#pragma once

namespace echo
{
    class GameState;
}

namespace prototype
{
    struct View;

    void MoveAreaMapSelection(const echo::GameState& game, View& view, int direction);
} // namespace prototype
