#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "FrameProfiler.h"
#include "Renderer.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <locale>

namespace
{
    double Milliseconds(FrameProfiler::Clock::duration duration)
    {
        return std::chrono::duration<double, std::milli>(duration).count();
    }
} // namespace

void FrameProfiler::Start(const char* meshSource)
{
    m_MeshSource = meshSource;
    wchar_t executable[32768];
    const DWORD length = GetModuleFileNameW(nullptr, executable, _countof(executable));
    if (length && length < _countof(executable))
    {
        const auto directory = std::filesystem::path(executable).parent_path() / L"Profiles";
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (!error)
        {
            SYSTEMTIME time{};
            GetLocalTime(&time);
            char name[96];
            std::snprintf(name,
                          sizeof(name),
                          "render-%04d%02d%02d-%02d%02d%02d-%03d-%lu.csv",
                          time.wYear,
                          time.wMonth,
                          time.wDay,
                          time.wHour,
                          time.wMinute,
                          time.wSecond,
                          time.wMilliseconds,
                          GetCurrentProcessId());
            m_Csv.open(directory / name);
            if (m_Csv)
            {
                m_Csv.imbue(std::locale::classic());
                m_Csv << std::fixed << std::setprecision(3)
                      << "frame,elapsed_ms,realm,view,player_x,player_y,viewport_w,viewport_h,"
                         "frame_ms,render_cpu_ms,swap_cpu_ms,gpu_sample_frame,gpu_ms,"
                         "fps_last_window,draws_total,draws_world,draws_ui,draws_post,"
                         "texture_capacity_flushes,text_eviction_flushes,vertex_capacity_flushes,"
                         "instanced_draws,terrain_instances,"
                         "dynamic_vertices,instanced_vertices,stream_bytes,text_hits,text_misses,"
                         "image_hits,image_misses,post_enabled,bloom_enabled,vignette_enabled,"
                         "edge_blur_enabled,mesh_cache_source\n";
                std::printf("[Perf] CSV Profiles/%s | mesh_cache=%s\n", name, meshSource);
            }
        }
    }
    if (!m_Csv.is_open())
    {
        std::fprintf(stderr, "[Perf] CSV unavailable | mesh_cache=%s\n", meshSource);
    }
    m_FrameTimes.reserve(128);
}

void FrameProfiler::Record(const RenderStats& stats,
                           const PostProcessSettings& effects,
                           int realm,
                           const char* view,
                           double x,
                           double y,
                           Clock::time_point renderStart,
                           Clock::time_point swapStart,
                           Clock::time_point presented)
{
    const unsigned draws = stats.DrawCalls();
    if (m_Frame++ == 0)
    {
        m_Start = renderStart;
        m_ReportStart = presented;
        m_Previous = presented;
    }
    const double frameMs = Milliseconds(presented - m_Previous);
    const double renderMs = Milliseconds(swapStart - renderStart);
    const double swapMs = Milliseconds(presented - swapStart);
    m_Previous = presented;

    if (m_Frame > 1)
    {
        if (m_FrameTimes.empty())
        {
            m_MinDraws = draws;
            m_MaxDraws = draws;
        }
        m_MinDraws = std::min(m_MinDraws, draws);
        m_MaxDraws = std::max(m_MaxDraws, draws);
        m_TotalDraws += draws;
        m_FrameTimes.push_back(frameMs);
    }
    const double windowMs = Milliseconds(presented - m_ReportStart);
    if (windowMs >= 1000 && !m_FrameTimes.empty())
    {
        const auto frames = m_FrameTimes.size();
        const auto p95 = m_FrameTimes.begin() + (frames * 95 + 99) / 100 - 1;
        const double worstFrame = *std::max_element(m_FrameTimes.begin(), m_FrameTimes.end());
        std::nth_element(m_FrameTimes.begin(), p95, m_FrameTimes.end());
        m_Fps = frames * 1000.0 / windowMs;
        std::printf(
            "[Perf] FPS %.1f | Draw calls/frame %u (avg %.1f, min %u, max %u)"
            " | world/UI/post %u/%u/%u | frame p95/max %.2f/%.2f ms | cpu %.2f + swap %.2f ms"
            " | texture splits %u | terrain %u | stream %.1f KiB\n",
            m_Fps,
            draws,
            static_cast<double>(m_TotalDraws) / frames,
            m_MinDraws,
            m_MaxDraws,
            stats.worldDraws,
            stats.uiDraws,
            stats.postDraws,
            *p95,
            worstFrame,
            renderMs,
            swapMs,
            stats.textureCapacityFlushes,
            stats.terrainInstances,
            stats.streamBytes / 1024.0);
        std::fflush(stdout);
        m_ReportStart = presented;
        m_FrameTimes.clear();
        m_TotalDraws = 0;
        if (m_Csv.is_open())
        {
            m_Csv.flush();
        }
    }
    if (m_Csv.is_open() && m_Csv)
    {
        m_Csv << stats.frame << ',' << Milliseconds(presented - m_Start) << ',' << realm << ','
              << view << ',' << x << ',' << y << ',' << stats.viewportWidth << ','
              << stats.viewportHeight << ',' << frameMs << ',' << renderMs << ',' << swapMs << ','
              << stats.gpuSampleFrame << ',' << stats.gpuMs << ',' << m_Fps << ',' << draws << ','
              << stats.worldDraws << ',' << stats.uiDraws << ',' << stats.postDraws << ','
              << stats.textureCapacityFlushes << ',' << stats.textEvictionFlushes << ','
              << stats.vertexCapacityFlushes << ',' << stats.instancedDraws << ','
              << stats.terrainInstances << ',' << stats.dynamicVertices << ','
              << stats.instancedVertices << ',' << stats.streamBytes << ',' << stats.textHits << ','
              << stats.textMisses << ',' << stats.imageHits << ',' << stats.imageMisses << ','
              << effects.enabled << ',' << effects.bloomEnabled << ',' << effects.vignetteEnabled
              << ',' << effects.edgeBlurEnabled << ',' << m_MeshSource << '\n';
    }
}
