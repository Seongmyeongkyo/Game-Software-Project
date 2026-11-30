#pragma once

#include "Actor.h"

namespace prototype
{
    struct InteractionHit
    {
        const Actor* actor = nullptr;
        ActorInteraction interaction;
        double distance = 0;
    };

    class SceneGraph
    {
    public:
        SceneGraph();
        Actor& Root();
        const Actor& Root() const;
        Actor* Find(const std::string& path);
        const Actor* Find(const std::string& path) const;
        void Update(double dt, const SceneContext& context);
        std::vector<const Actor*> Actors() const;
        std::vector<const Actor*> DrawOrder() const;
        std::vector<InteractionHit> Interactions(double x, double y) const;
        bool IsBlocked(double x, double y) const;
        size_t Size() const;

    private:
        Actor m_Root;
    };
} // namespace prototype
