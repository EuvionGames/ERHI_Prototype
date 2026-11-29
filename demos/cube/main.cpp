#include "DemoApp.h"
#include "DemoMath.h"
#include "Textured.h"

#include <ERHI/CommandList.h>

#include <SDL3/SDL_main.h>

#include <cstdint>
#include <vector>

struct Vertex {
    float x, y, z;
    float u, v;
};

static void MakeCube(std::vector<Vertex>& v, std::vector<uint16_t>& idx) {
    const float p[6][4][3] = {
        {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}},
        {{1, -1, -1}, {-1, -1, -1}, {-1, 1, -1}, {1, 1, -1}},
        {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}},
        {{-1, -1, -1}, {-1, -1, 1}, {-1, 1, 1}, {-1, 1, -1}},
        {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}},
        {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}},
    };
    const float uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (int f = 0; f < 6; ++f) {
        const auto base = static_cast<uint16_t>(v.size());
        for (int c = 0; c < 4; ++c) v.push_back({p[f][c][0], p[f][c][1], p[f][c][2], uv[c][0], uv[c][1]});
        for (uint16_t i : {0, 1, 2, 0, 2, 3}) idx.push_back(static_cast<uint16_t>(base + i));
    }
}

int main(int, char**) {
    demo::DemoApp app;
    if (!app.Init({.title = "ERHI cube", .depthFormat = ERHI::Format::D24UnormS8Uint})) return 1;
    ERHI::Device& device = app.device;

    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    MakeCube(vertices, indices);
    ERHI::Buffer vb = device.CreateBuffer({vertices.size() * sizeof(Vertex), ERHI::Usage::Immutable,
                                           ERHI::BindFlags::Vertex, vertices.data(), "cube vertices"});
    ERHI::Buffer ib = device.CreateBuffer({indices.size() * sizeof(uint16_t), ERHI::Usage::Immutable,
                                           ERHI::BindFlags::Index, indices.data(), "cube indices"});

    constexpr uint32_t N = 64;
    std::vector<uint32_t> texels(N * N);
    for (uint32_t y = 0; y < N; ++y) {
        for (uint32_t x = 0; x < N; ++x) {
            const bool light = ((x / 8) + (y / 8)) % 2 == 0;
            texels[y * N + x] = light ? 0xFFC0D8E8u : 0xFF283C5Au;
        }
    }
    ERHI::Texture texture = device.CreateTexture({.format = ERHI::Format::RGBA8Unorm,
                                                  .width = N,
                                                  .height = N,
                                                  .mipLevels = 0,
                                                  .autoMips = true,
                                                  .name = "checker"});
    device.WriteTexture(texture, {}, texels.data());
    ERHI::Sampler sampler = device.CreateSampler({.maxAnisotropy = 8.0f, .name = "trilinear"});

    const ERHI::ShaderBundle& shader = erhi_shaders::Textured::bundle;
    ERHI::Signature signature = device.CreateSignature({.shader = &shader});
    ERHI::ShaderResourceBinding material = signature.CreateBinding("checker material");
    material.Set(erhi_shaders::Textured::slot::albedo, texture.DefaultView());
    material.Set(erhi_shaders::Textured::slot::albedoSampler, sampler);

    ERHI::Pipeline pipeline;
    ERHI::GraphicsPipelineDesc pd;
    pd.shader = &shader;
    pd.signature = &signature;
    pd.renderPass = &app.swapchain.GetRenderPass();
    pd.buffers = {{sizeof(Vertex)}};
    pd.attributes = {{0, ERHI::Format::RGB32Float, 0, 0}, {1, ERHI::Format::RG32Float, 12, 0}};
    pd.raster.cull = ERHI::CullMode::Back;
    pd.depth = {true, true, ERHI::CompareOp::Less};
    pd.name = "textured cube";
    device.CreatePipeline(pd, [&](ERHI::Pipeline p) { pipeline = std::move(p); });
    if (!vb || !ib || !texture || !sampler || !pipeline) return 1;

    constexpr int kGrid = 4;
    constexpr float kSpacing = 2.6f;
    float t = 0;
    app.Run([&](float dt) {
        t += dt;
        device.BeginFrame();
        if (app.swapchain.AcquireNext()) {
            const ERHI::Extent2D e = app.swapchain.Extent();
            const dmath::Mat4 viewProj = dmath::Perspective(1.0f, float(e.width) / float(e.height), 0.1f, 100.0f) *
                                         dmath::LookAt({0, 12, 24}, {0, 0, 0}, {0, 1, 0});

            ERHI::CommandList list = device.BeginList();
            list.BeginRenderPass(app.swapchain.GetRenderPass(), app.swapchain.CurrentFramebuffer(),
                                 {ERHI::ClearValue{{0.1f, 0.12f, 0.16f, 1.0f}}, ERHI::ClearValue{{}, 1.0f, 0}});
            list.SetViewport({0, 0, float(e.width), float(e.height)});
            const ERHI::VertexBufferBinding vbs[] = {{&vb}};
            for (int i = 0; i < kGrid * kGrid; ++i) {
                const float x = (float(i % kGrid) - (kGrid - 1) * 0.5f) * kSpacing;
                const float z = (float(i / kGrid) - (kGrid - 1) * 0.5f) * kSpacing;
                const float phase = float(i) * 0.37f;
                const dmath::Mat4 mvp = viewProj * dmath::Translate({x, 0, z}) * dmath::RotateY(t + phase) *
                                        dmath::RotateX(t * 0.6f + phase);
                list.Draw(ERHI::DrawItem{.pipeline = &pipeline,
                                         .binding = &material,
                                         .vertexBuffers = vbs,
                                         .indexBuffer = &ib,
                                         .constants = &mvp,
                                         .constantsSize = sizeof mvp,
                                         .drawIndexed = {static_cast<uint32_t>(indices.size())}});
            }
            list.EndRenderPass();
            device.Submit(std::move(list));
            app.swapchain.Present();
        }
        device.EndFrame();
    });
    return 0;
}
