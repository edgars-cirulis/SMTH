#include "Session.hpp"

#include "engine/render/Atmosphere.hpp"
#include "engine/render/AvatarModel.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kExposure = 0.88f;
constexpr float kHeldSway = 0.10f;
constexpr double kThirdPersonDistance = 3.6;
constexpr double kThirdPersonLift = 0.25;
constexpr double kCameraStep = 0.05;
constexpr double kCameraClearance = 0.22;
constexpr double kCameraMargin = 0.12;
constexpr float kHandView = 70.0f;

using Engine::Render::AvatarInstance;
using Engine::Render::AvatarPart;
using Engine::Render::softForm;

struct ArmorPiece {
    AvatarPart part;
    float grow;
    float from;
    float to;
};
}

void appendArmor(std::vector<AvatarInstance>& out, const Engine::Render::AvatarBuild& body, const Inventory& inventory)
{
    using enum AvatarPart;
    static const std::array<std::vector<ArmorPiece>, kArmorSlots> pieces{ {
        { { Head, 0.55f, 0.42f, 1.0f } },
        { { Torso, 0.45f, 0.0f, 1.0f }, { LeftUpperArm, 0.40f, 0.35f, 1.0f }, { RightUpperArm, 0.40f, 0.35f, 1.0f } },
        { { Pelvis, 0.40f, 0.0f, 1.0f },
          { LeftThigh, 0.32f, 0.0f, 1.0f },
          { RightThigh, 0.32f, 0.0f, 1.0f },
          { LeftShin, 0.28f, 0.45f, 1.0f },
          { RightShin, 0.28f, 0.45f, 1.0f } },
        { { LeftFoot, 0.35f, 0.0f, 1.0f },
          { RightFoot, 0.35f, 0.0f, 1.0f },
          { LeftShin, 0.42f, 0.0f, 0.4f },
          { RightShin, 0.42f, 0.0f, 0.4f } },
    } };
    for (std::size_t slot = 0; slot < kArmorSlots; ++slot) {
        const ItemStack& worn = inventory.armor[slot];
        if (worn.empty())
            continue;
        std::array<Engine::Voxel::BlockTile, 6> tiles;
        tiles.fill(itemDefinition(worn.id).surface);
        for (const ArmorPiece& piece : pieces[slot]) {
            AvatarInstance plate = body.parts[static_cast<std::size_t>(piece.part)];
            const glm::quat turn(plate.rotation.w, plate.rotation.x, plate.rotation.y, plate.rotation.z);
            const glm::vec3 corner(-piece.grow, plate.size.y * piece.from - piece.grow, -piece.grow);
            plate.size = { plate.size.x + 2.0f * piece.grow, plate.size.y * (piece.to - piece.from) + 2.0f * piece.grow,
                           plate.size.z + 2.0f * piece.grow };
            plate.position += turn * (corner * plate.scale);
            plate.tilesLow = packTiles(tiles, 0);
            plate.tilesHigh = packTiles(tiles, 4);
            plate.tint = 0;
            plate.form = softForm(plate.size, 0.20f, 1.4f);
            out.push_back(plate);
        }
    }
}

Pose Session::cameraPose(const Pose& eye, const Comfort& comfort) const
{
    Pose view = eye;
    if (cameraMode == CameraMode::FirstPerson) {
        const glm::vec2 offset = comfort.viewBobbing * stride.viewOffset();
        view.position += glm::dvec3(eye.right() * offset.x + glm::vec3(0.0f, offset.y, 0.0f));
        view.position.y -= 0.11 * comfort.viewBobbing * 2.0 * landingDip * landingDip;
        const float jolt = shake * shake;
        view.pitch += 0.030f * jolt * std::sin(shake * 23.0f);
        view.yaw += 0.018f * jolt * std::sin(shake * 31.0f);
        if (dead())
            view.position.y -= 1.1;
        return view;
    }
    const bool front = cameraMode == CameraMode::ThirdPersonFront;
    if (front) {
        view.yaw = eye.yaw + std::numbers::pi_v<float>;
        view.pitch = -eye.pitch;
    }
    const glm::dvec3 away = glm::dvec3(front ? eye.forward() : -eye.forward());
    const glm::dvec3 wanted = glm::normalize(away + glm::dvec3(0.0, kThirdPersonLift / kThirdPersonDistance, 0.0));
    const auto blocked = [](Engine::Voxel::BlockView& blocks, const glm::dvec3& at) {
        for (int corner = 0; corner < 8; ++corner) {
            const glm::dvec3 probe =
                at + glm::dvec3(corner & 1 ? kCameraClearance : -kCameraClearance, corner & 2 ? kCameraClearance : -kCameraClearance,
                                corner & 4 ? kCameraClearance : -kCameraClearance);
            const Engine::Voxel::BlockId id = blocks.get(static_cast<int>(std::floor(probe.x)), static_cast<int>(std::floor(probe.y)),
                                                         static_cast<int>(std::floor(probe.z)));
            if (Engine::Voxel::blockDefinition(id).solid)
                return true;
        }
        return false;
    };
    const double distance = world.read([&](Engine::Voxel::BlockView& blocks) {
        double clear = 0.0;
        while (clear + kCameraStep <= kThirdPersonDistance && !blocked(blocks, eye.position + wanted * (clear + kCameraStep)))
            clear += kCameraStep;
        return clear;
    });
    view.position = eye.position + wanted * std::max(distance - kCameraMargin, 0.0);
    return view;
}

