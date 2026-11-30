#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include "Renderer.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>

namespace
{
    const float CanvasWidth = 1440.0f;
    const float CanvasHeight = 900.0f;

    GLuint MakeShader(GLenum type, const char* source)
    {
        GLuint shader = glCreateShader(type);
        if (!shader)
        {
            return 0;
        }
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint compiled = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (!compiled)
        {
            char log[2048] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "Renderer shader compilation failed: " << log << std::endl;
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }
} // namespace

Renderer::Renderer(int width, int height)
{
    m_Program = CompileProgram();
    if (!m_Program)
    {
        return;
    }
    glGenVertexArrays(1, &m_VertexArray);
    glGenBuffers(1, &m_VertexBuffer);
    glBindVertexArray(m_VertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, m_VertexBuffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(0,
                          2,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, x)));
    glVertexAttribPointer(1,
                          2,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(2,
                          4,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, r)));
    glVertexAttribPointer(3,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, emission)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4,
                          1,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, slot)));
    glUseProgram(m_Program);
    GLint units[TextureSlots];
    for (unsigned index = 0; index < TextureSlots; ++index)
    {
        units[index] = static_cast<GLint>(index);
    }
    glUniform1iv(glGetUniformLocation(m_Program, "u_Textures[0]"), TextureSlots, units);
    glUniform1i(glGetUniformLocation(m_Program, "u_TerrainMesh"), TextureSlots);
    m_TerrainUniform = glGetUniformLocation(m_Program, "u_Terrain");
    m_LinearSceneUniform = glGetUniformLocation(m_Program, "u_LinearScene");
    m_Vertices.reserve(24576);
    m_Initialized = m_VertexArray != 0 && m_VertexBuffer != 0;
    if (m_Initialized)
    {
        m_Meshes = std::make_unique<mesh::Catalog>();
        m_MeshCacheSource = mesh::Load(*m_Meshes);
        InitializeTerrain();
        glGenQueries(static_cast<GLsizei>(m_GpuQueries.size()), m_GpuQueries.data());
    }
    m_PostProcess.reset(new PostProcess());
    if (!m_PostProcess->Initialize())
    {
        std::cerr << "Post-processing is unavailable; using direct rendering." << std::endl;
    }
    Resize(width, height);
}

Renderer::~Renderer()
{
    glDeleteQueries(static_cast<GLsizei>(m_GpuQueries.size()), m_GpuQueries.data());
    m_PostProcess.reset();
    glDeleteTextures(1, &m_TerrainMeshTexture);
    glDeleteBuffers(1, &m_TerrainMeshBuffer);
    glDeleteBuffers(1, &m_TerrainInstanceBuffer);
    glDeleteVertexArrays(1, &m_TerrainVertexArray);
    ClearTextCache();
    ClearImageCache();
    if (m_ImageDecoderToken)
    {
        Gdiplus::GdiplusShutdown(static_cast<ULONG_PTR>(m_ImageDecoderToken));
    }
    if (m_VertexBuffer)
    {
        glDeleteBuffers(1, &m_VertexBuffer);
    }
    if (m_VertexArray)
    {
        glDeleteVertexArrays(1, &m_VertexArray);
    }
    if (m_Program)
    {
        glDeleteProgram(m_Program);
    }
}

GLuint Renderer::CompileProgram()
{
    const char* vertexSource = R"GLSL(#version 330 core
layout(location = 0) in vec2 a_Position;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
layout(location = 3) in float a_Emission;
layout(location = 4) in float a_TextureSlot;
layout(location = 5) in vec3 a_TerrainInstance;
uniform bool u_Terrain;
uniform samplerBuffer u_TerrainMesh;
uniform int u_TileVertices;
flat out int v_TextureSlot;

out vec2 v_UV;
out vec4 v_Color;
out float v_Emission;

void main()
{
    vec2 position = a_Position;
    v_TextureSlot = int(a_TextureSlot);
    v_UV = a_UV;
    v_Color = a_Color;
    v_Emission = a_Emission;
    if (u_Terrain)
    {
        int index = 2 * (int(a_TerrainInstance.z) * u_TileVertices + gl_VertexID);
        position = a_TerrainInstance.xy + texelFetch(u_TerrainMesh, index).xy;
        v_Color = texelFetch(u_TerrainMesh, index + 1);
        v_TextureSlot = 0;
        v_UV = vec2(0.5);
        v_Emission = 0.0;
    }
    gl_Position = vec4(position.x / 720.0 - 1.0, 1.0 - position.y / 450.0, 0.0, 1.0);
}
)GLSL";

    const char* fragmentSource = R"GLSL(#version 330 core
