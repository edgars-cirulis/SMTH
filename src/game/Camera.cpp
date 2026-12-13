#include "Camera.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

glm::vec3 Camera::forward() const
{
    return glm::normalize(glm::vec3{ std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw) });
}

glm::vec3 Camera::right() const
{
    return glm::normalize(glm::cross(forward(), glm::vec3{ 0.0f, 1.0f, 0.0f }));
}

glm::vec3 Camera::up() const
{
    const glm::vec3 r = right();
    const glm::vec3 f = forward();
    return glm::normalize(glm::cross(r, f));
}

float Camera::fovRadians() const
{
    return glm::radians(fovY);
}

glm::mat4 Camera::viewMatrix() const
{
    return glm::lookAt(pos, pos + forward(), glm::vec3{ 0.0f, 1.0f, 0.0f });
}

glm::mat4 Camera::projMatrix(float aspect) const
{
    // Vulkan clip-space depth is [0, 1], unlike the OpenGL [-1, 1]
    // convention used by glm::perspective(). Use GLM's explicit right-handed
    // zero-to-one projection so depth testing, reconstruction and frustum
    // extraction all agree. Keep the Y inversion for a positive-height
    // Vulkan viewport.
    glm::mat4 p = glm::perspectiveRH_ZO(glm::radians(fovY), aspect, 0.1f, 2000.0f);
    p[1][1] *= -1.0f;
    return p;
}

void Camera::updateFPS(const Input& in, float dt)
{
    yaw += static_cast<float>(in.mouseDx()) * mouseSens;
    pitch -= static_cast<float>(in.mouseDy()) * mouseSens;
    pitch = std::clamp(pitch, -1.55f, 1.55f);

    glm::vec3 f{ std::cos(pitch) * std::cos(yaw), 0.0f, std::cos(pitch) * std::sin(yaw) };
    f = glm::normalize(f);
    const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3{ 0.0f, 1.0f, 0.0f }));

    float speed = moveSpeed;
    if (in.keyDown(GLFW_KEY_LEFT_SHIFT))
        speed *= 4.0f;

    glm::vec3 movement{ 0.0f };
    if (in.keyDown(GLFW_KEY_W))
        movement += f;
    if (in.keyDown(GLFW_KEY_S))
        movement -= f;
    if (in.keyDown(GLFW_KEY_D))
        movement += r;
    if (in.keyDown(GLFW_KEY_A))
        movement -= r;

    const glm::vec3 upW{ 0.0f, 1.0f, 0.0f };
    if (in.keyDown(GLFW_KEY_UP) || in.keyDown(GLFW_KEY_SPACE))
        movement += upW;
    if (in.keyDown(GLFW_KEY_DOWN) || in.keyDown(GLFW_KEY_LEFT_CONTROL))
        movement -= upW;

    // Normalize combined input so diagonal and vertical movement are not faster.
    const float movementLength2 = glm::dot(movement, movement);
    if (movementLength2 > 1.0e-6f)
        pos += movement * (speed * dt / std::sqrt(movementLength2));

    if (in.scrollDy() != 0.0)
        pos += upW * static_cast<float>(in.scrollDy() * (speed * 0.25f));
}
