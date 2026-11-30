#pragma once

#include "SceneGraph.h"
#include "SceneContext.h"
#include <map>

namespace prototype
{
    // GameState remains the authoritative saved model. A level owns reusable
    // actor instances and synchronizes only the visible model objects by ID.
    class Level
    {
    public:
        explicit Level(int realm);
        virtual ~Level() = default;
        int Realm() const;
        SceneGraph& Graph();
        const SceneGraph& Graph() const;
        void SetActive(bool active);
        void Update(double dt, const echo::GameState& state, const View& view);
        void Render(RenderContext& context) const;
        bool IsBlocked(double x, double y);
        std::vector<InteractionHit> Interactions(double x, double y) const;

    protected:
        Actor& Group(const std::string& name);
        void PlaceQuestActors();
        virtual void PopulateCell(Actor& cell, int x, int y) = 0;
        virtual void SynchronizeEntities(const echo::GameState& state);
        virtual void OnEnter();
        virtual void OnExit();

    private:
        void StreamTerrain(double x, double y);
        Actor& EnsureCell(int x, int y);
        void StreamDiscoveries(double x, double y);

        int m_Realm;
        bool m_Active = false;
        SceneGraph m_Graph;
        std::map<std::pair<int, int>, Actor*> m_Cells;
        int m_CenterX = 0;
        int m_CenterY = 0;
        bool m_TerrainReady = false;
    };
} // namespace prototype
