#include "stdafx.h"
#include "Actor.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace prototype
{
    Actor::Actor(std::string name, ActorLayer layer)
        : m_Name(std::move(name)),
          m_Layer(layer)
    {
        if (m_Name.empty() || m_Name.find('/') != std::string::npos)
        {
            throw std::invalid_argument("Actor names must be nonempty path segments");
        }
    }

    const std::string& Actor::Name() const
    {
        return m_Name;
    }

    Actor* Actor::Parent()
    {
        return m_Parent;
    }

    const Actor* Actor::Parent() const
    {
        return m_Parent;
    }

    const std::vector<std::unique_ptr<Actor>>& Actor::Children() const
    {
        return m_Children;
    }

    Actor& Actor::AddChild(std::unique_ptr<Actor> child)
    {
        if (!child || child->m_Parent || FindChild(child->Name()))
        {
            throw std::invalid_argument("An actor needs one owner and a unique sibling name");
        }
        for (const Actor* ancestor = this; ancestor; ancestor = ancestor->m_Parent)
        {
            if (ancestor == child.get())
            {
                // The caller still owns the ancestor; do not delete it on failure.
                child.release();
                throw std::invalid_argument("Scene graph cycles are not permitted");
            }
        }
        child->m_Parent = this;
        m_Children.push_back(std::move(child));
        m_ChildIndex[m_Children.back()->Name()] = m_Children.back().get();
        return *m_Children.back();
    }

    Actor* Actor::FindChild(const std::string& name)
    {
        return const_cast<Actor*>(static_cast<const Actor*>(this)->FindChild(name));
    }

    const Actor* Actor::FindChild(const std::string& name) const
    {
        const auto found = m_ChildIndex.find(name);
        return found != m_ChildIndex.end() && !found->second->PendingDestroy() ? found->second
                                                                               : nullptr;
    }

    bool Actor::IsTraversing() const
    {
        return m_Traversing || (m_Parent && m_Parent->IsTraversing());
    }

    std::unique_ptr<Actor> Actor::DetachChild(const std::string& name)
    {
        if (IsTraversing())
        {
            throw std::logic_error("Use Destroy during actor updates; detach between traversals");
        }
        const Actor* target = FindChild(name);
        for (auto entry = m_Children.begin(); entry != m_Children.end(); ++entry)
        {
            if (entry->get() == target)
            {
                auto child = std::move(*entry);
                m_Children.erase(entry);
                m_ChildIndex.erase(name);
                child->m_Parent = nullptr;
                return child;
            }
        }
        return nullptr;
    }

    bool Actor::RemoveChild(const std::string& name)
    {
        return static_cast<bool>(DetachChild(name));
    }

    void Actor::Destroy()
    {
        m_PendingDestroy = true;
    }

    bool Actor::PendingDestroy() const
    {
        return m_PendingDestroy;
    }

    void Actor::SetPosition(double x, double y, double z)
    {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        {
            throw std::invalid_argument("Actor position must be finite");
        }
        m_Position = {x, y, z};
    }

    ActorPosition Actor::LocalPosition() const
    {
        return m_Position;
    }

    ActorPosition Actor::WorldPosition() const
    {
        ActorPosition result = m_Position;
        for (const Actor* parent = m_Parent; parent; parent = parent->m_Parent)
        {
            result.x += parent->m_Position.x;
            result.y += parent->m_Position.y;
            result.z += parent->m_Position.z;
        }
        return result;
    }

    void Actor::SetEnabled(bool enabled)
    {
        m_Enabled = enabled;
    }

    void Actor::SetVisible(bool visible)
    {
        m_Visible = visible;
    }

    bool Actor::IsEnabled() const
    {
        return !m_PendingDestroy && m_Enabled && (!m_Parent || m_Parent->IsEnabled());
    }

    bool Actor::IsVisible() const
    {
        return !m_PendingDestroy && m_Visible && m_ContentVisible
               && (!m_Parent || m_Parent->IsVisible());
    }

    void Actor::SetContentVisible(bool visible)
    {
        m_ContentVisible = visible;
    }

    ActorLayer Actor::Layer() const
    {
        return m_Layer;
    }

    void Actor::SetScreenSpace(bool screenSpace)
    {
        m_ScreenSpace = screenSpace;
    }

    bool Actor::IsScreenSpace() const
    {
        return m_ScreenSpace || (m_Parent && m_Parent->IsScreenSpace());
    }

    void Actor::SetSortOrder(double order)
    {
        if (!std::isfinite(order))
        {
            throw std::invalid_argument("Sort order must be finite");
        }
        m_SortOrder = order;
    }

    double Actor::SortDepth() const
    {
        const auto position = WorldPosition();
        const bool followsGround = m_Layer == ActorLayer::World || m_Layer == ActorLayer::Ground
                                   || m_Layer == ActorLayer::Scenery;
        return m_SortOrder + (followsGround ? position.x + position.y : 0.0);
    }

    void Actor::SetCollider(double halfWidth, double halfDepth, double clearance)
    {
        if (!std::isfinite(halfWidth) || !std::isfinite(halfDepth) || !std::isfinite(clearance)
            || halfWidth < 0 || halfDepth < 0 || clearance < 0)
        {
            throw std::invalid_argument("Collider extents must be finite and nonnegative");
        }
        m_HalfWidth = halfWidth;
        m_HalfDepth = halfDepth;
        m_Clearance = clearance;
    }

    bool Actor::Blocks(double x, double y) const
    {
        const auto position = WorldPosition();
        return IsEnabled() && m_HalfWidth > 0 && m_HalfDepth > 0
               && std::abs(x - position.x) < m_HalfWidth + m_Clearance
               && std::abs(y - position.y) < m_HalfDepth + m_Clearance;
    }

    void Actor::SetInteraction(const ActorInteraction& interaction)
    {
        if (!std::isfinite(interaction.radius) || interaction.radius < 0)
        {
            throw std::invalid_argument("Interaction radius must be finite and nonnegative");
        }
        m_Interaction = interaction;
    }

    const ActorInteraction& Actor::Interaction() const
    {
        return m_Interaction;
    }

    void Actor::Update(double, const SceneContext&)
    {
    }

    void Actor::Draw(RenderContext&) const
    {
    }

    void Actor::Tick(double dt, const SceneContext& context)
    {
        if (!IsEnabled())
        {
            return;
        }
        m_Traversing = true;
        try
        {
            Update(dt, context);
            const size_t count = m_Children.size();
            for (size_t index = 0; index < count && IsEnabled(); ++index)
            {
                m_Children[index]->Tick(dt, context);
            }
        }
        catch (...)
        {
            m_Traversing = false;
            throw;
        }
        m_Traversing = false;
    }

    void Actor::Prune()
    {
        for (const auto& child : m_Children)
        {
            if (child->PendingDestroy())
            {
                const auto indexed = m_ChildIndex.find(child->Name());
                if (indexed != m_ChildIndex.end() && indexed->second == child.get())
                {
                    m_ChildIndex.erase(indexed);
                }
            }
        }
        m_Children.erase(std::remove_if(m_Children.begin(),
                                        m_Children.end(),
                                        [](const std::unique_ptr<Actor>& actor)
                                        {
                                            return actor->PendingDestroy();
                                        }),
                         m_Children.end());
        for (const auto& child : m_Children)
        {
            child->Prune();
        }
    }
} // namespace prototype