in vec2 v_UV;
in vec4 v_Color;
in float v_Emission;

uniform sampler2D u_Textures[16];
flat in int v_TextureSlot;
uniform bool u_LinearScene;

out vec4 FragColor;

vec3 linearize(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

// GLSL 3.30 requires constant sampler indices. The textures have one mip level.
vec4 sampleBatch()
{
    switch (v_TextureSlot)
    {
    case 1: return textureLod(u_Textures[1], v_UV, 0.0);
    case 2: return textureLod(u_Textures[2], v_UV, 0.0);
    case 3: return textureLod(u_Textures[3], v_UV, 0.0);
    case 4: return textureLod(u_Textures[4], v_UV, 0.0);
    case 5: return textureLod(u_Textures[5], v_UV, 0.0);
    case 6: return textureLod(u_Textures[6], v_UV, 0.0);
    case 7: return textureLod(u_Textures[7], v_UV, 0.0);
    case 8: return textureLod(u_Textures[8], v_UV, 0.0);
    case 9: return textureLod(u_Textures[9], v_UV, 0.0);
    case 10: return textureLod(u_Textures[10], v_UV, 0.0);
    case 11: return textureLod(u_Textures[11], v_UV, 0.0);
    case 12: return textureLod(u_Textures[12], v_UV, 0.0);
    case 13: return textureLod(u_Textures[13], v_UV, 0.0);
    case 14: return textureLod(u_Textures[14], v_UV, 0.0);
    case 15: return textureLod(u_Textures[15], v_UV, 0.0);
    default: return vec4(1.0);
    }
}

void main()
{
    vec4 c = v_Color * sampleBatch();

    if (u_LinearScene)
    {
        c.rgb = linearize(clamp(c.rgb, 0.0, 1.0)) * (1.0 + max(v_Emission, 0.0));
    }

    FragColor = c;
}
)GLSL";
    GLuint vertex = MakeShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fragment = MakeShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vertex || !fragment)
    {
        if (vertex)
        {
            glDeleteShader(vertex);
        }
        if (fragment)
        {
            glDeleteShader(fragment);
        }
        return 0;
    }
    GLuint program = glCreateProgram();
    if (!program)
    {
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        return 0;
    }
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked)
    {
        char log[2048] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "Renderer shader link failed: " << log << std::endl;
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

void Renderer::Resize(int width, int height)
{
    m_WindowWidth = std::max(1, width);
    m_WindowHeight = std::max(1, height);
    float scale = std::min(m_WindowWidth / CanvasWidth, m_WindowHeight / CanvasHeight);
    m_ViewportWidth = std::max(1, static_cast<int>(std::round(CanvasWidth * scale)));
    m_ViewportHeight = std::max(1, static_cast<int>(std::round(CanvasHeight * scale)));
    m_ViewportX = (m_WindowWidth - m_ViewportWidth) / 2;
    m_ViewportY = (m_WindowHeight - m_ViewportHeight) / 2;
    if (m_PostProcess)
    {
        m_PostProcess->Resize(m_ViewportWidth, m_ViewportHeight);
    }
    glViewport(m_ViewportX, m_ViewportY, m_ViewportWidth, m_ViewportHeight);
}

void Renderer::BeginFrame(Color background)
{
    const auto previousStats = m_Stats;
    m_Stats = {};
    m_Stats.frame = previousStats.frame + 1;
    m_Stats.gpuSampleFrame = previousStats.gpuSampleFrame;
    m_Stats.gpuMs = previousStats.gpuMs;
    m_Stats.viewportWidth = m_ViewportWidth;
    m_Stats.viewportHeight = m_ViewportHeight;
    m_DrawOffset = Vec2();
    if (!m_Initialized)
    {
        return;
    }
    BeginGpuMeasurement();
    m_Vertices.clear();
    m_TerrainInstances.clear();
    m_TextureCount = 1;
    m_TextureSlot = 0;
    m_InOverlay = false;
    m_SceneOffscreen = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glClearColor(background.r, background.g, background.b, background.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (m_PostProcess && m_PostProcess->BeginScene())
    {
        m_SceneOffscreen = true;
        // BeginScene selected the full offscreen viewport. Clear in linear space.
        auto linearize = [](float c)
        {
            return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
        };
        glClearColor(linearize(background.r),
                     linearize(background.g),
                     linearize(background.b),
                     background.a);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    else
    {
        glViewport(m_ViewportX, m_ViewportY, m_ViewportWidth, m_ViewportHeight);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(m_Program);
    glUniform1i(m_TerrainUniform, GL_FALSE);
    glUniform1i(m_LinearSceneUniform, m_SceneOffscreen ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(m_VertexArray);
}

void Renderer::BeginOverlay()
{
    if (!m_Initialized || m_InOverlay)
    {
        return;
    }
    FlushTerrain();
    Flush();
    if (m_SceneOffscreen)
    {
        m_Stats.postDraws += m_PostProcess->Composite(m_ViewportX,
                                                      m_ViewportY,
                                                      m_ViewportWidth,
                                                      m_ViewportHeight,
                                                      m_PostSettings);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(m_ViewportX, m_ViewportY, m_ViewportWidth, m_ViewportHeight);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(m_Program);
    glUniform1i(m_TerrainUniform, GL_FALSE);
    glUniform1i(m_LinearSceneUniform, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(m_VertexArray);
    m_TextureCount = 1;
    m_TextureSlot = 0;
    m_InOverlay = true;
}

void Renderer::EndFrame()
{
    if (!m_Initialized)
    {
        return;
    }
    BeginOverlay();
    Flush();
    glBindVertexArray(0);
    glUseProgram(0);
    if (m_GpuQueryActive)
    {
        glEndQuery(GL_TIME_ELAPSED);
        m_GpuQueryActive = false;
    }
}

void Renderer::BeginGpuMeasurement()
{
    // Read only completed queries. A busy GPU can fill the ring and skip a sample.
    while (m_GpuPending > 0)
    {
        GLint available = GL_FALSE;
        glGetQueryObjectiv(m_GpuQueries[m_GpuRead], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available)
        {
            break;
        }
        GLuint64 elapsedNs = 0;
        glGetQueryObjectui64v(m_GpuQueries[m_GpuRead], GL_QUERY_RESULT, &elapsedNs);
        m_Stats.gpuSampleFrame = m_GpuQueryFrames[m_GpuRead];
        m_Stats.gpuMs = elapsedNs / 1000000.0;
        m_GpuRead = (m_GpuRead + 1) % m_GpuQueries.size();
        --m_GpuPending;
    }
    if (m_GpuQueries.front() && m_GpuPending < m_GpuQueries.size())
    {
        const size_t write = (m_GpuRead + m_GpuPending) % m_GpuQueries.size();
        glBeginQuery(GL_TIME_ELAPSED, m_GpuQueries[write]);
        m_GpuQueryFrames[write] = m_Stats.frame;
        ++m_GpuPending;
        m_GpuQueryActive = true;
    }
}

void Renderer::InitializeTerrain()
{
    static_assert(sizeof(mesh::TileVertex) == 8 * sizeof(float));
    glGenVertexArrays(1, &m_TerrainVertexArray);
    glGenBuffers(1, &m_TerrainInstanceBuffer);
    glGenBuffers(1, &m_TerrainMeshBuffer);
    glGenTextures(1, &m_TerrainMeshTexture);
    glBindVertexArray(m_TerrainVertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, m_TerrainInstanceBuffer);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainInstance), nullptr);
    glVertexAttribDivisor(5, 1);
    glBindBuffer(GL_TEXTURE_BUFFER, m_TerrainMeshBuffer);
    glBufferData(GL_TEXTURE_BUFFER,
                 sizeof(m_Meshes->tiles),
                 m_Meshes->tiles.data(),
                 GL_STATIC_DRAW);
    glBindTexture(GL_TEXTURE_BUFFER, m_TerrainMeshTexture);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_TerrainMeshBuffer);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    glBindVertexArray(m_VertexArray);
    glUniform1i(glGetUniformLocation(m_Program, "u_TileVertices"), mesh::TileVertices);
    m_TerrainInstances.reserve(1024);
}

void Renderer::CountDraw()
{
    if (m_InOverlay)
    {
        ++m_Stats.uiDraws;
    }
    else
    {
        ++m_Stats.worldDraws;
    }
}

void Renderer::Flush()
{
    if (!m_Vertices.empty())
    {
        for (unsigned slot = 1; slot < m_TextureCount; ++slot)
        {
            glActiveTexture(GL_TEXTURE0 + slot);
            glBindTexture(GL_TEXTURE_2D, m_BatchTextures[slot]);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ARRAY_BUFFER, m_VertexBuffer);
        const size_t bytes = m_Vertices.size() * sizeof(Vertex);
        glBufferData(GL_ARRAY_BUFFER, bytes, m_Vertices.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_Vertices.size()));
        CountDraw();
        m_Stats.dynamicVertices += static_cast<unsigned>(m_Vertices.size());
        m_Stats.streamBytes += static_cast<unsigned>(bytes);
        m_Vertices.clear();
    }
    m_TextureCount = 1;
    m_TextureSlot = 0;
}

void Renderer::FlushTerrain()
{
    if (m_TerrainInstances.empty())
    {
        return;
    }
    glBindVertexArray(m_TerrainVertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, m_TerrainInstanceBuffer);
    const size_t bytes = m_TerrainInstances.size() * sizeof(TerrainInstance);
    glBufferData(GL_ARRAY_BUFFER, bytes, m_TerrainInstances.data(), GL_STREAM_DRAW);
    glActiveTexture(GL_TEXTURE0 + TextureSlots);
    glBindTexture(GL_TEXTURE_BUFFER, m_TerrainMeshTexture);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(m_TerrainUniform, GL_TRUE);
    const auto count = static_cast<GLsizei>(m_TerrainInstances.size());
    glDrawArraysInstanced(GL_TRIANGLES, 0, mesh::TileVertices, count);
    glUniform1i(m_TerrainUniform, GL_FALSE);
    glBindVertexArray(m_VertexArray);
    CountDraw();
    ++m_Stats.instancedDraws;
    m_Stats.terrainInstances += count;
    m_Stats.instancedVertices += mesh::TileVertices * count;
    m_Stats.streamBytes += static_cast<unsigned>(bytes);
    m_TerrainInstances.clear();
}

void Renderer::TerrainTile(Vec2 center, unsigned flags)
{
    if (!m_Initialized || flags >= mesh::TileVariants)
    {
        return;
    }
    if (!m_Vertices.empty())
    {
        Flush();
    }
    if (m_TerrainInstances.size() >= 2048)
    {
        FlushTerrain();
    }
    m_TerrainInstances.push_back(
        {center.x + m_DrawOffset.x, center.y + m_DrawOffset.y, static_cast<float>(flags)});
}

void Renderer::UseTexture(GLuint texture)
{
    // Keep scene graph submission order even when switching vertex paths.
    FlushTerrain();
    if (m_Vertices.size() >= MaximumBatchVertices)
    {
        ++m_Stats.vertexCapacityFlushes;
        Flush();
    }
    const auto end = m_BatchTextures.begin() + m_TextureCount;
    const auto found = std::find(m_BatchTextures.begin(), end, texture);
    if (found != end)
    {
        m_TextureSlot = static_cast<float>(found - m_BatchTextures.begin());
        return;
    }
    if (m_TextureCount == TextureSlots)
    {
        ++m_Stats.textureCapacityFlushes;
        Flush();
    }
    m_TextureSlot = static_cast<float>(m_TextureCount);
    m_BatchTextures[m_TextureCount++] = texture;
}

void Renderer::Triangle(Vec2 a, Vec2 b, Vec2 c, Color color)
{
    a.x += m_DrawOffset.x;
    a.y += m_DrawOffset.y;
    b.x += m_DrawOffset.x;
    b.y += m_DrawOffset.y;
    c.x += m_DrawOffset.x;
    c.y += m_DrawOffset.y;
    m_Vertices.push_back(
        {a.x, a.y, .5f, .5f, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot});
    m_Vertices.push_back(
        {b.x, b.y, .5f, .5f, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot});
    m_Vertices.push_back(
        {c.x, c.y, .5f, .5f, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot});
}

void Renderer::Polygon(const std::vector<Vec2>& vertices, Color color)
{
    DrawPolygon(vertices.data(), vertices.size(), color);
}

void Renderer::Polygon(std::initializer_list<Vec2> vertices, Color color)
{
    DrawPolygon(vertices.begin(), vertices.size(), color);
}

void Renderer::DrawPolygon(const Vec2* vertices, size_t count, Color color)
{
    if (!m_Initialized || count < 3 || color.a <= 0)
    {
        return;
    }
    UseTexture(0);
    for (size_t i = 1; i + 1 < count; ++i)
    {
        Triangle(vertices[0], vertices[i], vertices[i + 1], color);
    }
}

void Renderer::Rect(float x, float y, float width, float height, Color color)
{
    if (!m_Initialized || width <= 0 || height <= 0 || color.a <= 0)
    {
        return;
    }
    UseTexture(0);
    Triangle(Vec2(x, y), Vec2(x + width, y), Vec2(x + width, y + height), color);
    Triangle(Vec2(x, y), Vec2(x + width, y + height), Vec2(x, y + height), color);
}

void Renderer::RoundedRect(float x, float y, float width, float height, float radius, Color color)
{
    if (width <= 0 || height <= 0)
    {
        return;
    }
    radius = std::max(0.0f, std::min(radius, std::min(width, height) * .5f));
    if (radius < .5f)
    {
        Rect(x, y, width, height, color);
        return;
    }
    if (!m_Initialized || color.a <= 0)
    {
        return;
    }
    const Vec2 centers[] = {Vec2(x + width - radius, y + radius),
                            Vec2(x + width - radius, y + height - radius),
                            Vec2(x + radius, y + height - radius),
                            Vec2(x + radius, y + radius)};
    const auto point = [&](size_t index)
    {
        const auto offset = m_Meshes->corners[index];
        const auto center = centers[index / 9];
        return Vec2(center.x + offset.x * radius, center.y + offset.y * radius);
    };
    UseTexture(0);
    const Vec2 first = point(0);
    Vec2 previous = point(1);
    for (size_t index = 2; index < m_Meshes->corners.size(); ++index)
    {
        const Vec2 next = point(index);
        Triangle(first, previous, next, color);
        previous = next;
    }
}

void Renderer::Line(Vec2 start, Vec2 end, float thickness, Color color)
{
    if (thickness <= 0)
    {
        return;
    }
    float dx = end.x - start.x;
    float dy = end.y - start.y;
    float length = std::sqrt(dx * dx + dy * dy);
    if (length < .001f)
    {
        Circle(start.x, start.y, thickness * .5f, color);
        return;
    }
    float nx = -dy / length * thickness * .5f;
    float ny = dx / length * thickness * .5f;
    Polygon({Vec2(start.x + nx, start.y + ny),
             Vec2(end.x + nx, end.y + ny),
             Vec2(end.x - nx, end.y - ny),
             Vec2(start.x - nx, start.y - ny)},
            color);
}

void Renderer::Circle(float x, float y, float radius, Color color)
{
    if (!m_Initialized || radius <= 0 || color.a <= 0)
    {
        return;
    }
    UseTexture(0);
    const auto segments = static_cast<unsigned>(std::clamp(radius * 1.5f, 16.0f, 80.0f));
    const auto& arc = m_Meshes->arcs[segments];
    for (unsigned segment = 0; segment < segments; ++segment)
    {
        const auto a = arc[segment];
        const auto b = arc[segment + 1];
        Triangle(Vec2(x, y),
                 Vec2(x + a.x * radius, y + a.y * radius),
                 Vec2(x + b.x * radius, y + b.y * radius),
                 color);
    }
}

void Renderer::Ring(Vec2 center, float rx, float ry, float thickness, Color color)
{
    if (!m_Initialized || color.a <= 0 || thickness <= 0)
    {
        return;
    }

    const auto& arc = m_Meshes->arcs[64];
    Vec2 previous(center.x + rx, center.y);
    for (unsigned index = 1; index <= 64; ++index)
    {
        const Vec2 point(center.x + arc[index].x * rx, center.y + arc[index].y * ry);
        Line(previous, point, thickness, color);
        previous = point;
    }
}

void Renderer::Ellipse(float x, float y, float rx, float ry, unsigned segments, Color color)
{
    if (!m_Initialized || rx <= 0 || ry <= 0 || color.a <= 0)
    {
        return;
    }
    UseTexture(0);
    segments = std::clamp(segments, 16u, mesh::ArcSegments);
    const auto& arc = m_Meshes->arcs[segments];
    const Vec2 first(x + rx, y);
    for (unsigned index = 1; index + 1 < segments; ++index)
    {
        const auto a = arc[index];
        const auto b = arc[index + 1];
        Triangle(first, Vec2(x + a.x * rx, y + a.y * ry), Vec2(x + b.x * rx, y + b.y * ry), color);
    }
}

void Renderer::TexturedRect(float x, float y, float width, float height, Color color, float uEnd)
{
    x += m_DrawOffset.x;
    y += m_DrawOffset.y;
    const Vertex vertices[] = {
        {x, y, 0, 0, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot},
        {x + width, y, uEnd, 0, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot},
        {x + width,
         y + height,
         uEnd,
         1,
         color.r,
         color.g,
         color.b,
         color.a,
         color.emission,
         m_TextureSlot},
        {x, y, 0, 0, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot},
        {x + width,
         y + height,
         uEnd,
         1,
         color.r,
         color.g,
         color.b,
         color.a,
         color.emission,
         m_TextureSlot},
        {x, y + height, 0, 1, color.r, color.g, color.b, color.a, color.emission, m_TextureSlot}};
    m_Vertices.insert(m_Vertices.end(), vertices, vertices + 6);
}

Renderer::TextTexture Renderer::CreateTextTexture(const std::wstring& text, int pixels, int weight)
{
    TextTexture result = {0, 0, 0};
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
    {
        return result;
    }
    HFONT font = CreateFontW(-pixels,
                             0,
                             0,
                             0,
                             weight,
                             FALSE,
                             FALSE,
                             FALSE,
                             DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE,
                             L"Malgun Gothic");
    if (!font)
    {
        DeleteDC(dc);
        return result;
    }
    HGDIOBJ previousFont = SelectObject(dc, font);
    if (!previousFont || previousFont == HGDI_ERROR)
    {
        DeleteObject(font);
        DeleteDC(dc);
        return result;
    }
    result.advances.resize(text.size());
    SIZE measured = {};
    if (!GetTextExtentExPointW(dc,
                               text.c_str(),
                               static_cast<int>(text.size()),
                               0,
                               nullptr,
                               result.advances.data(),
                               &measured))
    {
        SelectObject(dc, previousFont);
        DeleteObject(font);
        DeleteDC(dc);
        return result;
    }
    RECT bounds = {0, 0, 0, 0};
    DrawTextW(dc,
              text.c_str(),
              static_cast<int>(text.size()),
              &bounds,
              DT_CALCRECT | DT_LEFT | DT_TOP | DT_NOPREFIX);
    result.width = std::max(1L, bounds.right - bounds.left + 3L);
    result.height = std::max(1L, bounds.bottom - bounds.top + 2L);
    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = result.width;
    bitmapInfo.bmiHeader.biHeight = -result.height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;
    void* bitmapPixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bitmapInfo, DIB_RGB_COLORS, &bitmapPixels, nullptr, 0);
    if (bitmap && bitmapPixels)
    {
        HGDIOBJ previousBitmap = SelectObject(dc, bitmap);
        if (!previousBitmap || previousBitmap == HGDI_ERROR)
        {
            DeleteObject(bitmap);
            SelectObject(dc, previousFont);
            DeleteObject(font);
            DeleteDC(dc);
            return result;
        }
        GdiFlush();
        std::memset(bitmapPixels, 0, result.width * result.height * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT drawBounds = {0, 0, result.width, result.height};
        const int drawnHeight = DrawTextW(dc,
                                          text.c_str(),
                                          static_cast<int>(text.size()),
                                          &drawBounds,
                                          DT_LEFT | DT_TOP | DT_NOPREFIX);
        const bool flushed = GdiFlush() != FALSE;
        const unsigned char* source = static_cast<const unsigned char*>(bitmapPixels);
        std::vector<unsigned char> data(static_cast<size_t>(result.width) * result.height * 4);
        for (int i = 0; i < result.width * result.height; ++i)
        {
            const unsigned char alpha =
                std::max(source[i * 4], std::max(source[i * 4 + 1], source[i * 4 + 2]));
            data[i * 4] = data[i * 4 + 1] = data[i * 4 + 2] = 255;
            data[i * 4 + 3] = alpha;
        }
        SelectObject(dc, previousBitmap);
        DeleteObject(bitmap);
        bitmap = nullptr;
        if (!flushed || drawnHeight <= 0)
        {
            SelectObject(dc, previousFont);
            DeleteObject(font);
            DeleteDC(dc);
            return result;
        }
        glGenTextures(1, &result.texture);
        glBindTexture(GL_TEXTURE_2D, result.texture);
        GLint previousUnpackAlignment = 4;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_RGBA8,
                     result.width,
                     result.height,
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_BYTE,
                     data.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        GLint uploadedWidth = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploadedWidth);
        if (uploadedWidth != result.width)
        {
            glDeleteTextures(1, &result.texture);
            result.texture = 0;
        }
    }
    if (bitmap)
    {
        DeleteObject(bitmap);
    }
    SelectObject(dc, previousFont);
    DeleteObject(font);
    DeleteDC(dc);
    return result;
}

void Renderer::ClearTextCache()
{
    for (const auto& entry : m_TextCache)
    {
        if (entry.second.texture)
        {
            glDeleteTextures(1, &entry.second.texture);
        }
    }
    m_TextCache.clear();
}

void Renderer::Text(float x,
                    float y,
                    const std::wstring& text,
                    float pixels,
                    Color color,
                    int weight,
                    size_t visibleCharacters)
{
    if (!m_Initialized || text.empty() || pixels <= 0 || color.a <= 0 || visibleCharacters == 0)
    {
        return;
    }
    int pixelHeight = std::max(1, static_cast<int>(std::round(pixels)));
    auto key = std::make_tuple(text, pixelHeight, weight);
    auto found = m_TextCache.find(key);
    if (found == m_TextCache.end())
    {
        ++m_Stats.textMisses;
        if (m_TextCache.size() >= 1024)
        {
            auto oldest = std::min_element(m_TextCache.begin(),
                                           m_TextCache.end(),
                                           [](const auto& left, const auto& right)
                                           {
                                               return left.second.lastUsed < right.second.lastUsed;
                                           });
            // A queued batch may still reference the texture being evicted.
            const auto end = m_BatchTextures.begin() + m_TextureCount;
            if (std::find(m_BatchTextures.begin(), end, oldest->second.texture) != end)
            {
                ++m_Stats.textEvictionFlushes;
                Flush();
            }
            glDeleteTextures(1, &oldest->second.texture);
            m_TextCache.erase(oldest);
        }
        TextTexture created = CreateTextTexture(text, pixelHeight, weight);
        if (!created.texture)
        {
            return;
        }
        found = m_TextCache.emplace(key, created).first;
    }
    else
    {
        ++m_Stats.textHits;
    }
    auto& texture = found->second;
    texture.lastUsed = ++m_TextUseCounter;
    int visibleWidth = texture.width;
    if (visibleCharacters < text.size())
    {
        visibleWidth = std::clamp(texture.advances[visibleCharacters - 1], 0, texture.width);
    }
    UseTexture(texture.texture);
    TexturedRect(x,
                 y,
                 static_cast<float>(visibleWidth),
                 static_cast<float>(texture.height),
                 color,
                 static_cast<float>(visibleWidth) / texture.width);
}

Renderer::TextTexture Renderer::CreateImageTexture(const std::wstring& relativePath)
{
    TextTexture result = {0, 0, 0};

    if (!m_ImageDecoderToken)
    {
        Gdiplus::GdiplusStartupInput startup;
        ULONG_PTR token = 0;

        if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        {
            return result;
        }

        m_ImageDecoderToken = static_cast<uintptr_t>(token);
    }

    std::vector<wchar_t> executablePath(32768, L'\0');
    const DWORD pathLength = GetModuleFileNameW(nullptr,
                                                executablePath.data(),
                                                static_cast<DWORD>(executablePath.size()));

    if (pathLength == 0 || pathLength >= executablePath.size())
    {
        return result;
    }

    std::wstring imagePath(executablePath.data(), pathLength);
    const size_t separator = imagePath.find_last_of(L"\\/");

    if (separator == std::wstring::npos)
    {
        return result;
    }

    imagePath = imagePath.substr(0, separator + 1) + relativePath;
    Gdiplus::Bitmap bitmap(imagePath.c_str(), FALSE);

    if (bitmap.GetLastStatus() != Gdiplus::Ok)
    {
        return result;
    }

    const UINT width = bitmap.GetWidth();
    const UINT height = bitmap.GetHeight();
    constexpr size_t maximumPixels = 16 * 1024 * 1024;

    if (width == 0 || height == 0 || width > 8192 || height > 8192
        || static_cast<size_t>(width) * height > maximumPixels)
    {
        return result;
    }

    Gdiplus::Rect rectangle(0, 0, static_cast<INT>(width), static_cast<INT>(height));
    Gdiplus::BitmapData locked = {};

    // ARGB, unlike PARGB, keeps straight alpha for GL_SRC_ALPHA blending.
    if (bitmap.LockBits(&rectangle, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &locked)
        != Gdiplus::Ok)
    {
        return result;
    }

    if (!locked.Scan0 || std::abs(static_cast<long long>(locked.Stride)) < width * 4LL)
    {
        bitmap.UnlockBits(&locked);
        return result;
    }

    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);

    for (UINT row = 0; row < height; ++row)
    {
        // Scan0 is the logical first row. Signed stepping also supports negative stride.
        const unsigned char* source = static_cast<const unsigned char*>(locked.Scan0)
                                      + static_cast<ptrdiff_t>(row) * locked.Stride;
        unsigned char* destination = pixels.data() + static_cast<size_t>(row) * width * 4;

        for (UINT column = 0; column < width; ++column)
        {
            const size_t offset = static_cast<size_t>(column) * 4;
            destination[offset] = source[offset + 2];
            destination[offset + 1] = source[offset + 1];
            destination[offset + 2] = source[offset];
            destination[offset + 3] = source[offset + 3];
        }
    }

    bitmap.UnlockBits(&locked);
    glGenTextures(1, &result.texture);

    if (!result.texture)
    {
        return result;
    }

    glBindTexture(GL_TEXTURE_2D, result.texture);
    GLint previousUnpackAlignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA8,
                 static_cast<GLsizei>(width),
                 static_cast<GLsizei>(height),
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    GLint uploadedWidth = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploadedWidth);

    if (uploadedWidth != static_cast<GLint>(width))
    {
        glDeleteTextures(1, &result.texture);
        result.texture = 0;
        return result;
    }

    result.width = static_cast<int>(width);
    result.height = static_cast<int>(height);
    return result;
}

