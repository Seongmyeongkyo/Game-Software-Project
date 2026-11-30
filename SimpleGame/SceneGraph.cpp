#include "stdafx.h"
#include "SceneGraph.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>

namespace prototype
{
    namespace
    {
        void Visit(const Actor& actor, const std::function<void(const Actor&)>& visitor)
        {
            visitor(actor);
            for (const auto& child : actor.Children())
            {
                Visit(*child, visitor);
            }
        }
    } // namespace

    SceneGraph::SceneGraph()
        : m_Root("root")
    {
    }

    Actor& SceneGraph::Root()
    {
        return m_Root;
    }

    const Actor& SceneGraph::Root() const
    {
        return m_Root;
    }

    Actor* SceneGraph::Find(const std::string& path)
    {
        return const_cast<Actor*>(static_cast<const SceneGraph*>(this)->Find(path));
    }

    const Actor* SceneGraph::Find(const std::string& path) const
    {
        const Actor* node = &m_Root;
        size_t start = path.empty() || path.front() != '/' ? 0 : 1;
        while (start < path.size())
        {
            const size_t end = path.find('/', start);
            const std::string segment = path.substr(start, end - start);
            node = node->FindChild(segment);
            if (!node)
            {
                return nullptr;
            }
            if (end == std::string::npos)
            {
                break;
            }
            start = end + 1;
        }
        return node;
    }

    void SceneGraph::Update(double dt, const SceneContext& context)
    {
        if (!std::isfinite(dt) || dt < 0)
        {
            throw std::invalid_argument("Invalid scene delta");
        }
        m_Root.Prune();
        m_Root.Tick(dt, context);
        m_Root.Prune();
    }

    std::vector<const Actor*> SceneGraph::Actors() const
    {
        std::vector<const Actor*> actors;
        Visit(m_Root,
              [&](const Actor& actor)
              {
                  if (actor.IsEnabled())
                  {
                      actors.push_back(&actor);
                  }
              });
        return actors;
    }

    std::vector<const Actor*> SceneGraph::DrawOrder() const
    {
        auto actors = Actors();
        actors.erase(std::remove_if(actors.begin(),
                                    actors.end(),
                                    [](const Actor* actor)
                                    {
                                        return !actor->IsVisible();
                                    }),
                     actors.end());
        std::stable_sort(actors.begin(),
                         actors.end(),
                         [](const Actor* a, const Actor* b)
                         {
                             return a->Layer() != b->Layer() ? a->Layer() < b->Layer()
                                                             : a->SortDepth() < b->SortDepth();
                         });
        return actors;
    }

    std::vector<InteractionHit> SceneGraph::Interactions(double x, double y) const
    {
        std::vector<InteractionHit> hits;
        Visit(m_Root,
              [&](const Actor& actor)
              {
                  const auto& interaction = actor.Interaction();
                  if (!actor.IsEnabled() || !actor.IsVisible()
                      || interaction.kind == InteractionKind::None)
                  {
                      return;
                  }
                  const auto position = actor.WorldPosition();
                  const double distance = std::hypot(x - position.x, y - position.y);
                  if (distance < interaction.radius)
                  {
                      hits.push_back({&actor, interaction, distance});
                  }
              });
        std::stable_sort(hits.begin(),
                         hits.end(),
                         [](const InteractionHit& a, const InteractionHit& b)
                         {
                             return a.distance < b.distance;
                         });
        return hits;
    }

    bool SceneGraph::IsBlocked(double x, double y) const
    {
        bool blocked = false;
        Visit(m_Root,
              [&](const Actor& actor)
              {
                  blocked = blocked || actor.Blocks(x, y);
              });
        return blocked;
    }

    size_t SceneGraph::Size() const
    {
        size_t count = 0;
        Visit(m_Root,
              [&](const Actor& actor)
              {
                  if (!actor.PendingDestroy())
                  {
                      ++count;
                  }
              });
        return count;
    }
} // namespace prototype
