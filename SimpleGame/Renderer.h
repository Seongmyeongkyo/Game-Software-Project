#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <vector>
#include <map>
#include <tuple>
#include <memory>
#include <cstdint>
#include <initializer_list>
#include "PostProcess.h"
#include "MeshCache.h"
#include "BlenderAssets.h"
#include "Dependencies/glew.h"

struct Color
{
    float r;
    float g;
    float b;
    float a;
    float emission = 0;

    Color(float red = 1, float green = 1, float blue = 1, float alpha = 1)
        : r(red),
          g(green),
          b(blue),
          a(alpha)
    {
    }

    Color Emissive(float intensity) const
    {
        Color color = *this;
        color.emission = intensity;
        return color;
    }
};

struct Vec2
{
    float x;
    float y;

    Vec2(float horizontal = 0, float vertical = 0)
        : x(horizontal),
          y(vertical)
    {
    }
};

struct ModelPose
{
    art::Point scale{1, 1, 1};
    double yaw = 0;
    std::string_view clip;
    double seconds = 0;
    float opacity = 1;
    double rotorAngle = 0;
    float ground = 0;
};

struct RenderStats
{
    uint64_t frame = 0;
    uint64_t gpuSampleFrame = 0;
    double gpuMs = 0;
    int viewportWidth = 0;
    int viewportHeight = 0;
    unsigned worldDraws = 0;
    unsigned uiDraws = 0;
    unsigned postDraws = 0;
    unsigned textureCapacityFlushes = 0;
    unsigned textEvictionFlushes = 0;
    unsigned vertexCapacityFlushes = 0;
    unsigned instancedDraws = 0;
    unsigned terrainInstances = 0;
    unsigned dynamicVertices = 0;
    unsigned instancedVertices = 0;
    unsigned streamBytes = 0;
    unsigned textHits = 0;
    unsigned textMisses = 0;
    unsigned imageHits = 0;
    unsigned imageMisses = 0;

    unsigned DrawCalls() const
    {
        return worldDraws + uiDraws + postDraws;
    }
};

// Painter-ordered drawing in a letterboxed 1440 x 900 logical canvas.
class Renderer
{
public:
    Renderer(int width, int height);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return m_Initialized;
    }

    void Resize(int width, int height);
    void BeginFrame(Color background);
    // Composite the world before drawing screen-space text and HUD.
    void BeginOverlay();
    void EndFrame();

    unsigned FrameDrawCalls() const
    {
        return m_Stats.DrawCalls();
    }

    const RenderStats& FrameStats() const
    {
        return m_Stats;
    }

    mesh::Source MeshCacheSource() const
    {
        return m_MeshCacheSource;
    }

    void SetDrawOffset(Vec2 offset)
    {
        m_DrawOffset = offset;
    }

    Vec2 DrawOffset() const
    {
        return m_DrawOffset;
    }

    PostProcessSettings& PostProcessing()
    {
        return m_PostSettings;
    }

    const PostProcessSettings& PostProcessing() const
    {
        return m_PostSettings;
    }

    void Polygon(const std::vector<Vec2>& vertices, Color color);
    void Polygon(std::initializer_list<Vec2> vertices, Color color);
    void Rect(float x, float y, float width, float height, Color color);
    void RoundedRect(float x, float y, float width, float height, float radius, Color color);
    void Line(Vec2 start, Vec2 end, float thickness, Color color);
    void Circle(float x, float y, float radius, Color color);
    void Ellipse(float x, float y, float rx, float ry, unsigned segments, Color color);
    void Ring(Vec2 center, float rx, float ry, float thickness, Color color);
    void TerrainTile(Vec2 center, unsigned flags);
    bool LoadModels(const std::filesystem::path& path, std::string& error);
    const art::Library& Models() const;
    bool DrawModel(const art::Model* model, Vec2 foot, const ModelPose& pose = {});
    bool DrawFittedModel(const std::string& key,
                         Vec2 foot,
                         art::Point size,
                         double yaw = 0,
                         float opacity = 1);
    void Text(float x,
              float y,
              const std::wstring& text,
              float pixels,
              Color color,
              int weight = 400,
              size_t visibleCharacters = std::wstring::npos);
    bool Image(const std::wstring& relativePath,
               float x,
               float y,
               float width,
               float height,
               Color tint = Color(),
               bool cover = false,
               bool mirror = false);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

