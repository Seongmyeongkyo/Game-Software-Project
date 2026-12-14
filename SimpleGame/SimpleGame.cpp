/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include "Dependencies/glew.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "Renderer.h"
#include "GameState.h"
#include "LevelManager.h"
#include "AreaMap.h"
#include "FrameProfiler.h"
#include "LocalMonitor.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "gdiplus.lib")

namespace
{
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<echo::GameState> state;
    prototype::View view;
    FrameProfiler profiler;
    LocalMonitor monitor;
    std::unique_ptr<prototype::LevelManager> levels;
    GLFWwindow* gameWindow = nullptr;
    HWND nativeGameWindow = nullptr;
    std::array<bool, 256> keys{};
    bool arrowLeft = false;
    bool arrowRight = false;
    bool arrowUp = false;
    bool arrowDown = false;
    bool captureMode = false;
    bool firstEchoSceneShown = false;
    int captureRealm = 0;
    int captureFrames = 0;
    int resultCode = 0;
    std::wstring capturePath;
    echo::QuestScene questScene;
    echo::QuestTarget questSceneTarget = echo::QuestTarget::None;
    size_t questLineIndex = 0;
    int questChoice = -1;
    bool questSceneActive = false;
    std::wstring questCounterpart;
    std::wstring questLastNpc;

    bool HasGameInputFocus()
    {
        // Keep held game controls inactive while another app owns keyboard focus.
        return nativeGameWindow && GetForegroundWindow() == nativeGameWindow
               && GetFocus() == nativeGameWindow;
    }

    void ClearHeldInput()
    {
        keys.fill(false);
        arrowLeft = arrowRight = arrowUp = arrowDown = false;
        view.guarding = false;
    }

    void FocusChanged(GLFWwindow*, int focused)
    {
        if (!focused)
        {
            ClearHeldInput();
        }
    }

    void Cleanup()
    {
        monitor.Stop();
        // Destroy GL resources before GLFW releases the context.
        levels.reset();
        renderer.reset();
    }

    void ExitGame()
    {
        glfwSetWindowShouldClose(gameWindow, GLFW_TRUE);
    }

