#include "stdafx.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"
#include "SceneGraph.h"
#include "WorldActors.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace prototype
{
    using namespace layout;

    void SceneDrawing::Minimap()
    {
        float x = 1164;
        float y = 653;
        Panel(x, y, 244, 153);
        Label(x + 17, y + 13, L"주변의 흔적", 13, C(0xAFC2D0), 600);
        for (int i = -3; i <= 3; ++i)
        {
            for (int j = -3; j <= 3; ++j)
            {
                float px = x + 122 + (i - j) * 13;
                float py = y + 88 + (i + j) * 6;
                int wx = int(std::floor(game->x)) + i;
                int wy = int(std::floor(game->y)) + j;
                const bool road = game->realm == 0 ? CityRoadTile(wx, wy) : RoadGridTile(wx, wy);
                const bool lot = game->realm == 0 && CityLotTile(wx, wy);
                Poly({Vec2(px, py - 5), Vec2(px + 11, py), Vec2(px, py + 5), Vec2(px - 11, py)},
                     C(road ? 0x355267 : (lot ? 0x3B4B60 : 0x223B4C)));
            }
        }
        auto marker = [&](double wx, double wy, Color c)
        {
            double dx = wx - game->x;
            double dy = wy - game->y;
            if (std::abs(dx) > 3.2 || std::abs(dy) > 3.2)
            {
                return;
            }
            draw->Circle(float(x + 122 + (dx - dy) * 13), float(y + 88 + (dx + dy) * 6), 3, c);
        };
        for (const Actor* actor : graph->Actors())
        {
            if (!actor->IsVisible())
            {
                continue;
            }
            const auto p = actor->WorldPosition();
            const auto& interaction = actor->Interaction();
            if (interaction.kind == InteractionKind::Portal)
            {
                marker(p.x, p.y, C(0xC9B4E2));
            }
            else if (interaction.kind == InteractionKind::Quest)
            {
                const auto target = static_cast<echo::QuestTarget>(interaction.target);
                marker(p.x,
                       p.y,
                       game->quests.Tracked().target == target ? C(0xF0D18B) : QuestColor(target));
            }
            else if (interaction.kind == InteractionKind::Echo)
            {
                marker(p.x, p.y, C(0x9AEAD8));
            }
            else if (interaction.kind == InteractionKind::Resident)
            {
                const auto* npc = game->residents.Find(interaction.entityId);
                marker(p.x,
                       p.y,
                       C(npc && npc->job == echo::NpcJob::Merchant ? 0xF0BD79 : 0x9DCDAB));
            }
            else if (interaction.kind == InteractionKind::Discovery
                     && game->HasDiscovery(game->realm, interaction.cellX, interaction.cellY))
            {
                marker(p.x, p.y, C(0xF1D093));
            }
            else if (const auto* monster = dynamic_cast<const MonsterActor*>(actor))
            {
                marker(p.x, p.y, C(monster->Data().boss ? 0xE99EB7 : 0xCF997A));
            }
            else if (dynamic_cast<const LootActor*>(actor))
            {
                marker(p.x, p.y, C(0xE9D38E));
            }
        }
        draw->Circle(x + 122, y + 88, 4, C(0x9AEAD8));
        Label(x + 17, y + 126, L"미지의 구역은 계속 이어집니다", 11, C(0x718C9D));
    }

    void SceneDrawing::QuestText(float x,
                                 float y,
                                 const std::wstring& text,
                                 float size,
                                 Color color,
                                 double columns,
                                 size_t maximumLines,
                                 int weight)
    {
        std::vector<std::wstring> lines;
        std::wstring line;
        double width = 0.0;

        for (wchar_t character : text)
        {
            const double nextWidth = character < 0x100 ? .55 : 1.0;

            if (character == L'\n' || (!line.empty() && width + nextWidth > columns))
            {
                lines.push_back(line);
                line.clear();
                width = 0.0;
            }

            if (character != L'\n')
            {
                line.push_back(character);
                width += nextWidth;
            }
        }

        if (!line.empty())
        {
            lines.push_back(line);
        }

        for (size_t index = 0; index < std::min(lines.size(), maximumLines); ++index)
        {
            std::wstring visible = lines[index];

            if (index + 1 == maximumLines && lines.size() > maximumLines)
            {
                if (!visible.empty())
                {
                    visible.pop_back();
                }
                visible += L"…";
            }

            Label(x, y + static_cast<float>(index) * (size + 7), visible, size, color, weight);
        }
    }

    std::wstring SceneDrawing::QuestDestination(const echo::QuestEntry& entry)
    {
        if (entry.realm != game->realm && entry.target != echo::QuestTarget::None)
        {
            return entry.realm == 1 ? L"[TAB] 루미아에서 계속하기" : L"[TAB] 현실 도시로 돌아가기";
        }

        for (const Actor* actor : graph->Actors())
        {
            const auto& interaction = actor->Interaction();
            if (interaction.kind == InteractionKind::Quest
                && static_cast<echo::QuestTarget>(interaction.target) == entry.target)
            {
                const auto p = actor->WorldPosition();
                return interaction.label + L"  ·  거리 "
                       + std::to_wstring(
                           static_cast<int>(std::ceil(Distance(game->x, game->y, p.x, p.y))))
                       + L" · (" + std::to_wstring(static_cast<int>(p.x)) + L", "
                       + std::to_wstring(static_cast<int>(p.y)) + L")";
            }
        }

        if (entry.target == echo::QuestTarget::Echo && !game->echoes.empty())
        {
            float distance = 1.0e8f;

            for (const auto& life : game->echoes)
            {
                distance = std::min(distance, Distance(game->x, game->y, life.x, life.y));
            }

            return L"가까운 유실체  ·  거리 "
                   + std::to_wstring(static_cast<int>(std::ceil(distance)));
        }

        return L"[K] 퀘스트에서 다음 여정 확인";
    }

    void SceneDrawing::QuestTracker()
    {
        const auto quest = game->quests.Tracked();
        const Color accent = C(0xE8CB8D);
        Panel(32, 156, 250, 194);
        Label(50, 172, L"현재 여정", 12, accent, 600);
        Label(223, 172, L"[K]", 12, C(0xB6C5C5));
        QuestText(50, 197, quest.title, 17, C(0xE6ECE8), 12.0, 2, 600);
        QuestText(50, 247, quest.objective, 12, C(0xB8C8CE), 17.5, 2);
        QuestText(50, 294, QuestDestination(quest), 10, C(0xC8BFA6), 21.5, 2);
        draw->Rect(50, 332, 212, 2, C(0x3A4C55));
        const float fraction =
            quest.required > 0
                ? std::clamp(static_cast<float>(quest.progress) / quest.required, 0.0f, 1.0f)
                : 0.0f;
        draw->Rect(50, 332, 212 * fraction, 2, accent);
    }

    std::wstring SceneDrawing::QuestRewardText(const echo::QuestEntry& entry)
    {
        std::wstring result;

        if (entry.rewardXP > 0)
        {
            result = L"경험 " + std::to_wstring(entry.rewardXP);
        }

        if (entry.rewardFragments > 0)
        {
            result += (result.empty() ? L"" : L" · ") + std::wstring(L"파편 ")
                      + std::to_wstring(entry.rewardFragments);
        }

        if (entry.rewardCores > 0)
        {
            result += (result.empty() ? L"" : L" · ") + std::wstring(L"공명핵 ")
                      + std::to_wstring(entry.rewardCores);
        }

        return result.empty() ? L"이야기와 관계의 기록" : result;
    }

    void SceneDrawing::QuestJournal()
    {
        const int tab = std::clamp(view->questTab, 0, 2);
        const auto entries = game->quests.Entries(tab);
        const auto tracked = game->quests.Tracked();
        const wchar_t* tabs[] = {L"[1] 메인 퀘스트", L"[2] 서브 퀘스트", L"[3] 일일 퀘스트"};
        const int today = echo::QuestState::CurrentDay();
        const std::wstring date = std::to_wstring(today / 10000) + L"."
                                  + std::to_wstring((today / 100) % 100) + L"."
                                  + std::to_wstring(today % 100);
        draw->Rect(0, 0, 1440, 900, C(0x020813, .74f));
        Panel(230, 115, 980, 690, .99f);
        Label(265, 140, L"우리의 여정을 따라", 28, C(0xE6EEE8), 600);
        Label(265,
              182,
              tab == 2 ? date + L" · 한국 시간 매일 00:00에 일일 의뢰가 새로 시작됩니다."
                       : L"현재 목표를 확인하고, 인물과 기록을 직접 찾아 이야기를 이어가세요.",
              13,
              C(0x93AEBB));

        for (int index = 0; index < 3; ++index)
        {
            const float left = 265.0f + index * 305.0f;
            draw->RoundedRect(left, 215, 285, 35, 6, C(index == tab ? 0x354E59 : 0x152D3D));
            Label(left + 17, 223, tabs[index], 14, C(index == tab ? 0xEAD39E : 0x819EAC), 600);
        }

        for (size_t index = 0; index < std::min<size_t>(entries.size(), 5); ++index)
        {
            const auto& entry = entries[index];
            const float top = 267.0f + static_cast<float>(index) * 88.0f;
            const bool current = entry.title == tracked.title;
            const Color accent =
                entry.claimable ? C(0xF1D496) : (entry.complete ? C(0x91CDB5) : C(0xCBD9DF));
            draw->RoundedRect(265, top, 910, 80, 7, C(current ? 0x203C48 : 0x112838));
            draw->Rect(265, top + 9, 3, 62, accent);
            QuestText(280, top + 9, entry.title, 17, accent, 37, 1, 600);
            const std::wstring status =
                entry.claimable
                    ? L"보상 받기 가능"
                    : (entry.complete ? L"완료"
                                      : ((current || entry.progress > 0 || tab == 2)
                                             ? L"진행 중"
                                             : (tab == 0 ? L"다음 이야기" : L"미완료")));
            Label(1031, top + 11, status, 12, accent, 600);
            QuestText(280, top + 36, entry.objective, 13, C(0xADC2CC), 57.0, 1);
            QuestText(280, top + 60, entry.detail, 10, C(0x6F91A3), 54.0, 1);
            std::wstring progress =
                std::to_wstring(entry.progress) + L" / " + std::to_wstring(entry.required);
            Label(1088, top + 38, progress, 11, C(0xC9BEA6));
            QuestText(861, top + 60, QuestRewardText(entry), 10, C(0xBDAC8E), 29.0, 1);
        }

        Label(265,
              732,
              tab == 2 ? L"[F] 받을 수 있는 일일 보상 받기"
                       : L"목표의 인물과 대화하거나 장소를 조사하면 진행과 보상이 기록됩니다.",
              13,
              C(0xC9B993));
        Label(265, 767, L"[1 / 2 / 3] 분류 선택     [K / ESC] 여정으로 돌아가기", 13, C(0x93B5AE));
    }

    void SceneDrawing::Hud()
    {
        bool lumia = game->realm == 1;
        Color accent = lumia ? C(0x86E4CD) : C(0xD9BBA0);
        draw->Rect(0, 0, 1440, 5, accent);
        Label(33, 24, L"E C H O", 19, C(0x9AB3C8), 600);
        Label(31, 53, L"잔향의 법칙", 37, C(0xEDF0F0), 700);
        Label(34, 103, L"존재의 대가  /  PROTOTYPE 01", 11, C(0x849BB1));
        Panel(520, 25, 397, 62);
        draw->Circle(543, 53, 4, accent);
        Label(557,
              36,
              lumia ? L"LUMIA  /  가상세계" : L"REALITY  /  현실 도시",
              17,
              C(0xDCE6E9),
              600);
        Label(557,
              63,
              lumia ? L"잔향 정원 · 위험도 "
                          + std::to_wstring(
                              echo::CombatWorld::ZoneLevel(int(std::floor(game->x / 12)),
                                                           int(std::floor(game->y / 12))))
                    : L"2050  ·  해온시 달빛 지구",
              10,
              C(0x8CA7B8));
        Panel(1164, 26, 244, 62);
        Label(1182,
              37,
              lumia ? L"[TAB]  현실로 돌아가기" : L"[TAB]  루미아로 접속",
              14,
              accent,
              600);
        Label(1182, 64, L"[K] 퀘스트  [J] 기록  [F1] 도움말", 10, C(0x8CA1B5));
        Panel(32, 673, 250, 133);
        Label(50, 688, L"내가 남기는 것", 13, C(0xB7C7D1), 600);
        Label(50, 716, game->ProfileName(), 18, accent, 600);
        float total = std::max(1.f, game->protection + game->aggression + game->curiosity);
        float start = 50;
        Color colors[] = {C(0x8DE1C8), C(0xC794AB), C(0xB8B5E9)};
        float values[] = {game->protection, game->aggression, game->curiosity};
        for (int i = 0; i < 3; ++i)
        {
            float width = 212 * values[i] / total;
            draw->Rect(start, 753, width, 4, colors[i]);
            start += width;
        }
        Label(50,
              774,
              L"탄생 " + std::to_wstring(game->echoes.size()) + L"   /   발견 "
                  + std::to_wstring(game->discoveries.size()),
              11,
              C(0x8DA4B6));
        Panel(1164, 156, 244, 257);
        draw->Circle(1184, 179, 3, C(game->broadcasting ? 0xED938C : 0x6D8195));
        Label(1197,
              168,
              game->broadcasting ? L"LIVE  ·  달빛 탐사 방송" : L"방송 대기 중",
              13,
              C(0xDDE5E9),
              600);
        Label(1182,
              203,
              game->broadcasting ? L"오늘도 같이 걷는 중" : L"[B] 방송 시작하기",
              11,
              C(0x8EA5B8));
        draw->Rect(1182, 232, 208, 1, C(0x768C9E, .19f));
        Label(1182, 249, L"달콩  여기 분위기 너무 좋다", 12, C(0xA8C8CB));
        Label(1182,
              280,
              lumia ? L"새벽별  붉은 원 밖으로 피해요!" : L"새벽별  세아님 또 길 잃으심?",
              11,
              C(0xB9B1D5));
        Label(1182, 310, L"세아  ...지름길 찾는 중이거든?", 11, C(0xD5BFAF));
        Label(1182,
              342,
              game->echoes.empty() ? L"익명  저 문, 어제도 있었나요?"
                                   : L"익명  저 아이, 움직임이 닮았네",
              11,
              C(0xA8B9C9));
        Label(1182, 383, L"일상도 모험도, 함께라서.", 10, C(0x667E90));
        if (lumia)
        {
            Panel(1164, 425, 244, 40);
            Label(1182,
                  436,
                  L"[H] 복원 키트 " + std::to_wstring(game->residents.Kits()),
                  13,
                  C(0xBFDCCE));
        }
        Panel(313, 829, 815, 48);
        KeyCap(328, 840, L"W", L"ASD 이동");
        KeyCap(466, 840, L"E", L"대화·조사");
        KeyCap(608, 840, L"B", L"방송");
        KeyCap(722, 840, L"Q", L"보호");
        KeyCap(837, 840, lumia ? L"X" : L"R", lumia ? L"NPC 교전" : L"사망 체험");
        KeyCap(1000, 840, L"J", L"기록");
        Label(34, 849, L"한 번의 죽음, 하나의 생명.", 12, C(0x839DAC));
        std::wostringstream coords;
        coords << int(std::floor(game->x)) << L" : " << int(std::floor(game->y));
        Label(1178, 839, coords.str(), 16, C(0xA8B9C5));
        Label(1178, 864, L"[F5] 저장   [ESC] 닫기", 11, C(0x718B9C));
        if (!game->message.empty() && !view->dialogueOpen && !view->journalOpen && !view->helpOpen
            && !view->questsOpen && !view->shopNpc)
        {
            Panel(350, 741, 775, 51, .94f);
            Label(370, 755, game->message, 13, C(0xCCDFDD));
        }
    }

    void SceneDrawing::Shop()
    {
        const auto* npc = game->residents.Find(view->shopNpc);
        if (!npc)
        {
            return;
        }
        const auto stock = game->residents.Stock(npc->id);
        const auto& growth = game->combat.growth;
        const int kits = game->residents.Kits();
        const auto& options = echo::NpcWorld::TradeOptions();
        const std::wstring quantities[] = {L"재고 " + std::to_wstring(stock.kits),
                                           L"재고 " + std::to_wstring(stock.cores),
                                           L"매입 가능 " + std::to_wstring(3 - stock.cores)};
        draw->Rect(0, 0, 1440, 900, C(0x020813, .66f));
        Panel(340, 159, 760, 567, .99f);
        Label(380, 193, std::wstring(npc->name) + L"의 기억 노점", 28, C(0xF2DCB9), 700);
        QuestText(382, 242, echo::NpcWorld::Goal(npc->job), 14, C(0xAFC1C5), 45, 2);
        Label(382,
              292,
              L"기억 파편 " + std::to_wstring(growth.fragments) + L"  ·  공명핵 "
                  + std::to_wstring(growth.cores) + L"  ·  복원 키트 " + std::to_wstring(kits),
              15,
              C(0xD3E8DE));
        for (size_t index = 0; index < options.size(); ++index)
        {
            const float top = 331 + float(index) * 78;
            const bool available =
                game->residents.OfferAvailable(npc->id, static_cast<unsigned>(index), growth);
            const Color color = C(available ? 0xE5CFAC : 0x839DAB);
            draw->RoundedRect(380, top, 680, 66, 7, C(available ? 0x203947 : 0x142734));
            Label(402,
                  top + 9,
                  L"[" + std::to_wstring(index + 1) + L"] " + options[index].name,
                  17,
                  color,
                  600);
            Label(402, top + 35, options[index].detail, 13, C(0x9EB3BE));
            Label(853,
                  top + 10,
                  std::wstring(index == 2 ? L"받는 파편 " : L"필요 파편 ")
                      + std::to_wstring(options[index].fragments),
                  14,
                  color);
            Label(853, top + 36, quantities[index], 12, C(0xA1BEBD));
        }
        QuestText(382, 586, game->message, 14, C(0xECD2A2), 43, 2);
        Label(382, 659, L"[1–3] 거래   [E / ESC] 닫기   닫은 뒤 [H] 복원 키트", 14, C(0xB6C9C9));
    }

    void SceneDrawing::JournalPanel()
    {
        draw->Rect(0, 0, 1440, 900, C(0x020813, .58f));
        Panel(385, 175, 670, 550, .99f);
        Label(420,
              207,
              view->helpOpen ? L"첫 번째 여정" : L"세계가 기억하는 이야기",
              28,
              C(0xE4EEE9),
              600);
        Label(420,
              260,
              view->helpOpen ? L"WASD / 방향키   이동     SHIFT   빠르게 걷기"
                             : L"사망 기록 " + std::to_wstring(game->deaths)
                                   + L"회  ·  태어난 생명 " + std::to_wstring(game->echoes.size()),
              16,
              C(0xAEC7CE));
        Label(420,
              306,
              view->helpOpen ? L"TAB   현실과 루미아 전환"
                             : L"현실과 루미아의 발견 기록 "
                                   + std::to_wstring(game->discoveries.size()) + L"개",
              16,
              C(0xAEC7CE));
        Label(420,
              352,
              view->helpOpen ? L"E   가까운 인물·유실체·기록과 상호작용"
                             : L"현재 성향  ·  " + game->ProfileName(),
              16,
              C(0xAEC7CE));
        Label(420,
              398,
              view->helpOpen ? L"사거리 안의 적 자동 공격   Q 유지 보호"
                             : L"한 번 태어난 생명과 발견한 기록은 저장됩니다.",
              16,
              C(0xAEC7CE));
        Label(420,
              444,
              view->helpOpen ? L"R   루미아에서 사망·탄생을 체험"
                             : L"공명 Lv." + std::to_wstring(game->combat.growth.level)
                                   + L"  ·  처치 " + std::to_wstring(game->combat.growth.kills)
                                   + L"  ·  보스 " + std::to_wstring(game->combat.growth.bosses),
              16,
              C(0xAEC7CE));
        Label(420,
              490,
              view->helpOpen ? L"B 방송   K 퀘스트   J 기록   4 / 5 / 6 공명 강화"
                             : L"“네가 가고 싶은 곳부터 가자.”",
              16,
              C(0xAEC7CE));
        Label(420,
              548,
              view->helpOpen ? L"F5   저장     F1   도움말     ESC   닫기·종료"
                             : L"지금의 행동이 다음 생명의 성향이 됩니다.",
              15,
              C(0xCDBDAA));
        if (view->helpOpen)
        {
            Label(420,
                  588,
                  L"루미아   X 근처 NPC 교전   E 상점·대화   H 복원 키트",
                  14,
                  C(0xA4C4CB));
            Label(420, 614, L"F2 후처리   F3 블룸   F4 비넷   F6 가장자리 블러", 12, C(0xA4C4CB));
        }
        Label(420, 640, L"[ESC] 여정으로 돌아가기", 14, C(0x7FA99F));
    }

} // namespace prototype