private:
    static constexpr unsigned TextureSlots = 16;
    static constexpr unsigned MaximumBatchVertices = 196608;

    struct ModelFace
    {
        std::array<Vec2, 3> points;
        Color color;
    };

    void ProjectModel(const art::Model& model,
                      const ModelPose& pose,
                      std::vector<ModelFace>& faces);
    void SubmitModel(const std::vector<ModelFace>& faces, Vec2 foot, float opacity);

    struct Vertex
    {
        float x;
        float y;
        float u;
        float v;
        float r;
        float g;
        float b;
        float a;
        float emission;
        float slot;
    };

    struct TerrainInstance
    {
        float x;
        float y;
        float variant;
    };

    struct TextTexture
    {
        GLuint texture;
        int width;
        int height;
        std::vector<int> advances;
        uint64_t lastUsed = 0;
    };

    GLuint CompileProgram();
    void InitializeTerrain();
    void BeginGpuMeasurement();
    void Flush();
    void FlushTerrain();
    void CountDraw();
    void UseTexture(GLuint texture);
    void DrawPolygon(const Vec2* vertices, size_t count, Color color);
    void Triangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void TexturedRect(float x, float y, float width, float height, Color color, float uEnd = 1.0f);
    TextTexture CreateTextTexture(const std::wstring& text, int pixels, int weight);
    TextTexture CreateImageTexture(const std::wstring& relativePath);
    void ClearTextCache();
    void ClearImageCache();

    bool m_Initialized = false;
    int m_WindowWidth = 1;
    int m_WindowHeight = 1;
    int m_ViewportX = 0;
    int m_ViewportY = 0;
    int m_ViewportWidth = 1;
    int m_ViewportHeight = 1;
    GLuint m_Program = 0;
    GLuint m_VertexArray = 0;
    GLuint m_VertexBuffer = 0;
    std::array<GLuint, TextureSlots> m_BatchTextures{};
    unsigned m_TextureCount = 0;
    float m_TextureSlot = 0;
    GLuint m_TerrainVertexArray = 0;
    GLuint m_TerrainInstanceBuffer = 0;
    GLuint m_TerrainMeshBuffer = 0;
    GLuint m_TerrainMeshTexture = 0;
    GLint m_TerrainUniform = -1;
    std::array<GLuint, 8> m_GpuQueries{};
    std::array<uint64_t, 8> m_GpuQueryFrames{};
    size_t m_GpuRead = 0;
    size_t m_GpuPending = 0;
    bool m_GpuQueryActive = false;
    GLint m_LinearSceneUniform = -1;
    bool m_InOverlay = false;
    RenderStats m_Stats;
    Vec2 m_DrawOffset;
    bool m_SceneOffscreen = false;
    PostProcessSettings m_PostSettings;
    std::unique_ptr<PostProcess> m_PostProcess;
    std::vector<Vertex> m_Vertices;
    std::vector<TerrainInstance> m_TerrainInstances;
    art::Library m_Models;
    std::vector<art::Point> m_ModelPositions;
    std::vector<Vec2> m_ModelScreen;
    std::vector<Color> m_ModelMaterials;
    std::vector<std::pair<float, uint32_t>> m_ModelFaces;
    std::vector<ModelFace> m_AnimatedModel;
    std::map<std::tuple<const art::Model*, float, float, float, double>, std::vector<ModelFace>>
        m_StaticModels;
    std::unique_ptr<mesh::Catalog> m_Meshes;
    mesh::Source m_MeshCacheSource = mesh::Source::GeneratedInMemory;
    std::map<std::tuple<std::wstring, int, int>, TextTexture> m_TextCache;
    uint64_t m_TextUseCounter = 0;
    std::map<std::wstring, TextTexture> m_ImageCache;
    uintptr_t m_ImageDecoderToken = 0;
};