void Renderer::ClearImageCache()
{
    for (const auto& entry : m_ImageCache)
    {
        if (entry.second.texture)
        {
            glDeleteTextures(1, &entry.second.texture);
        }
    }

    m_ImageCache.clear();
}

bool Renderer::Image(const std::wstring& relativePath,
                     float x,
                     float y,
                     float width,
                     float height,
                     Color tint,
                     bool cover,
                     bool mirror)
{
    if (!m_Initialized || relativePath.empty() || width <= 0 || height <= 0 || !std::isfinite(x)
        || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height))
    {
        return false;
    }

    if (tint.a <= 0)
    {
        return true;
    }

    auto found = m_ImageCache.find(relativePath);

    if (found == m_ImageCache.end())
    {
        ++m_Stats.imageMisses;
        const TextTexture loaded = CreateImageTexture(relativePath);
        found = m_ImageCache.emplace(relativePath, loaded).first;

        if (!loaded.texture)
        {
            std::wcerr << L"Portrait image could not be loaded: " << relativePath << std::endl;
        }
    }

    else
    {
        ++m_Stats.imageHits;
    }
    const TextTexture& image = found->second;

    if (!image.texture)
    {
        return false;
    }

    float u0 = 0;
    float u1 = 1;
    float v0 = 0;
    float v1 = 1;
    const float sourceAspect = static_cast<float>(image.width) / image.height;
    const float frameAspect = width / height;

    if (cover)
    {
        if (sourceAspect > frameAspect)
        {
            const float fraction = frameAspect / sourceAspect;
            u0 = (1 - fraction) * .5f;
            u1 = u0 + fraction;
        }
        else
        {
            const float fraction = sourceAspect / frameAspect;
            v0 = (1 - fraction) * .5f;
            v1 = v0 + fraction;
        }
    }
    else
    {
        const float scale = std::min(width / image.width, height / image.height);
        const float fittedWidth = image.width * scale;
        const float fittedHeight = image.height * scale;
        x += (width - fittedWidth) * .5f;
        y += (height - fittedHeight) * .5f;
        width = fittedWidth;
        height = fittedHeight;
    }

    if (mirror)
    {
        std::swap(u0, u1);
    }

    UseTexture(image.texture);
    x += m_DrawOffset.x;
    y += m_DrawOffset.y;
    const Vertex vertices[] = {
        {x, y, u0, v0, tint.r, tint.g, tint.b, tint.a, tint.emission, m_TextureSlot},
        {x + width, y, u1, v0, tint.r, tint.g, tint.b, tint.a, tint.emission, m_TextureSlot},
        {x + width,
         y + height,
         u1,
         v1,
         tint.r,
         tint.g,
         tint.b,
         tint.a,
         tint.emission,
         m_TextureSlot},
        {x, y, u0, v0, tint.r, tint.g, tint.b, tint.a, tint.emission, m_TextureSlot},
        {x + width,
         y + height,
         u1,
         v1,
         tint.r,
         tint.g,
         tint.b,
         tint.a,
         tint.emission,
         m_TextureSlot},
        {x, y + height, u0, v1, tint.r, tint.g, tint.b, tint.a, tint.emission, m_TextureSlot}};
    m_Vertices.insert(m_Vertices.end(), vertices, vertices + 6);
    return true;
}

void Renderer::DrawSolidRect(float x,
                             float y,
                             float,
                             float size,
                             float r,
                             float g,
                             float b,
                             float a)
{
    Rect(CanvasWidth * .5f + x - size * .5f,
         CanvasHeight * .5f - y - size * .5f,
         size,
         size,
         Color(r, g, b, a));
}
