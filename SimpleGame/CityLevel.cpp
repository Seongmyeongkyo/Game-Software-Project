#include "stdafx.h"
#include "CityLevel.h"
#include "CityArchitecture.h"
#include "CityTraffic.h"
#include "WorldActors.h"
#include "WorldLayout.h"

namespace prototype
{
    CityLevel::CityLevel()
        : Level(0)
    {
        auto& landmarks = Group("landmarks");
        auto& postOffice = landmarks.Spawn<DecorationActor>("cafe", DecorationKind::Cafe);
        postOffice.SetPosition(layout::CafeX, layout::CafeY);
        AddPostOfficeHologram(postOffice);
        landmarks.Spawn<DecorationActor>("planter-west", DecorationKind::Planter)
            .SetPosition(-3, -1);
        landmarks.Spawn<DecorationActor>("planter-east", DecorationKind::Planter).SetPosition(3, 2);
        landmarks.Spawn<DecorationActor>("bench-north", DecorationKind::Bench)
            .SetPosition(-1.25, 3);
        landmarks.Spawn<DecorationActor>("bench-south", DecorationKind::Bench).SetPosition(3, -4);
        landmarks.Spawn<DecorationActor>("taxi-pad", DecorationKind::TaxiPad).SetPosition(3.5, 3.5);
        Graph().Root().Spawn<CityTraffic>();
        PlaceQuestActors();
    }

    void CityLevel::PopulateCell(Actor& cell, int x, int y)
    {
        if (layout::CityBuildingAt(x, y))
        {
            cell.Spawn<CityBuilding>(x, y);
        }
        if (layout::Mod(x, 6) == 1 && layout::Mod(y, 6) == 1
            && (std::abs(x) > 3 || std::abs(y) > 3))
        {
            cell.Spawn<DecorationActor>("lamp", DecorationKind::Lamp).SetDrawDistance(15);
        }
    }
} // namespace prototype
