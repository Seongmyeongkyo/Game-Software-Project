#pragma once
#include "SceneContext.h"
#include "Renderer.h"
#include "WorldLayout.h"
#include <initializer_list>

namespace prototype
{
    // Reusable artwork routines. Placement, ownership and interaction live in actors.
    class SceneDrawing
    {
    public:
        explicit SceneDrawing(RenderContext& context)
            : draw(&context.renderer),
              game(&context.state),
              view(&context.view),
              graph(&context.graph)
        {
        }

        Vec2 Iso(double x, double y, float z = 0);
        void Poly(std::initializer_list<Vec2> points, Color color);
        void Label(float x,
                   float y,
                   const std::wstring& text,
                   float size = 16,
                   Color color = layout::C(0xDDE8EE),
                   int weight = 400);
        void Diamond(double x, double y, float rx, float ry, Color color, float z = 0);
        void Ellipse(float x, float y, float rx, float ry, Color color);
        void Ring(float x, float y, float rx, float ry, float thickness, Color color);
        void AttackRange(double x, double y);
        void Box(double x,
                 double y,
                 double width,
                 double depth,
                 float height,
                 Color color,
                 float base = 0);
        void Panel(float x, float y, float w, float h, float opacity = .93f);
        void KeyCap(float x, float y, const std::wstring& key, const std::wstring& name);
        void PlayerAvatar(Vec2 p, Color coat);
        void SeaAvatar(Vec2 p);
        void Character(double x,
                       double y,
                       Color coat,
                       bool player,
                       bool spirit = false,
                       int id = 0);
        Color QuestColor(echo::QuestTarget target);
        void QuestNpc(const echo::QuestAnchor& anchor);
        void QuestObject(const echo::QuestAnchor& anchor);
        void Building(double x, double y);
        void Lamp(double x, double y);
        void Tree(double x, double y, uint32_t seed);
        void Crystal(double x, double y, float height = 65);
        void Portal(double x, double y);
        void Cafe(double x, double y);
        void Planter(double x, double y);
        void Bench(double x, double y);
        void DiscoveryMarker(int cx, int cy, double x, double y);
        void Backdrop();
        void Tile(double x, double y, int cellX, int cellY);
        void Hub(double x, double y);
        void Arena(double x, double y);
        void AmbientParticle(int index);
        void Sea(double x, double y);
        void Minimap();
        void QuestText(float x,
                       float y,
                       const std::wstring& text,
                       float size,
                       Color color,
                       double columns,
                       size_t maximumLines,
                       int weight = 400);
        std::wstring QuestDestination(const echo::QuestEntry& entry);
        void QuestTracker();
        std::wstring QuestRewardText(const echo::QuestEntry& entry);
        void QuestJournal();
        void Hud();
        void JournalPanel();

    private:
        Renderer* draw;
        const echo::GameState* game;
        const View* view;
        const SceneGraph* graph;
    };
} // namespace prototype
