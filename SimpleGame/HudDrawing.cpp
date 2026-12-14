#include "stdafx.h"
#include "SceneDrawing.h"
#include "CombatVisuals.h"
#include "InterfaceStyle.h"
#include "SceneGraph.h"
#include "WorldActors.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace prototype
{
    using namespace layout;

    void SceneDrawing::Panel(float x, float y, float w, float h, float opacity)
    {
        ui::Frame(*draw, ui::ForRealm(game->realm == 1), x, y, w, h, opacity, opacity);
    }

    void SceneDrawing::KeyCap(float x, float y, const std::wstring& key, const std::wstring& name)
    {
        const auto& theme = ui::ForRealm(game->realm == 1);
        const float width = std::max(28.0f, 14.0f + static_cast<float>(key.size()) * 8.0f);
        ui::Field(*draw, theme, x, y, width, 25, true);
        Label(x + 7, y + 3, key, 13, C(theme.accent), 600);
        Label(x + width + 9, y + 3, name, 13, C(theme.text));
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
        const auto& theme = ui::ForRealm(game->realm == 1);
        const Color accent = C(theme.accent);
        Panel(32, 156, 250, 194);
        Label(50, 172, L"추적 중인 퀘스트", 12, accent, 600);
        Label(231, 172, L"[K]", 12, C(theme.muted));
        ui::Rule(*draw, theme, 50, 194, 212);
        QuestText(50, 204, quest.title, 16, C(theme.text), 13.0, 2, 600);
        QuestText(50, 250, quest.objective, 12, C(theme.muted), 17.5, 2);
        QuestText(50, 298, QuestDestination(quest), 10, C(theme.signal), 21.5, 2);
        const float fraction =
            quest.required > 0
                ? std::clamp(static_cast<float>(quest.progress) / quest.required, 0.0f, 1.0f)
                : 0.0f;
        ui::Meter(*draw, theme, 50, 333, 212, 3, fraction, theme.accent);
    }

    std::wstring SceneDrawing::QuestRewardText(const echo::QuestEntry& entry)
    {
        if (entry.rewardClaimed)
        {
            return L"장 보상 수령 완료";
        }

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
        const auto& theme = ui::ForRealm(game->realm == 1);
        ui::Scrim(*draw, theme, .56f);
        if (view->questRestartPending)
        {
            Panel(390, 318, 660, 230, .96f);
            Label(426, 346, L"메인 퀘스트를 처음부터 시작할까요?", 24, C(theme.text), 600);
            ui::Rule(*draw, theme, 426, 385, 588);
            Label(426, 397, L"메인 퀘스트 진행과 선택이 첫 장으로 돌아갑니다.", 15, C(theme.muted));
            Label(426, 429, L"장 보상은 각 장을 처음 완료할 때 한 번 받습니다.", 15, C(theme.muted));
            KeyCap(426, 488, L"ENTER", L"다시 시작");
            KeyCap(649, 488, L"ESC", L"취소");
            return;
        }

        const int tab = std::clamp(view->questTab, 0, 2);
        const auto entries = game->quests.Entries(tab);
        const auto tracked = game->quests.Tracked();
        const wchar_t* tabs[] = {L"[1] 메인 퀘스트", L"[2] 서브 퀘스트", L"[3] 일일 퀘스트"};
        const int today = echo::QuestState::CurrentDay();
        const std::wstring date = std::to_wstring(today / 10000) + L"."
                                  + std::to_wstring((today / 100) % 100) + L"."
                                  + std::to_wstring(today % 100);
        Panel(230, 115, 980, 690, .96f);
        Label(265, 140, L"퀘스트 기록", 28, C(theme.text), 600);
        Label(265,
              182,
              tab == 2 ? date + L" · 한국 시간 매일 00:00에 일일 의뢰가 새로 시작됩니다."
                       : L"현재 목표를 확인하고, 인물과 기록을 직접 찾아 이야기를 이어가세요.",
              13,
              C(theme.muted));

        for (int index = 0; index < 3; ++index)
        {
            const float left = 265.0f + index * 305.0f;
            ui::Field(*draw, theme, left, 215, 285, 35, index == tab);
            Label(left + 17, 223, tabs[index], 14, C(index == tab ? theme.accent : theme.muted), 600);
        }

        for (size_t index = 0; index < std::min<size_t>(entries.size(), 5); ++index)
        {
            const auto& entry = entries[index];
            const float top = 267.0f + static_cast<float>(index) * 88.0f;
            const bool current = entry.title == tracked.title;
            const Color accent = C(entry.claimable ? 0xF3C38C
                                   : (entry.complete || current ? theme.accent : theme.text));
            ui::Field(*draw, theme, 265, top, 910, 80, current || entry.claimable);
            QuestText(280, top + 9, entry.title, 17, accent, 37, 1, 600);
            const std::wstring status =
                entry.claimable
                    ? L"보상 받기 가능"
                    : (entry.complete ? L"완료"
                                      : ((current || entry.progress > 0 || tab == 2)
                                             ? L"진행 중"
                                             : (tab == 0 ? L"다음 이야기" : L"미완료")));
            Label(1031, top + 11, status, 12, accent, 600);
            QuestText(280, top + 36, entry.objective, 13, C(theme.muted), 57.0, 1);
            QuestText(280, top + 60, entry.detail, 10, C(theme.muted, .82f), 54.0, 1);
            std::wstring progress =
                std::to_wstring(entry.progress) + L" / " + std::to_wstring(entry.required);
            Label(1088, top + 34, progress, 11, C(theme.text));
            ui::Meter(*draw, theme, 1031, top + 53, 101, 2,
                      static_cast<float>(entry.progress) / std::max(1, entry.required), theme.accent);
            QuestText(861, top + 60, QuestRewardText(entry), 10, C(theme.signal), 29.0, 1);
        }

        const wchar_t* hint = L"목표의 인물과 대화하거나 장소를 조사하면 진행과 보상이 기록됩니다.";
        if (tab == 2)
        {
            hint = L"[F] 받을 수 있는 일일 보상 받기";
        }
        else if (tab == 0 && game->quests.CanRestartMain())
        {
            hint = L"[T] 메인 퀘스트 처음부터 시작";
        }
        ui::Rule(*draw, theme, 265, 717, 910);
        Label(265, 732, view->npcVisitFeedback.empty() ? hint : view->npcVisitFeedback, 13,
              C(theme.accent));
        if (const auto* npc = game->TrackedCityNpc())
        {
            Label(839, 732, std::wstring(L"[G] 목표 NPC 방문 · ") + npc->name, 13,
                  C(theme.accent), 600);
        }
        Label(265, 767, L"[1 / 2 / 3] 분류 선택     [K / ESC] 여정으로 돌아가기", 13, C(theme.muted));
    }

    void SceneDrawing::Hud()
    {
        const bool lumia = game->realm == 1;
        const auto& theme = ui::ForRealm(lumia);
        const Color accent = C(theme.accent);
        const Color text = C(theme.text);
        const Color muted = C(theme.muted);
        ui::Rule(*draw, theme, 32, 13, 1376);
        draw->Rect(32, 13, 96, 2, accent);
        draw->Rect(1328, 13, 80, 2, C(theme.signal));

        Panel(32, 26, 250, 60, .82f);
        Label(50, 39, L"잔향의 법칙", 26, text, 700);

        Panel(520, 25, 397, 62);
        draw->Polygon({{551, 39}, {566, 55}, {551, 71}, {536, 55}}, C(theme.accent, .17f));
        draw->Polygon({{551, 48}, {558, 55}, {551, 62}, {544, 55}}, accent);
        Label(578, 34, lumia ? L"루미아" : L"현실 도시", 20, text, 600);
        Label(578,
              61,
              lumia ? std::wstring(echo::CombatWorld::RegionName(
                          echo::CombatWorld::RegionAt(game->x, game->y)))
                          + L"   ·   위험도 " + std::to_wstring(game->combat.DangerAt(game->x, game->y))
                    : L"2050   ·   해온시 달빛 지구",
              12,
              muted);

        Panel(1164, 26, 244, 62);
        KeyCap(1181, 34, L"TAB", lumia ? L"현실로 돌아가기" : L"루미아로 접속");
        Label(1181, 67, L"[M] 지도  [K] 퀘스트  [J] 기록  [F1] 도움말", 10, muted);

        Panel(32, 673, 250, 133);
        Label(50, 688, L"성향 기록", 13, accent, 600);
        Label(157, 686, game->ProfileName(), 16, text, 600);
        ui::Rule(*draw, theme, 50, 714, 212);
        const float total = std::max(1.f, game->protection + game->aggression + game->curiosity);
        float start = 50;
        const Color colors[] = {C(0x8CE8CD), C(0xEA9D9D), C(0xC5B4FA)};
        const float values[] = {game->protection, game->aggression, game->curiosity};
        const wchar_t* traits[] = {L"보호", L"돌파", L"탐험"};
        for (int i = 0; i < 3; ++i)
        {
            const float width = 212 * values[i] / total;
            draw->Rect(start, 727, std::max(0.0f, width - 2), 5, colors[i]);
            Label(50 + i * 71.0f, 739, traits[i], 11, colors[i]);
            start += width;
        }
        Label(50,
              774,
              L"탄생 " + std::to_wstring(game->echoes.size()) + L"   ·   발견 "
                  + std::to_wstring(game->discoveries.size()),
              11,
              muted);

        Panel(1164, 156, 244, 257);
        if (game->broadcasting)
        {
            const float pulse = static_cast<float>(.5 + .5 * std::sin(view->time * 3.0));
            draw->Ring({1187, 180}, 6, 6, 1, C(0xFF9D9B, .45f + .35f * pulse));
        }
        draw->Circle(1187, 180, 3, C(game->broadcasting ? 0xFF9D9B : theme.outline));
        Label(1201, 169, game->broadcasting ? L"LIVE · 달빛 탐사 방송" : L"방송 대기 중",
              14, text, 600);
        ui::Rule(*draw, theme, 1182, 202, 208);
        Label(1182, 218, L"달콩  여기 분위기 너무 좋다", 12, muted);
        Label(1182,
              249,
              lumia ? L"새벽별  붉은 원 밖으로 피해요!" : L"새벽별  세아님 또 길 잃으심?",
              12,
              C(theme.signal));
        Label(1182, 280, L"세아  ...지름길 찾는 중이거든?", 12, accent);
        Label(1182,
              312,
              game->echoes.empty() ? L"익명  저 문, 어제도 있었나요?"
                                   : L"익명  저 아이, 움직임이 닮았네",
              12,
              muted);
        ui::Rule(*draw, theme, 1182, 355, 208);
        KeyCap(1182, 370, L"B", game->broadcasting ? L"방송 종료" : L"방송 시작");

        if (lumia)
        {
            Panel(1164, 425, 244, 40, .82f);
            KeyCap(1182, 433, L"H", L"복원 키트 " + std::to_wstring(game->residents.Kits()));
        }

        Panel(313, 829, 815, 48, .88f);
        KeyCap(333, 841, L"WASD", L"이동");
        KeyCap(466, 841, L"E", L"대화·조사");
        KeyCap(609, 841, L"Q", L"보호");
        KeyCap(724, 841, lumia ? L"X" : L"B", lumia ? L"NPC 교전" : L"방송");
        KeyCap(863, 841, lumia ? L"R" : L"M", lumia ? L"사망 체험" : L"지도");
        KeyCap(1009, 841, L"J", L"기록");
        std::wostringstream coords;
        coords << L"X " << int(std::floor(game->x)) << L"    Y " << int(std::floor(game->y));
        Label(1182, 836, coords.str(), 14, C(theme.signal), 600);
        Label(1182, 861, L"[F5] 저장   [ESC] 종료", 11, muted);
        if (!game->message.empty())
        {
            Panel(343, 754, 754, 52, .89f);
            QuestText(361, 770, game->message, 13, text, 55.0, 2);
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
        const auto& theme = ui::ForRealm(game->realm == 1);
        ui::Scrim(*draw, theme, .57f);
        narrative::DrawShopkeeperPortrait(*draw, *npc, view->time);
        Panel(340, 159, 760, 567, .96f);
        Label(380, 193, std::wstring(npc->name) + L"의 기억 노점", 28, C(theme.text), 700);
        ui::Rule(*draw, theme, 380, 230, 680);
        QuestText(382, 242, echo::NpcWorld::Goal(npc->job), 14, C(theme.muted), 45, 2);
        ui::Field(*draw, theme, 380, 283, 680, 35);
        Label(396,
              292,
              L"기억 파편 " + std::to_wstring(growth.fragments) + L"  ·  공명핵 "
                  + std::to_wstring(growth.cores) + L"  ·  복원 키트 " + std::to_wstring(kits),
              15,
              C(theme.signal));
        for (size_t index = 0; index < options.size(); ++index)
        {
            const float top = 331 + float(index) * 78;
            const bool available =
                game->residents.OfferAvailable(npc->id, static_cast<unsigned>(index), growth);
            const Color color = C(available ? theme.accent : theme.muted);
            ui::Field(*draw, theme, 380, top, 680, 66, available);
            Label(402,
                  top + 9,
                  L"[" + std::to_wstring(index + 1) + L"] " + options[index].name,
                  17,
                  color,
                  600);
            Label(402, top + 35, options[index].detail, 13, C(theme.muted));
            Label(853,
                  top + 10,
                  std::wstring(index == 2 ? L"받는 파편 " : L"필요 파편 ")
                      + std::to_wstring(options[index].fragments),
                  14,
                  color);
            Label(853, top + 36, quantities[index], 12, C(theme.muted));
        }
        QuestText(382, 586, game->message, 14, C(theme.accent), 43, 2);
        ui::Rule(*draw, theme, 380, 642, 680);
        Label(382, 659, L"[1–3] 거래   [E / ESC] 닫기   닫은 뒤 [H] 복원 키트", 14, C(theme.muted));
    }

    void SceneDrawing::JournalPanel()
    {
        const auto& theme = ui::ForRealm(game->realm == 1);
        ui::Scrim(*draw, theme, .55f);
        Panel(385, 175, 670, 550, .96f);
        Label(420,
              207,
              view->helpOpen ? L"조작 안내" : L"여정 기록",
              28,
              C(theme.text),
              600);
        ui::Rule(*draw, theme, 420, 247, 600);
        for (float y : {288.0f, 334.0f, 380.0f, 426.0f, 472.0f, 520.0f})
        {
            ui::Rule(*draw, theme, 420, y, 600);
        }
        Label(420,
              260,
              view->helpOpen ? L"WASD / 방향키   이동     SHIFT   빠르게 걷기"
                             : L"사망 기록 " + std::to_wstring(game->deaths)
                                   + L"회  ·  태어난 생명 " + std::to_wstring(game->echoes.size()),
              16,
              C(theme.muted));
        Label(420,
              306,
              view->helpOpen ? L"TAB   현실과 루미아 전환"
                             : L"현실과 루미아의 발견 기록 "
                                   + std::to_wstring(game->discoveries.size()) + L"개",
              16,
              C(theme.muted));
        Label(420,
              352,
              view->helpOpen ? L"E   가까운 인물·유실체·기록과 상호작용"
                             : L"현재 성향  ·  " + game->ProfileName(),
              16,
              C(theme.muted));
        Label(420,
              398,
              view->helpOpen ? L"사거리 안의 적 자동 공격   Q 유지 보호"
                             : L"한 번 태어난 생명과 발견한 기록은 저장됩니다.",
              16,
              C(theme.muted));
        Label(420,
              444,
              view->helpOpen ? L"R   루미아에서 사망·탄생을 체험"
                             : L"공명 Lv." + std::to_wstring(game->combat.growth.level)
                                   + L"  ·  처치 " + std::to_wstring(game->combat.growth.kills)
                                   + L"  ·  보스 " + std::to_wstring(game->combat.growth.bosses),
              16,
              C(theme.muted));
        Label(420,
              490,
              view->helpOpen ? L"M 지역 지도   B 방송   K 퀘스트   J 기록   4 / 5 / 6 공명 강화"
                             : L"“네가 가고 싶은 곳부터 가자.”",
              16,
              C(theme.muted));
        Label(420,
              548,
              view->helpOpen ? L"F5   저장     F1   도움말     ESC   닫기·종료"
                             : L"지금의 행동이 다음 생명의 성향이 됩니다.",
              15,
              C(theme.signal));
        if (view->helpOpen)
        {
            Label(420,
                  588,
                  L"루미아   X 근처 NPC 교전   E 상점·대화   H 복원 키트",
                  14,
                  C(theme.muted));
            Label(420, 614, L"F2 후처리   F3 블룸   F4 비넷   F6 가장자리 블러", 12, C(theme.muted));
        }
        ui::Rule(*draw, theme, 420, 647, 600);
        KeyCap(420, 667, L"ESC", L"여정으로 돌아가기");
    }

} // namespace prototype
