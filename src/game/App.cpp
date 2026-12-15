#include "App.hpp"
#include "../engine/render/FrameTimingPolicy.hpp"
#include "../engine/render/RenderScene.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>

void App::run()
{
    vk.initWindow(1280, 720, "CSOS — Voxel Engine");
    input.attach(vk.window());
    vk.initVulkan();

    renderer.init(vk);

    // Spawn above the generated starter overworld and look toward its center.
    // Spawn a few blocks above the average meadow surface, looking into the
    // starter valley instead of hovering high above the terrain.
    simCamera.setPosition({ 0.0f, 11.0f, 40.0f });
    // Aim toward the handcrafted crypt from a few blocks above the meadow.
    simCamera.setYawPitch(-0.65f, -0.08f);
    renderCamera = simCamera;
    prevCam = simCamera.state();
    currCam = prevCam;

    constexpr float kFixedDt = 1.0f / 128.0f;
    constexpr int kMaxSimStepsPerFrame = 8;
    float accumulator = 0.0f;

    double pendingMouseDx = 0.0;
    double pendingMouseDy = 0.0;
    double pendingScrollDy = 0.0;

    auto t0 = std::chrono::steady_clock::now();
    while (!vk.shouldClose()) {
        vk.pollEvents();

        auto t1 = std::chrono::steady_clock::now();
        const float measuredFrameDt = std::max(std::chrono::duration<float>(t1 - t0).count(), 0.0f);
        t0 = t1;
        // Diagnostics must retain real hitch duration. Only the simulation delta
        // is clamped so a long stall cannot create an unbounded catch-up backlog.
        recordFrameTime(measuredFrameDt);
        const float frameDt = std::min(measuredFrameDt, 0.25f);

        input.update();
        pendingMouseDx += input.mouseDx();
        pendingMouseDy += input.mouseDy();
        pendingScrollDy += input.scrollDy();

        // Never allow a slow frame to leave an unbounded simulation backlog.
        // Catch up by at most eight fixed ticks; excess wall time is deliberately
        // dropped rather than causing the simulation to spiral further behind.
        const float maxCatchUpTime = kFixedDt * static_cast<float>(kMaxSimStepsPerFrame);
        accumulator = std::min(accumulator + frameDt, maxCatchUpTime);
        const int steps = static_cast<int>(accumulator / kFixedDt);

        if (steps > 0) {
            for (int i = 0; i < steps; ++i) {
                if (i == 0) {
                    input.setMouseDelta(pendingMouseDx, pendingMouseDy);
                    input.setScrollDelta(pendingScrollDy);
                    pendingMouseDx = 0.0;
                    pendingMouseDy = 0.0;
                    pendingScrollDy = 0.0;
                } else {
                    input.setMouseDelta(0.0, 0.0);
                    input.setScrollDelta(0.0);
                }

                prevCam = currCam;
                simulateFixed(kFixedDt);
                currCam = simCamera.state();

                accumulator -= kFixedDt;
            }
        }

        input.setMouseDelta(0.0, 0.0);
        input.setScrollDelta(0.0);
        input.endFrame();

        const float alpha = std::clamp(accumulator / kFixedDt, 0.0f, 1.0f);
        render(alpha);
    }

    vk.deviceWaitIdle();
    renderer.shutdown(vk);
    vk.shutdown();
}

void App::recordFrameTime(float frameDt)
{
    const float sampleMs = std::max(frameDt * 1000.0f, 0.001f);
    debugFrameData.frameTimeMs = sampleMs;

    // FPS and the displayed frame time describe the same frame interval.
    // Previously FPS used a slow EMA while FRAME showed the raw interval,
    // which made the two diagnostic values disagree during motion and hitches.
    debugFrameData.fps = Engine::Render::fpsFromFrameTimeMs(sampleMs);

    auto& history = debugFrameData.frameTimeHistoryMs;
    history[debugFrameData.historyWriteIndex] = sampleMs;
    debugFrameData.historyWriteIndex = (debugFrameData.historyWriteIndex + 1u) % static_cast<std::uint32_t>(history.size());
    debugFrameData.historyCount = std::min(debugFrameData.historyCount + 1u, static_cast<std::uint32_t>(history.size()));

    auto ordered = history;
    const auto orderedEnd = ordered.begin() + static_cast<std::ptrdiff_t>(debugFrameData.historyCount);
    std::sort(ordered.begin(), orderedEnd);
    if (debugFrameData.historyCount > 0) {
        const std::size_t p95Index = static_cast<std::size_t>(std::ceil(0.95 * static_cast<double>(debugFrameData.historyCount))) - 1u;
        debugFrameData.p95FrameTimeMs = ordered[std::min(p95Index, static_cast<std::size_t>(debugFrameData.historyCount - 1u))];
    }
}

void App::simulateFixed(float dt)
{
    simCamera.updateFPS(input, dt);
}

void App::render(float alpha)
{
    if (vk.swapchainRebuildRequested()) {
        vk.recreateSwapchain();
    }

    renderCamera.setState(Camera::lerp(prevCam, currCam, alpha));

    // F3 toggles the in-game performance/world diagnostics overlay.
    const bool overlayKeyDown = input.keyDown(GLFW_KEY_F3);
    if (overlayKeyDown && !debugOverlayKeyWasDown)
        showDebugOverlay = !showDebugOverlay;
    debugOverlayKeyWasDown = overlayKeyDown;

    // F8 cycles renderer diagnostics without changing the scene or build config.
    // 0=normal, 1=cascade index, 2=raw sun-shadow visibility, 3=GTAO visibility.
    const bool debugKeyDown = input.keyDown(GLFW_KEY_F8);
    if (debugKeyDown && !debugKeyWasDown)
        shadowDebugMode = (shadowDebugMode + 1u) % 4u;
    debugKeyWasDown = debugKeyDown;

    VkExtent2D ext = vk.swapchainExtent();
    const float aspect = (ext.height > 0) ? ((float)ext.width / (float)ext.height) : 1.0f;

    RenderScene scene{};
    scene.camera.view = renderCamera.viewMatrix();
    scene.camera.proj = renderCamera.projMatrix(aspect);
    scene.camera.position = renderCamera.position();
    scene.camera.forward = renderCamera.forward();
    scene.camera.right = renderCamera.right();
    scene.camera.up = renderCamera.up();
    scene.camera.fovRadians = renderCamera.fovRadians();
    scene.camera.aspect = aspect;
    scene.camera.nearPlane = 0.1f;
    scene.camera.farPlane = 2000.0f;

    scene.sun.direction = glm::normalize(glm::vec3(0.35f, 0.85f, 0.15f));
    scene.sun.intensity = 2.6f;
    scene.sun.color = glm::vec3(1.0f, 0.94f, 0.84f);

    scene.exposure = 0.88f;
    scene.timeSeconds = (float)glfwGetTime();
    scene.shadowDebugMode = shadowDebugMode;
    scene.debugOverlay = debugFrameData;
    scene.debugOverlay.visible = showDebugOverlay;

    // Voxel chunk vertices are already in world space; shader transform slot 0
    // is kept as identity for the common mesh/depth/shadow pipeline layouts.
    scene.transforms.push_back(glm::mat4(1.0f));

    renderer.drawFrame(vk, scene);
}
