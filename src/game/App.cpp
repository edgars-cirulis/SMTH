#include "App.hpp"
#include "../engine/render/RenderScene.hpp"

#include <algorithm>
#include <chrono>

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
        float frameDt = std::chrono::duration<float>(t1 - t0).count();
        t0 = t1;
        frameDt = std::min(frameDt, 0.25f);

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

    // Voxel chunk vertices are already in world space; shader transform slot 0
    // is kept as identity for the common mesh/depth/shadow pipeline layouts.
    scene.transforms.push_back(glm::mat4(1.0f));

    renderer.drawFrame(vk, scene);
}