    bool CapturePng(const std::wstring& path)
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(gameWindow, &width, &height);
        if (width < 1 || height < 1 || width > 16384 || height > 16384)
        {
            return false;
        }
        std::vector<unsigned char> bottomUp(static_cast<size_t>(width) * height * 4);
        std::vector<unsigned char> topDown(bottomUp.size());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, bottomUp.data());
        if (glGetError() != GL_NO_ERROR)
        {
            return false;
        }
        const size_t stride = static_cast<size_t>(width) * 4;
        for (int y = 0; y < height; ++y)
        {
            const unsigned char* source =
                bottomUp.data() + static_cast<size_t>(height - y - 1) * stride;
            unsigned char* destination = topDown.data() + static_cast<size_t>(y) * stride;
            std::copy(source, source + stride, destination);
            for (int x = 0; x < width; ++x)
            {
                destination[x * 4 + 3] = 255;
            }
        }
        Gdiplus::GdiplusStartupInput startup;
        ULONG_PTR token = 0;
        if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        {
            return false;
        }
        bool saved = false;
        {
            UINT encoderCount = 0;
            UINT encoderBytes = 0;
            if (Gdiplus::GetImageEncodersSize(&encoderCount, &encoderBytes) == Gdiplus::Ok
                && encoderBytes > 0)
            {
                std::vector<unsigned char> encoderStorage(encoderBytes);
                Gdiplus::ImageCodecInfo* encoders =
                    reinterpret_cast<Gdiplus::ImageCodecInfo*>(encoderStorage.data());
                if (Gdiplus::GetImageEncoders(encoderCount, encoderBytes, encoders) == Gdiplus::Ok)
                {
                    for (UINT i = 0; i < encoderCount; ++i)
                    {
                        if (wcscmp(encoders[i].MimeType, L"image/png") == 0)
                        {
                            Gdiplus::Bitmap bitmap(width,
                                                   height,
                                                   width * 4,
                                                   PixelFormat32bppARGB,
                                                   topDown.data());
                            saved = bitmap.GetLastStatus() == Gdiplus::Ok
                                    && bitmap.Save(path.c_str(), &encoders[i].Clsid, nullptr)
                                           == Gdiplus::Ok;
                            break;
                        }
                    }
                }
            }
        }
        Gdiplus::GdiplusShutdown(token);
        return saved;
    }

    const char* ProfileView()
    {
        if (view.mapOpen)
        {
            return "map";
        }
        if (view.shopNpc)
        {
            return "shop";
        }
        if (view.dialogueOpen)
        {
            return view.dialogue.CinematicActive() ? "cinematic" : "dialogue";
        }
        if (view.questsOpen)
        {
            return "quests";
        }
        if (view.journalOpen)
        {
            return "journal";
        }
        if (view.helpOpen)
        {
            return "help";
        }
        return "play";
    }

    void PublishMonitor()
    {
        using Clock = std::chrono::steady_clock;
        static Clock::time_point last;
        static uint64_t sequence = 0;
        const auto now = Clock::now();
        if (monitor.Port() && (sequence == 0 || now - last >= std::chrono::seconds(1)))
        {
            monitor.Publish(MakeMonitorSnapshot(*state, ProfileView(), ++sequence));
            last = now;
        }
    }

    void RenderScene()
    {
        const auto renderStart = FrameProfiler::Clock::now();
        renderer->BeginFrame(state->realm == 0 ? Color(0.025f, 0.035f, 0.065f, 1.0f)
                                               : Color(0.026f, 0.025f, 0.065f, 1.0f));
        levels->Render(*renderer, *state, view);
        renderer->EndFrame();
        if (captureMode && ++captureFrames == 3)
        {
            const bool saved = CapturePng(capturePath);
            std::wcout << (saved ? L"Captured: " : L"Capture failed: ") << capturePath << std::endl;
            resultCode = saved ? 0 : 2;
            ExitGame();
            return;
        }
        const auto swapStart = FrameProfiler::Clock::now();
        glfwSwapBuffers(gameWindow);
        if (!captureMode)
        {
            profiler.Record(renderer->FrameStats(),
                            renderer->PostProcessing(),
                            state->realm,
                            ProfileView(),
                            state->x,
                            state->y,
                            renderStart,
                            swapStart,
                            FrameProfiler::Clock::now());
        }
    }

    void Resize(GLFWwindow*, int width, int height)
    {
        if (width > 0 && height > 0)
        {
            renderer->Resize(width, height);
        }
    }

    bool PanelOpen()
    {
        return view.dialogueOpen || view.journalOpen || view.helpOpen || view.questsOpen
               || view.mapOpen || view.shopNpc != 0;
    }

    void CancelQuestScene()
    {
        questSceneActive = false;
        questScene = echo::QuestScene();
        questSceneTarget = echo::QuestTarget::None;
        questLineIndex = 0;
        questChoice = -1;
        questCounterpart.clear();
        questLastNpc.clear();
    }

    void OpenDialogue(const std::wstring& text,
                      narrative::Speaker speaker = narrative::Speaker::Narrator,
                      narrative::StoryMoment moment = narrative::StoryMoment::None)
    {
        view.shopNpc = 0;
        CancelQuestScene();
        if (moment == narrative::StoryMoment::FirstEcho)
        {
            if (firstEchoSceneShown)
            {
                moment = narrative::StoryMoment::None;
            }
            firstEchoSceneShown = true;
        }
        std::wstring content = text;
        const std::wstring prefix = speaker == narrative::Speaker::Sea ? L"세아: " : L"유실체: ";
        if ((speaker == narrative::Speaker::Sea || speaker == narrative::Speaker::Echo)
            && content.compare(0, prefix.size(), prefix) == 0)
        {
            content.erase(0, prefix.size());
        }
        view.dialogue.Begin(content, speaker, moment);
        view.dialogue.choicesAvailable =
            speaker == narrative::Speaker::Sea || speaker == narrative::Speaker::Echo;
        view.dialogueOpen = true;
        view.journalOpen = false;
        view.helpOpen = false;
        view.questsOpen = false;
    }

    void OpenCinematic(narrative::StoryMoment moment)
    {
        view.shopNpc = 0;
        CancelQuestScene();
        if (moment == narrative::StoryMoment::FirstEcho)
        {
            firstEchoSceneShown = true;
        }
        view.dialogue.BeginCinematic(moment);
        view.dialogueOpen = !view.dialogue.ShouldClose();
        view.journalOpen = false;
        view.helpOpen = false;
        view.questsOpen = false;
    }

    std::wstring QuestPortraitPath(const std::wstring& actor)
    {
        const std::pair<const wchar_t*, const wchar_t*> portraits[] = {
            {L"미온", L"Assets/Dialogue/mion.png"},
            {L"도윤", L"Assets/Dialogue/doyun.png"},
            {L"윤서", L"Assets/Dialogue/yunseo.png"},
            {L"이현", L"Assets/Dialogue/ihyeon.png"},
            {L"하린", L"Assets/Dialogue/harin.png"}};

        for (const auto& portrait : portraits)
        {
            const std::wstring name = portrait.first;
            if (actor.compare(0, name.size(), name) != 0)
            {
                continue;
            }
            if (actor.size() == name.size() || actor[name.size()] == L' '
                || actor[name.size()] == L'(' || actor[name.size()] == L'·')
            {
                return portrait.second;
            }
        }
        return std::wstring();
    }

    void ShowQuestLine()
    {
        const auto& line = questScene.lines[questLineIndex];
        narrative::Speaker speaker = narrative::Speaker::Narrator;
        if (line.speaker == L"주인공" || line.speaker == L"플레이어" || line.speaker == L"당신")
        {
            speaker = narrative::Speaker::Player;
        }
        else if (line.speaker.find(L"세아") != std::wstring::npos)
        {
            speaker = narrative::Speaker::Sea;
        }
        else if (line.speaker.find(L"유실체") != std::wstring::npos)
        {
            speaker = narrative::Speaker::Echo;
        }
        if (speaker != narrative::Speaker::Player)
        {
            questCounterpart = line.speaker;
            if (speaker == narrative::Speaker::Sea || speaker == narrative::Speaker::Echo
                || !QuestPortraitPath(line.speaker).empty())
            {
                questLastNpc = line.speaker;
            }
        }
        else if (!questLastNpc.empty())
        {
            questCounterpart = questLastNpc;
        }
        view.dialogue.Begin(line.text, speaker);
        view.dialogue.speakerLabel = line.speaker;
        view.dialogue.counterpartLabel = questCounterpart;
        if (questCounterpart.find(L"세아") != std::wstring::npos)
        {
            view.dialogue.counterpart = narrative::Speaker::Sea;
        }
        else if (questCounterpart.find(L"유실체") != std::wstring::npos)
        {
            view.dialogue.counterpart = narrative::Speaker::Echo;
        }
        else
        {
            view.dialogue.customCounterpart = true;
            view.dialogue.counterpartImage = QuestPortraitPath(questCounterpart);
        }
        view.dialogue.choicesAvailable =
            questScene.hasChoice && questLineIndex + 1 == questScene.lines.size();
        view.dialogue.choiceLabels[0] = questScene.choices[0];
        view.dialogue.choiceLabels[1] = questScene.choices[1];
        view.dialogueOpen = true;
        view.journalOpen = false;
        view.helpOpen = false;
        view.questsOpen = false;
    }

    bool OpenQuestScene(echo::QuestTarget target, const std::wstring& introduction = std::wstring())
    {
        echo::QuestScene scene = state->quests.Scene(target);
        if (scene.lines.empty())
        {
            return false;
        }
        if (!introduction.empty())
        {
            scene.lines.insert(scene.lines.begin(), {L"유실체", introduction});
        }
        CancelQuestScene();
        questScene = std::move(scene);
        questSceneTarget = target;
        questSceneActive = true;
        ShowQuestLine();
        state->MeetCityNpc(target);
        return true;
    }

    void FinishQuestScene()
    {
        const echo::QuestTarget target = questSceneTarget;
        const int choice = questChoice;
        CancelQuestScene();
        view.dialogueOpen = false;
        state->CompleteQuest(target, choice);
    }

    void ChooseQuestOption(int choice)
    {
        if (!view.dialogue.Complete())
        {
            view.dialogue.RevealAll();
            return;
        }
        if (!questScene.hasChoice || view.dialogue.HasNextPage()
            || questLineIndex + 1 != questScene.lines.size())
        {
            return;
        }
        questChoice = choice;
        questScene.hasChoice = false;
        if (questScene.responses[choice].empty())
        {
            questScene.lines.push_back({L"주인공", questScene.choices[choice]});
        }
        else
        {
            for (const auto& response : questScene.responses[choice])
            {
                questScene.lines.push_back(response);
            }
        }
        ++questLineIndex;
        ShowQuestLine();
    }

    void AdvanceDialogue()
    {
        if (view.dialogue.CinematicActive())
        {
            view.dialogue.SkipCinematic();
            if (view.dialogue.ShouldClose())
            {
                view.dialogueOpen = false;
            }
            return;
        }
        if (questSceneActive)
        {
            if (!view.dialogue.Complete())
            {
                view.dialogue.RevealAll();
            }
            else if (view.dialogue.HasNextPage())
            {
                view.dialogue.Advance();
            }
            else if (questLineIndex + 1 < questScene.lines.size())
            {
                ++questLineIndex;
                ShowQuestLine();
            }
            else if (!questScene.hasChoice)
            {
                FinishQuestScene();
            }
            return;
        }
        if (!view.dialogue.Complete())
        {
            view.dialogue.RevealAll();
        }
        else if (!view.dialogue.Advance())
        {
            view.dialogueOpen = false;
        }
    }

    void EnsureWalkablePosition()
    {
        if (!levels->IsBlocked(state->x, state->y, state->realm))
        {
            return;
        }
        const double originalX = state->x;
        const double originalY = state->y;
        for (double radius = 0.5; radius <= 6.0; radius += 0.5)
        {
            for (int direction = 0; direction < 16; ++direction)
            {
                const double angle = direction * 6.283185307179586 / 16.0;
                const double candidateX = originalX + std::cos(angle) * radius;
                const double candidateY = originalY + std::sin(angle) * radius;
                if (!levels->IsBlocked(candidateX, candidateY, state->realm))
                {
                    state->x = candidateX;
                    state->y = candidateY;
                    state->Save();
                    return;
                }
            }
        }
        // The authored hub origin is always open, including after world switching.
        state->x = state->y = 0.0;
        state->Save();
    }

    void SwitchRealmSafely()
    {
        state->SwitchRealm();
        EnsureWalkablePosition();
    }

    void VisitCityNpc(const echo::QuestAnchor& npc)
    {
        if (state->realm != 0 || npc.realm != 0 || !npc.npc
            || (!state->HasMetCityNpc(npc.target) && state->TrackedCityNpc() != &npc))
        {
            view.npcVisitFeedback = L"대화한 적이 있거나 현재 퀘스트의 목적지여야 합니다.";
            return;
        }

        const double originalX = state->x;
        const double originalY = state->y;
        for (const double radius : {.9, .55, 1.35})
        {
            for (int direction = 0; direction < 8; ++direction)
            {
                // Start beside the NPC in the isometric view so the two sprites stay apart.
                const double angle = (direction - 1) * 0.7853981633974483;
                const double x = npc.x + std::cos(angle) * radius;
                const double y = npc.y + std::sin(angle) * radius;
                if (levels->IsBlocked(x, y, state->realm))
                {
                    continue;
                }

                state->x = x;
                state->y = y;
                const auto hits = levels->Interactions(*state, view);
                const auto nearest = std::find_if(hits.begin(), hits.end(),
                                                  [](const auto& hit)
                                                  {
                                                      return hit.interaction.kind
                                                             == prototype::InteractionKind::Quest;
                                                  });
                if (nearest == hits.end()
                    || nearest->interaction.target != static_cast<int>(npc.target))
                {
                    continue;
                }

                if (!state->Save())
                {
                    state->x = originalX;
                    state->y = originalY;
                    view.npcVisitFeedback = L"이동 위치를 저장하지 못했습니다. 현재 위치를 유지합니다.";
                    return;
                }

                view.cameraX = x;
                view.cameraY = y;
                view.mapOpen = false;
                view.questsOpen = false;
                view.npcVisitFeedback.clear();
                ClearHeldInput();
                state->message = npc.name + L" 근처에 도착했습니다. [E] 대화";
                return;
            }
        }

        state->x = originalX;
        state->y = originalY;
        view.npcVisitFeedback = L"NPC 주변에 대화할 수 있는 보행 지점을 찾지 못했습니다.";
    }

    void InteractWithEcho(const echo::EchoLife& life)
    {
        std::wstring introduction;
        if (life.protection >= life.aggression && life.protection >= life.curiosity)
        {
            introduction =
                L"위험한 길이면 내가 먼저 가볼게. 그래도 오늘은 내가 가고 싶은 곳도 있어.";
        }
        else if (life.aggression >= life.curiosity)
        {
            introduction =
                L"앞을 막으면 뚫으면 되는 줄 알았어. 잠깐 멈춰도 괜찮다는 건, 배우는 중이야.";
        }
        else
        {
            introduction =
                L"저 길 끝에는 뭐가 있을까? 네게서 시작했지만, 내가 고른 길도 걷고 싶어.";
        }
        if (!OpenQuestScene(echo::QuestTarget::Echo, introduction))
        {
            OpenDialogue(introduction, narrative::Speaker::Echo);
        }
    }

    void InteractWithResident(const echo::Npc& npc)
    {
        if (npc.job == echo::NpcJob::Merchant)
        {
            if (state->residents.CanTrade(npc.id, state->x, state->y))
            {
                view.shopNpc = npc.id;
                view.journalOpen = view.helpOpen = false;
                state->message.clear();
                return;
            }
            state->message = L"상인에게 가까이 가서 거래하세요.";
            return;
        }
        OpenDialogue(std::wstring(echo::NpcWorld::Goal(npc.job)) + L"\n현재 작업 · "
                         + echo::NpcWorld::Activity(npc) + L"\n완료 · "
                         + echo::NpcWorld::CompletedWork(npc.job) + L" "
                         + std::to_wstring(npc.completedRoutes) + L"회",
                     narrative::Speaker::Narrator);
        view.dialogue.SetResidentCounterpart(npc);
    }

    void ChallengeNearbyResident()
    {
        for (const auto& hit : levels->Interactions(*state, view))
        {
            if (hit.interaction.kind == prototype::InteractionKind::Resident)
            {
                state->ChallengeNpc(hit.interaction.entityId);
                return;
            }
        }
        state->message = state->residents.Enemy() ? L"현재 NPC와 교전 중입니다."
                                                  : L"근처에 교전할 직업 NPC가 없습니다.";
    }

    void Interact()
    {
        if (view.dialogueOpen)
        {
            AdvanceDialogue();
            return;
        }
        const auto hits = levels->Interactions(*state, view);
        const prototype::InteractionHit* questHit = nullptr;
        const prototype::InteractionHit* echoHit = nullptr;
        const prototype::InteractionHit* discoveryHit = nullptr;
        const prototype::InteractionHit* portalHit = nullptr;
        const prototype::InteractionHit* residentHit = nullptr;
        for (const auto& hit : hits)
        {
            switch (hit.interaction.kind)
            {
            case prototype::InteractionKind::Quest:
                if (!questHit)
                {
                    questHit = &hit;
                }
                break;
            case prototype::InteractionKind::Echo:
                if (!echoHit)
                {
                    echoHit = &hit;
                }
                break;
            case prototype::InteractionKind::Discovery:
                if (!discoveryHit)
                {
                    discoveryHit = &hit;
                }
                break;
            case prototype::InteractionKind::Portal:
                if (!portalHit)
                {
                    portalHit = &hit;
                }
                break;
            case prototype::InteractionKind::Resident:
                if (!residentHit)
                {
                    residentHit = &hit;
                }
                break;
            default:
                break;
            }
        }
        const auto questTarget = questHit
                                     ? static_cast<echo::QuestTarget>(questHit->interaction.target)
                                     : echo::QuestTarget::None;
        const echo::EchoLife* nearestEcho = nullptr;
        if (echoHit)
        {
            const auto found = std::find_if(state->echoes.begin(),
                                            state->echoes.end(),
                                            [&](const echo::EchoLife& life)
                                            {
                                                return static_cast<uint64_t>(life.id)
                                                       == echoHit->interaction.entityId;
                                            });
            if (found != state->echoes.end())
            {
                nearestEcho = &*found;
            }
        }
        const auto trackedTarget = state->quests.Tracked().target;
        const bool trackedAnchor = questHit && questTarget == trackedTarget;
        if (state->residents.Enemy())
        {
            state->message = L"NPC와 교전 중입니다 · 교전을 끝낸 뒤 대화하거나 거래하세요.";
            return;
        }
        if (residentHit && !trackedAnchor && trackedTarget != echo::QuestTarget::Echo
            && (!questHit || residentHit->distance < questHit->distance)
            && (!echoHit || residentHit->distance < echoHit->distance)
            && (!discoveryHit || residentHit->distance < discoveryHit->distance)
            && (!portalHit || residentHit->distance < portalHit->distance))
        {
            if (const auto* npc = state->residents.Find(residentHit->interaction.entityId))
            {
                InteractWithResident(*npc);
                return;
            }
        }
        if (nearestEcho
            && (!questHit || trackedTarget == echo::QuestTarget::Echo
                || (!trackedAnchor && echoHit->distance <= questHit->distance)))
        {
            InteractWithEcho(*nearestEcho);
            return;
        }
        if (questHit && OpenQuestScene(questTarget))
        {
            return;
        }
        if (questTarget == echo::QuestTarget::Sea)
        {
            if (state->deaths > 0)
            {
                OpenDialogue(
                    L"세아: 돌아왔구나. 오늘은 내가 기다릴게.\n늘 먹던 걸로 할까? 천천히 이야기해도 돼.",
                    narrative::Speaker::Sea);
            }
            else if (state->broadcasting)
            {
                OpenDialogue(
                    L"세아: 시청자보다 네가 먼저 웃어야지!\n오늘도 같이 갈까? 길을 잃어도 방송은 되잖아.",
                    narrative::Speaker::Sea);
            }
            else
            {
                OpenDialogue(
                    L"세아: 또 접속하러 가? 도시도 꽤 재밌는데.\n돌아오면 이야기해 줘. 늘 먹던 걸로 준비할게.",
                    narrative::Speaker::Sea);
            }
            return;
        }
        if (nearestEcho)
        {
            InteractWithEcho(*nearestEcho);
            return;
        }
        if (discoveryHit)
        {
            const int foundX = discoveryHit->interaction.cellX;
            const int foundY = discoveryHit->interaction.cellY;
            const bool fresh = state->Discover(state->realm, foundX, foundY);
            if (state->realm == 0)
            {
                OpenDialogue(
                    fresh
                        ? L"오래된 방송 기록을 발견했다.\n마지막 인사 뒤에도, 누군가의 웃음이 남아 있다."
                        : L"이곳에서 발견한 방송 기록은 보관되어 있다.\n아직 의미를 알 수 없는 한 문장이 눈에 밟힌다.");
            }
            else
            {
                OpenDialogue(
                    fresh
                        ? L"이름 없는 잔향이 조용히 빛난다.\n처음 온 장소인데, 누군가 나를 기다린 것 같다."
                        : L"이 장소는 네가 남긴 발견을 기억하고 있다.\n잔향은 여전히 같은 자리에서 빛난다.",
                    narrative::Speaker::Narrator,
                    fresh ? narrative::StoryMoment::MemoryDiscovery : narrative::StoryMoment::None);
            }
            return;
        }
        if (portalHit)
        {
            SwitchRealmSafely();
            return;
        }
        if (residentHit)
        {
            if (const auto* npc = state->residents.Find(residentHit->interaction.entityId))
            {
                InteractWithResident(*npc);
                return;
            }
        }
        OpenDialogue(
            L"가까운 인물이나 빛나는 흔적을 찾아보자.\n[TAB] 세계 전환 · [J] 발견과 생명의 기록");
    }

    void KeyDown(unsigned char key)
    {
        if (keys[key])
        {
            return;
        }
        if (view.mapOpen)
        {
            if (key == 'm' || key == 27)
            {
                view.mapOpen = false;
                keys[key] = true;
            }
            else if (key == '1' || key == '2')
            {
                view.mapTab = key == '2' ? prototype::AreaMapTab::Monsters
                                         : prototype::AreaMapTab::Npcs;
                view.mapSelection = 0;
                view.npcVisitFeedback.clear();
            }
            else if (key == '3' && state->realm == 0)
            {
                view.mapTab = prototype::AreaMapTab::NpcVisit;
                const auto& npcs = echo::CityNpcAnchors();
                const auto tracked = std::find(npcs.begin(), npcs.end(), state->TrackedCityNpc());
                view.mapSelection = tracked == npcs.end() ? 0 : size_t(tracked - npcs.begin());
                view.npcVisitFeedback.clear();
            }
            else if (key == '\r' && view.mapTab == prototype::AreaMapTab::NpcVisit)
            {
                const auto& npcs = echo::CityNpcAnchors();
                if (view.mapSelection < npcs.size())
                {
                    VisitCityNpc(*npcs[view.mapSelection]);
                }
            }
            return;
        }
        keys[key] = true;
        if (view.shopNpc)
        {
            if (key >= '1' && key <= '3')
            {
                state->TradeNpc(view.shopNpc, static_cast<unsigned>(key - '1'));
            }
            else if (key == 27 || key == 'e')
            {
                view.shopNpc = 0;
            }
            return;
        }
        if (view.dialogueOpen && view.dialogue.CinematicActive())
        {
            if (key == 'e' || key == ' ' || key == '\r' || key == 27)
            {
                AdvanceDialogue();
            }
            return;
        }
        if (view.questsOpen)
        {
            if (view.questRestartPending)
            {
                if (key == '\r')
                {
                    view.questRestartPending = false;
                    view.questsOpen = false;
                    state->RestartMainQuest();
                }
                else if (key == 27)
                {
                    view.questRestartPending = false;
                }
                return;
            }
            if (key >= '1' && key <= '3')
            {
                view.questTab = key - '1';
                view.npcVisitFeedback.clear();
            }
            else if (key == 'g')
            {
                if (const auto* npc = state->TrackedCityNpc())
                {
                    VisitCityNpc(*npc);
                }
            }
            else if (key == 't' && view.questTab == 0 && state->quests.CanRestartMain())
            {
                view.questRestartPending = true;
            }
            else if (key == 'f' && view.questTab == 2)
            {
                for (size_t index = 0; index < 3; ++index)
                {
                    state->ClaimDailyQuest(index);
                }
            }
            else if (key == 'k' || key == 27)
            {
                view.questsOpen = false;
            }
            return;
        }
        switch (key)
        {
        case 27:
            if (PanelOpen())
            {
                CancelQuestScene();
                view.dialogueOpen = false;
                view.journalOpen = false;
                view.helpOpen = false;
                view.questsOpen = false;
            }
            else
            {
                ExitGame();
            }
            break;
        case '\t':
            if (!PanelOpen())
            {
                SwitchRealmSafely();
            }
            break;
        case 'm':
            if (!PanelOpen())
            {
                ClearHeldInput();
                keys[key] = true;
                view.mapOpen = true;
                view.mapTab = prototype::AreaMapTab::Npcs;
                view.mapSelection = 0;
                view.npcVisitFeedback.clear();
            }
            break;
        case 'e':
            Interact();
            break;
        case ' ':
        case '\r':
            if (view.dialogueOpen)
            {
                AdvanceDialogue();
            }
            break;
        case 'q':
            if (!PanelOpen())
            {
                state->Act(true);
            }
            break;
        case 'x':
            if (!PanelOpen() && state->realm == 1)
            {
                ChallengeNearbyResident();
            }
            break;
        case 'h':
            if (!PanelOpen() && state->realm == 1)
            {
                state->UseRecoveryKit();
            }
            break;
        case '4':
        case '5':
        case '6':
            if (!PanelOpen() && state->realm == 1)
            {
                state->UpgradeResonance(int(key - '4') + 1);
            }
            break;
        case 'r':
            if (!PanelOpen() && state->realm == 1)
            {
                const int previousDeaths = state->deaths;
                state->Die();
                view.deathFlash = 1.0f;
                if (state->deaths > previousDeaths)
                {
                    OpenCinematic(narrative::StoryMoment::FirstEcho);
                }
            }
            else if (state->realm == 0)
            {
                state->message = L"유실체 탄생 체험은 루미아에서 [R]로 진행합니다.";
            }
            break;
        case 'b':
            if (!PanelOpen())
            {
                state->broadcasting = !state->broadcasting;
                state->message = state->broadcasting
                                     ? L"방송을 시작했습니다 · 오늘의 발견을 함께 나눠요."
                                     : L"방송을 마쳤습니다 · 이제 우리끼리 이야기할 시간입니다.";
                state->Save();
            }
            break;
        case 'j':
            CancelQuestScene();
            view.journalOpen = !view.journalOpen;
            view.dialogueOpen = view.helpOpen = false;
            view.questsOpen = false;
            break;
        case 'k':
            CancelQuestScene();
            view.questsOpen = true;
            view.questTab = 0;
            view.questRestartPending = false;
            view.npcVisitFeedback.clear();
            view.dialogueOpen = false;
            view.journalOpen = false;
            view.helpOpen = false;
            break;
        case '1':
            if (questSceneActive)
            {
                ChooseQuestOption(0);
                break;
            }
            if (view.dialogueOpen && !view.dialogue.Complete())
            {
                view.dialogue.RevealAll();
            }
            else if (view.dialogueOpen && view.dialogue.choicesAvailable
                     && !view.dialogue.HasNextPage())
            {
                state->Act(true);
                OpenDialogue(
                    L"오늘은 네가 가고 싶은 데부터 가자.\n함께 걷다 보면, 네가 좋아하는 것도 알게 되겠지.",
                    narrative::Speaker::Player);
            }
            break;
        case '2':
            if (questSceneActive)
            {
                ChooseQuestOption(1);
                break;
            }
            if (view.dialogueOpen && !view.dialogue.Complete())
            {
                view.dialogue.RevealAll();
            }
            else if (view.dialogueOpen && view.dialogue.choicesAvailable
                     && !view.dialogue.HasNextPage())
            {
                state->curiosity += 0.08f;
                const float total = state->protection + state->aggression + state->curiosity;
                state->protection /= total;
                state->aggression /= total;
                state->curiosity /= total;
                state->message = L"관찰하는 선택을 기록했습니다 · 탐험 성향이 조금 자랍니다.";
                state->Save();
                OpenDialogue(
                    L"조금만 더, 네 이야기를 듣고 싶어.\n말하지 않아도 괜찮아. 서두르지 않을게.",
                    narrative::Speaker::Player);
            }
            break;
        default:
            break;
        }
    }

    void SpecialDown(int key)
    {
        if (view.mapOpen)
        {
            if (key == GLFW_KEY_UP || key == GLFW_KEY_DOWN)
            {
                prototype::MoveAreaMapSelection(*state, view, key == GLFW_KEY_UP ? -1 : 1);
            }
            return;
        }
        if (view.dialogueOpen && view.dialogue.CinematicActive())
        {
            return;
        }
        if (key == GLFW_KEY_LEFT)
        {
            arrowLeft = true;
        }
        if (key == GLFW_KEY_RIGHT)
        {
            arrowRight = true;
        }
        if (key == GLFW_KEY_UP)
        {
            arrowUp = true;
        }
        if (key == GLFW_KEY_DOWN)
        {
            arrowDown = true;
        }
        if (key == GLFW_KEY_F1)
        {
            view.shopNpc = 0;
            CancelQuestScene();
            view.helpOpen = !view.helpOpen;
            view.dialogueOpen = view.journalOpen = false;
            view.questsOpen = false;
        }
        if (key == GLFW_KEY_F5)
        {
            if (state->Save())
            {
                state->message = L"현재 세계와 생명의 기록을 저장했습니다.";
            }
        }
        auto& effects = renderer->PostProcessing();
        if (key == GLFW_KEY_F2)
        {
            effects.enabled = !effects.enabled;
            state->message = effects.enabled
                                 ? L"후처리 켜짐 · HDR 톤 매핑과 화면 효과를 적용합니다."
                                 : L"후처리 꺼짐 · 기본 장면과 비교할 수 있습니다.";
        }
        if (key == GLFW_KEY_F3)
        {
            effects.bloomEnabled = !effects.bloomEnabled;
            state->message =
                effects.bloomEnabled ? L"블룸 켜짐 · 밝은 빛이 부드럽게 번집니다." : L"블룸 꺼짐";
        }
        if (key == GLFW_KEY_F4)
        {
            effects.vignetteEnabled = !effects.vignetteEnabled;
            state->message = effects.vignetteEnabled
                                 ? L"비넷 켜짐 · 화면 가장자리를 차분하게 낮춥니다."
                                 : L"비넷 꺼짐";
        }
        if (key == GLFW_KEY_F6)
        {
            effects.edgeBlurEnabled = !effects.edgeBlurEnabled;
            state->message = effects.edgeBlurEnabled
                                 ? L"가장자리 블러 켜짐 · 중심에서 멀수록 부드러워집니다."
                                 : L"가장자리 블러 꺼짐";
        }
    }

    void SpecialUp(int key)
    {
        if (key == GLFW_KEY_LEFT)
        {
            arrowLeft = false;
        }
        if (key == GLFW_KEY_RIGHT)
        {
            arrowRight = false;
        }
        if (key == GLFW_KEY_UP)
        {
            arrowUp = false;
        }
        if (key == GLFW_KEY_DOWN)
        {
            arrowDown = false;
        }
    }

    unsigned char CharacterKey(int key)
    {
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
        {
            return static_cast<unsigned char>('a' + key - GLFW_KEY_A);
        }
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        {
            return static_cast<unsigned char>('0' + key - GLFW_KEY_0);
        }
        if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
        {
            return static_cast<unsigned char>('0' + key - GLFW_KEY_KP_0);
        }
        switch (key)
        {
        case GLFW_KEY_ESCAPE:
            return 27;
        case GLFW_KEY_TAB:
            return '\t';
        case GLFW_KEY_SPACE:
            return ' ';
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            return '\r';
        default:
            return 0;
        }
    }

    void KeyEvent(GLFWwindow* window, int key, int, int action, int)
    {
        if (captureMode || glfwWindowShouldClose(window) || action == GLFW_REPEAT)
        {
            return;
        }
        const unsigned char character = CharacterKey(key);
        if (action == GLFW_RELEASE)
        {
            if (character)
            {
                keys[character] = false;
            }
            else
            {
                SpecialUp(key);
            }
            return;
        }
        if (!HasGameInputFocus())
        {
            return;
        }
        if (character)
        {
            KeyDown(character);
        }
        else if ((key >= GLFW_KEY_RIGHT && key <= GLFW_KEY_UP)
                 || (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F6))
        {
            SpecialDown(key);
        }
    }

    void UpdateGame(double elapsed)
    {
        const double dt = std::min(0.05, elapsed);
        if (captureMode)
        {
            view.time = 12.0;
        }
        else
        {
            const bool hasInputFocus = HasGameInputFocus();
            if (!hasInputFocus)
            {
                ClearHeldInput();
            }
            const bool sprinting = hasInputFocus
                                   && (glfwGetKey(gameWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS
                                       || glfwGetKey(gameWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            view.time += dt;
            if (view.dialogueOpen)
            {
                view.dialogue.Tick(dt);
                if (view.dialogue.ShouldClose())
                {
                    view.dialogueOpen = false;
                }
            }
            float moveX = 0.0f;
            float moveY = 0.0f;
            if (hasInputFocus && !PanelOpen())
            {
                const float screenX = (keys['d'] || arrowRight ? 1.0f : 0.0f)
                                      - (keys['a'] || arrowLeft ? 1.0f : 0.0f);
                const float screenY =
                    (keys['s'] || arrowDown ? 1.0f : 0.0f) - (keys['w'] || arrowUp ? 1.0f : 0.0f);
                moveX = screenX + screenY;
                moveY = screenY - screenX;
                const double length = std::sqrt(moveX * moveX + moveY * moveY);
                if (length > 0.0)
                {
                    const double baseSpeed =
                        state->realm == 1 ? state->combat.Stats().moveSpeed : 3.0;
                    const double distance = baseSpeed * (sprinting ? 1.8 : 1.0) * dt;
                    const double candidateX = state->x + moveX / length * distance;
                    const double candidateY = state->y + moveY / length * distance;
                    if (levels->IsBlocked(candidateX, candidateY, state->realm))
                    {
                        const double axisX = state->x + (moveX > 0.0f ? distance : -distance);
                        const double axisY = state->y + (moveY > 0.0f ? distance : -distance);
                        if (moveX != 0.0f && !levels->IsBlocked(axisX, state->y, state->realm))
                        {
                            moveY = 0.0f;
                        }
                        else if (moveY != 0.0f && !levels->IsBlocked(state->x, axisY, state->realm))
                        {
                            moveX = 0.0f;
                        }
                        else
                        {
                            moveX = moveY = 0.0f;
                        }
                    }
                }
            }
            state->Update(elapsed, moveX, moveY, sprinting);
            if (view.shopNpc && !state->residents.CanTrade(view.shopNpc, state->x, state->y))
            {
                view.shopNpc = 0;
                state->message = L"상인이 거래 범위를 벗어났습니다.";
            }
            view.guarding = hasInputFocus && !PanelOpen() && state->realm == 1 && keys['q'];
            if (!PanelOpen() && state->realm == 1)
            {
                const int previousDeaths = state->deaths;
                const bool senderDefeated = state->combat.growth.senderDefeated;
                state->UpdateCombat(dt, view.guarding);
                if (state->deaths > previousDeaths)
                {
                    view.deathFlash = 1.0f;
                    OpenCinematic(narrative::StoryMoment::FirstEcho);
                }
                else if (!senderDefeated && state->combat.growth.senderDefeated)
                {
                    OpenCinematic(narrative::StoryMoment::BossResolved);
                }
            }
            const double smoothing = 1.0 - std::exp(-7.0 * dt);
            view.cameraX += (state->x - view.cameraX) * smoothing;
            view.cameraY += (state->y - view.cameraY) * smoothing;
            view.attack = std::max(0.0f, view.attack - static_cast<float>(dt * 2.4));
            view.deathFlash = std::max(0.0f, view.deathFlash - static_cast<float>(dt * 1.1));
        }
        if (!captureMode)
        {
            levels->Update(dt, *state, view);
            PublishMonitor();
        }
    }

    void WaitForFrameOrInput(HANDLE frameTimer, std::chrono::steady_clock::duration remaining)
    {
        // A 16 ms Win32 message timeout can round up to two 15.6 ms clock ticks.
        // The per-window loop can wait on a precise timer and still wake on input.
        if (frameTimer)
        {
            using TimerTick = std::chrono::duration<LONGLONG, std::ratio<1, 10000000>>;
            LARGE_INTEGER due{};
            due.QuadPart = -std::chrono::ceil<TimerTick>(remaining).count();
            if (SetWaitableTimer(frameTimer, &due, 0, nullptr, nullptr, FALSE)
                && MsgWaitForMultipleObjectsEx(
                       1, &frameTimer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) != WAIT_FAILED)
            {
                return;
            }
        }
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(remaining);
        glfwWaitEventsTimeout(std::chrono::duration<double>(wait).count());
    }

    void RunFrameLoop()
    {
        using Clock = std::chrono::steady_clock;
        constexpr auto frameInterval = std::chrono::milliseconds(16);
        const HANDLE frameTimer =
            CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                   TIMER_MODIFY_STATE | SYNCHRONIZE);
        auto previousFrame = Clock::now();
        auto nextFrame = previousFrame;
        while (!glfwWindowShouldClose(gameWindow))
        {
            glfwPollEvents();
            if (glfwWindowShouldClose(gameWindow))
            {
                break;
            }
            const auto now = Clock::now();
            if (now < nextFrame)
            {
                WaitForFrameOrInput(frameTimer, nextFrame - now);
                continue;
            }
            UpdateGame(std::chrono::duration<double>(now - previousFrame).count());
            previousFrame = now;
            nextFrame += frameInterval;
            if (nextFrame <= now)
            {
                nextFrame = now + frameInterval;
            }
            if (!glfwGetWindowAttrib(gameWindow, GLFW_ICONIFIED))
            {
                RenderScene();
            }
        }
        if (frameTimer)
        {
            CloseHandle(frameTimer);
        }
    }

    bool ParseCommandLine()
    {
        int count = 0;
        LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
        if (!arguments)
        {
            return false;
        }
        bool valid = true;
        for (int i = 1; i < count; ++i)
        {
            if (std::wstring(arguments[i]) == L"--capture")
            {
                if (i + 2 >= count)
                {
                    valid = false;
                    break;
                }
                const std::wstring realmArgument = arguments[++i];
                if (realmArgument != L"city" && realmArgument != L"lumia")
                {
                    valid = false;
                    break;
                }
                captureMode = true;
                captureRealm = realmArgument == L"lumia" ? 1 : 0;
                capturePath = arguments[++i];
            }
        }
        LocalFree(arguments);
        if (!valid)
        {
            std::cerr << "Usage: SimpleGame.exe --capture city|lumia output.png\n";
        }
        return valid;
    }
} // namespace

static int RunGame()
{
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    if (captureMode)
    {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }
    gameWindow =
        glfwCreateWindow(1440, 900, "ECHO | Lumia - Open World RPG Prototype", nullptr, nullptr);
    if (!gameWindow)
    {
        return 1;
    }
    nativeGameWindow = glfwGetWin32Window(gameWindow);
    glfwSetWindowPos(gameWindow, 80, 50);
    glfwMakeContextCurrent(gameWindow);
    glfwSwapInterval(0);
    glewExperimental = GL_TRUE;
    const GLenum glewStatus = glewInit();
    if (glewStatus != GLEW_OK)
    {
        std::cerr << "GLEW initialization failed: " << glewGetErrorString(glewStatus) << '\n';
        return 1;
    }
    // Some GLEW builds leave an extension-query error during core-context initialization.
    glGetError();
    if (!glewIsSupported("GL_VERSION_3_3"))
    {
        std::cerr << "OpenGL 3.3 is required for the prototype renderer.\n";
        return 1;
    }
    int framebufferWidth = 0;
    int framebufferHeight = 0;
    glfwGetFramebufferSize(gameWindow, &framebufferWidth, &framebufferHeight);
    renderer = std::make_unique<Renderer>(framebufferWidth, framebufferHeight);
    if (!renderer->IsInitialized())
    {
        std::cerr << "Prototype renderer initialization failed.\n";
        Cleanup();
        return 1;
    }
    wchar_t executable[32768];
    const DWORD executableLength = GetModuleFileNameW(nullptr, executable, _countof(executable));
    if (executableLength && executableLength < _countof(executable))
    {
        const auto modelPack = std::filesystem::path(executable).parent_path() / L"Assets"
                               / L"Models" / L"EchoesModels.bin";
        std::string assetError;
        if (renderer->LoadModels(modelPack, assetError))
        {
            std::cout << "[Assets] Loaded " << renderer->Models().Size() << " Blender models.\n";
        }
        else
        {
            std::cerr << "[Assets] " << assetError << ". Using prototype models.\n";
        }
    }
    state.reset(new echo::GameState(!captureMode));
    levels = std::make_unique<prototype::LevelManager>();
    if (captureMode)
    {
        state->realm = captureRealm;
        state->x = state->y = 0.0;
        state->protection = 7.0f / 14.0f;
        state->aggression = 2.0f / 14.0f;
        state->curiosity = 5.0f / 14.0f;
        state->broadcasting = true;
        state->deaths = 1;
        state->discoveries.clear();
        state->echoes.clear();
        echo::EchoLife life;
        life.id = 1;
        life.x = 1.6;
        life.y = 0.5;
        life.protection = state->protection;
        life.aggression = state->aggression;
        life.curiosity = state->curiosity;
        state->echoes.push_back(life);
        if (captureRealm == 1)
        {
            state->combat.EnsureNearbyZones(0.0, 0.0);
            state->residents.Update(0, true, 0, 0);
        }
        state->message =
            captureRealm == 0
                ? L"2050년, 익숙한 도시에서 시작하는 낯선 이야기."
                : L"하나의 죽음은 하나의 생명을 만든다 · 당신의 선택에서 태어난 유실체.";
        view.time = 12.0;
    }
    if (!captureMode)
    {
        EnsureWalkablePosition();
        profiler.Start(mesh::SourceName(renderer->MeshCacheSource()));
        if (monitor.Start())
        {
            PublishMonitor();
            std::cout << "[Monitor] http://127.0.0.1:" << monitor.Port() << "/ | JSON: /api/status"
                      << std::endl;
        }
        else
        {
            std::cerr << "[Monitor] Local server could not start.\n";
        }
    }
    view.cameraX = state->x;
    view.cameraY = state->y;
    glfwSetFramebufferSizeCallback(gameWindow, Resize);
    glfwSetKeyCallback(gameWindow, KeyEvent);
    glfwSetWindowFocusCallback(gameWindow, FocusChanged);
    std::cout
        << "ECHO prototype | WASD/arrows move | TAB realm | E interact | Q protect\n"
        << "Automatic ranged attack | Hold Q guard | 4/5/6 growth | B broadcast | J journal\n";
    RunFrameLoop();
    if (!captureMode)
    {
        state->Save();
    }
    Cleanup();
    return resultCode;
}

int main()
{
    if (!ParseCommandLine())
    {
        return 2;
    }
    glfwSetErrorCallback([](int code, const char* description) {
        std::cerr << "[GLFW] " << code << ": " << description << '\n';
    });
    if (!glfwInit())
    {
        return 1;
    }
    const int result = RunGame();
    glfwTerminate();
    return result;
}