Engine::Render::RenderScene Session::scene(float aspect, float timeSeconds, const Comfort& comfort)
{
    using namespace Engine::Voxel;
    const float blend = accumulator / Player::kTickSeconds;
    const Pose eye = player.poseAt(blend);
    const glm::dvec3 feet = player.feetAt(blend);
    const Pose pose = cameraPose(eye, comfort);

    Engine::Render::RenderScene scene;
    scene.originChunk = { floorDiv(static_cast<int>(std::floor(pose.position.x)), ChunkSize), 0,
                          floorDiv(static_cast<int>(std::floor(pose.position.z)), ChunkSize) };
    const glm::dvec3 origin = glm::dvec3(scene.originChunk.x, 0, scene.originChunk.z) * static_cast<double>(ChunkSize);
    const float fov = comfort.fieldOfView * fovScale;
    scene.camera = { .view = pose.viewMatrix(origin),
                     .proj = projectionMatrix(aspect, fov),
                     .position = glm::vec3(pose.position - origin),
                     .forward = pose.forward(),
                     .right = pose.right(),
                     .up = pose.up(),
                     .fovRadians = glm::radians(fov),
                     .aspect = aspect,
                     .nearPlane = kNearPlane,
                     .farPlane = kFarPlane };

    Engine::Render::SkyState sky = Engine::Render::skyAtHour(timeOfDayHours);
    const Engine::Render::WeatherState& state = weather.state();
    Engine::Render::applyHaze(sky, airTemperature, airHumidity);
    Engine::Render::applyWeather(sky, state.overcast, state.precipitation());
    Engine::Render::applyThunder(sky, state.thunder);
    Engine::Render::applyLightning(sky, state.flash * comfort.lightningFlash);
    scene.weather = state;
    scene.sun = sky.light;
    scene.atmosphere = sky.atmosphere;
    scene.atmosphere.cameraSky = cameraSky;
    scene.atmosphere.underwater = submerged ? 1.0f : 0.0f;
    scene.exposure = kExposure * (1.0f + 0.10f * state.overcast);
    scene.timeSeconds = timeSeconds;
    scene.debugView = debugView;
    scene.caveCulling = caveCulling;
    if (target)
        scene.target = Engine::Render::TargetBoxes{ target->block,
                                                    world.blockBoxes(target->block.x, target->block.y, target->block.z, BoxKind::Selection),
                                                    breaking > 0.0f ? std::max(0.02f, breaking) : 0.0f };

    const Creatures::LightQuery light = [this](const glm::dvec3& position) { return lightAt(position); };
    const bool firstPerson = cameraMode == CameraMode::FirstPerson;
    const Engine::Render::AvatarBuild body =
        Engine::Render::buildAvatar(avatar.pose(), glm::vec3(feet - origin), avatarLight.sky, avatarLight.block);
    if (!dead())
        scene.avatar = Engine::Render::AvatarDraw{ .parts = body.parts, .inScene = !firstPerson };
    creatures.append(scene.figures, origin, pose.position, pose.forward(), blend, timeSeconds, light);
    drops.append(scene.props, origin, pose.position, blend, light);
    debris.append(scene.props, origin);

    lastView = scene.camera.proj * scene.camera.view;
    lastOrigin = origin;
    rift.append(scene.props, origin, timeSeconds);
    const HandMotion motion{ .style = swingStyle,
                             .swing = avatar.swingProgress(),
                             .charge = fighter.chargeShare(),
                             .guard = guardAmount,
                             .sprint = sprintAmount,
                             .landing = landingDip,
                             .stride = kHeldSway * comfort.viewBobbing * stride.viewOffset(),
                             .lag = handLag,
                             .eating = usingItem == Items::RecallCrystal ? 0.0f : usingShare(),
                             .drawing = drawing,
                             .seconds = timeSeconds,
                             .spread = std::tan(0.5f * glm::radians(comfort.fieldOfView)) / std::tan(0.5f * glm::radians(kHandView)) };
    if (dead())
        return scene;
    scene.heldLamp = heldItem.lamp(pose, origin, motion);
    if (firstPerson) {
        heldItem.append(scene.props, pose, origin, motion, avatarLight);
    } else {
        appendArmor(scene.figures, body, inventory);
        heldItem.appendShield(scene.figures, body.parts[static_cast<std::size_t>(AvatarPart::LeftForearm)], avatarLight);
        heldItem.appendInHand(scene.figures, body.parts[static_cast<std::size_t>(AvatarPart::RightHand)], avatarLight);
        if (scene.heldLamp)
            scene.heldLamp->carriedScale = 0.0f;
    }
    return scene;
}
}
