#pragma once
#include "Actor.h"
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace prototype
{
    // Reconcile a visible set without recreating surviving actors or retaining
    // pointers into vectors that combat and save loading can reallocate.
    class ActorCollection
    {
    public:
        explicit ActorCollection(Actor& group)
            : m_Group(group)
        {
            for (const auto& actor : group.Children())
            {
                if (!actor->PendingDestroy())
                {
                    m_Existing.emplace(actor->Name(), actor.get());
                }
            }
        }

        ~ActorCollection()
        {
            for (const auto& entry : m_Existing)
            {
                if (m_Seen.find(entry.first) == m_Seen.end())
                {
                    entry.second->Destroy();
                }
            }
        }

        ActorCollection(const ActorCollection&) = delete;
        ActorCollection& operator=(const ActorCollection&) = delete;

        template <typename T, typename... Args> T& Touch(const std::string& name, Args&&... args)
        {
            m_Seen.insert(name);
            const auto existing = m_Existing.find(name);
            if (existing != m_Existing.end())
            {
                auto* actor = dynamic_cast<T*>(existing->second);
                if (!actor)
                {
                    throw std::logic_error("Actor ID changed type");
                }
                return *actor;
            }
            T& actor = m_Group.Spawn<T>(std::forward<Args>(args)...);
            if (actor.Name() != name)
            {
                throw std::logic_error("Actor ID mismatch");
            }
            m_Existing.emplace(name, &actor);
            return actor;
        }

    private:
        Actor& m_Group;
        std::unordered_map<std::string, Actor*> m_Existing;
        std::unordered_set<std::string> m_Seen;
    };
} // namespace prototype
