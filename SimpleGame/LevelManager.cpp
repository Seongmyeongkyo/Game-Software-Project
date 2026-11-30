#include "stdafx.h"
#include "LevelManager.h"
#include "CityLevel.h"
#include "LumiaLevel.h"
#include <stdexcept>

namespace prototype
{
    LevelManager::LevelManager()
    {
        Register(std::make_unique<CityLevel>());
        Register(std::make_unique<LumiaLevel>());
    }

    void LevelManager::Register(std::unique_ptr<Level> level)
    {
        if (!level || m_Levels.find(level->Realm()) != m_Levels.end())
        {
            throw std::invalid_argument("Level realm must be registered once");
        }
        const int realm = level->Realm();
        m_Levels.emplace(realm, std::move(level));
    }

    Level& LevelManager::Get(int realm)
    {
        const auto found = m_Levels.find(realm);
        if (found == m_Levels.end())
        {
            throw std::out_of_range("Unknown realm");
        }
        return *found->second;
    }

    Level& LevelManager::Activate(int realm)
    {
        Level& next = Get(realm);
        if (m_Active != &next)
        {
            if (m_Active)
            {
                m_Active->SetActive(false);
            }
            m_Active = &next;
            m_Active->SetActive(true);
        }
        return next;
    }

    void LevelManager::Update(double dt, const echo::GameState& state, const View& view)
    {
        Activate(state.realm).Update(dt, state, view);
    }

    void LevelManager::Render(Renderer& renderer, const echo::GameState& state, const View& view)
    {
        // Inputs can request a redraw before the next simulation tick.
        Update(0, state, view);
        RenderContext context{renderer, state, view, m_Active->Graph()};
        m_Active->Render(context);
    }

    bool LevelManager::IsBlocked(double x, double y, int realm)
    {
        return Activate(realm).IsBlocked(x, y);
    }

    std::vector<InteractionHit> LevelManager::Interactions(const echo::GameState& state,
                                                           const View& view)
    {
        Update(0, state, view);
        return m_Active->Interactions(state.x, state.y);
    }
} // namespace prototype
