#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

namespace prototype
{
    struct SceneContext;
    struct RenderContext;

    struct ActorPosition
    {
        double x = 0;
        double y = 0;
        double z = 0;
    };

    enum class ActorLayer
    {
        Background,
        Ground,
        Scenery,
        GroundEffect,
        World,
        Effect,
        Atmosphere,
        Overlay
    };

    enum class InteractionKind
    {
        None,
        Quest,
        Echo,
        Resident,
        Discovery,
        Portal
    };

    struct ActorInteraction
    {
        InteractionKind kind = InteractionKind::None;
        int target = 0;
        uint64_t entityId = 0;
        int cellX = 0;
        int cellY = 0;
        double radius = 0;
        std::wstring label;
    };

    // A node owns its children. Translations (including height) compose through
    // the hierarchy; visibility and enabled state are inherited independently.
    class Actor
    {
    public:
        explicit Actor(std::string name, ActorLayer layer = ActorLayer::World);
        virtual ~Actor() = default;
        Actor(const Actor&) = delete;
        Actor& operator=(const Actor&) = delete;
        Actor(Actor&&) = delete;
        Actor& operator=(Actor&&) = delete;

        const std::string& Name() const;
        Actor* Parent();
        const Actor* Parent() const;
        const std::vector<std::unique_ptr<Actor>>& Children() const;
        Actor& AddChild(std::unique_ptr<Actor> child);

        template <typename T, typename... Args> T& Spawn(Args&&... args)
        {
            auto child = std::make_unique<T>(std::forward<Args>(args)...);
            T& result = *child;
            AddChild(std::move(child));
            return result;
        }

        Actor* FindChild(const std::string& name);
        const Actor* FindChild(const std::string& name) const;
        std::unique_ptr<Actor> DetachChild(const std::string& name);
        bool RemoveChild(const std::string& name);
        void Destroy();
        bool PendingDestroy() const;

        void SetPosition(double x, double y, double z = 0);
        ActorPosition LocalPosition() const;
        ActorPosition WorldPosition() const;
        void SetEnabled(bool enabled);
        void SetVisible(bool visible);
        bool IsEnabled() const;
        bool IsVisible() const;
        void SetScreenSpace(bool screenSpace);
        bool IsScreenSpace() const;
        ActorLayer Layer() const;
        void SetSortOrder(double order);
        double SortDepth() const;
        void SetCollider(double halfWidth, double halfDepth, double clearance = 0);
        bool Blocks(double x, double y) const;
        void SetInteraction(const ActorInteraction& interaction);
        const ActorInteraction& Interaction() const;

        virtual void Update(double dt, const SceneContext& context);
        virtual void Draw(RenderContext& context) const;

    protected:
        // Runtime culling/conditions do not overwrite an editor's visibility switch.
        void SetContentVisible(bool visible);

    private:
        friend class SceneGraph;
        bool IsTraversing() const;
        void Tick(double dt, const SceneContext& context);
        void Prune();

        std::string m_Name;
        Actor* m_Parent = nullptr;
        std::vector<std::unique_ptr<Actor>> m_Children;
        std::unordered_map<std::string, Actor*> m_ChildIndex;
        ActorPosition m_Position;
        ActorLayer m_Layer;
        ActorInteraction m_Interaction;
        double m_SortOrder = 0;
        double m_HalfWidth = 0;
        double m_HalfDepth = 0;
        double m_Clearance = 0;
        bool m_Enabled = true;
        bool m_Visible = true;
        bool m_ContentVisible = true;
        bool m_ScreenSpace = false;
        bool m_PendingDestroy = false;
        bool m_Traversing = false;
    };
} // namespace prototype
