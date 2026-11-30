#pragma once

#include <chrono>
#include <cstdint>
#include <fstream>
#include <vector>

struct RenderStats;
struct PostProcessSettings;

class FrameProfiler
{
public:
    using Clock = std::chrono::steady_clock;

    void Start(const char* meshSource);
    void Record(const RenderStats& stats,
                const PostProcessSettings& effects,
                int realm,
                const char* view,
                double x,
                double y,
                Clock::time_point renderStart,
                Clock::time_point swapStart,
                Clock::time_point presented);

private:
    std::ofstream m_Csv;
    Clock::time_point m_Start;
    Clock::time_point m_Previous;
    Clock::time_point m_ReportStart;
    uint64_t m_Frame = 0;
    uint64_t m_TotalDraws = 0;
    unsigned m_MinDraws = 0;
    unsigned m_MaxDraws = 0;
    std::vector<double> m_FrameTimes;
    double m_Fps = 0;
    const char* m_MeshSource = "";
};
