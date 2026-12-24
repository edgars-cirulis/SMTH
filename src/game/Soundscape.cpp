#include "Soundscape.hpp"

#include "BlockSounds.hpp"
#include "engine/voxel/BlockShapes.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
using namespace Engine::Voxel;
using Engine::Audio::Cue;
using Engine::Audio::Loop;
using Engine::Audio::SoundMaterial;

constexpr float kSenseInterval = 0.20f;
constexpr float kRoomSeconds = 0.35f;
constexpr float kSoundSpeed = 343.0f;
constexpr std::size_t kSoundsPerEdit = 3;
constexpr double kHearingDistance = 48.0;
constexpr double kFootReach = 0.28;
constexpr float kWetEnough = 0.45f;
constexpr float kSnowyEnough = 0.35f;

glm::dvec3 centreOf(Int3 cell)
{
    return glm::dvec3(cell.x, cell.y, cell.z) + 0.5;
}

bool isEmpty(BlockId id) noexcept
{
    return id == Air || isWater(id);
}

bool isOpen(const BlockDefinition& block) noexcept
{
    return block.shape == BlockShape::Door ? (block.state & 8u) != 0 : (block.state & 4u) != 0;
}

bool opensAndCloses(const BlockDefinition& block) noexcept
{
    return block.shape == BlockShape::Door || block.shape == BlockShape::Gate || block.shape == BlockShape::Trapdoor;
}
}

BlockId groundUnder(BlockView& blocks, const glm::dvec3& feet)
{
    constexpr std::array<glm::dvec2, 5> offsets{
        { { 0.0, 0.0 }, { kFootReach, kFootReach }, { -kFootReach, kFootReach }, { kFootReach, -kFootReach }, { -kFootReach, -kFootReach } }
    };
    const int level = static_cast<int>(std::floor(feet.y - 0.02));
    for (const int y : { level, level - 1 }) {
        for (const glm::dvec2& offset : offsets) {
            const BlockId id =
                blocks.get(static_cast<int>(std::floor(feet.x + offset.x)), y, static_cast<int>(std::floor(feet.z + offset.y)));
            if (!shapeBoxes(id, BoxKind::Collision).empty())
                return id;
        }
    }
    return Air;
}

Soundscape::Soundscape(const Engine::Audio::SoundBank& bank, Engine::Audio::Mixer& mixer, SoundLevels levels)
    : bank(bank), mixer(mixer), levels(levels)
{}

float Soundscape::random() noexcept
{
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return static_cast<float>(state >> 8u) / 16777216.0f;
}

void Soundscape::play(std::span<const Engine::Audio::Clip> clips, const glm::dvec3& at, float gain, float pitch)
{
    if (clips.empty() || gain <= 0.0f || glm::distance(at, ears) > kHearingDistance)
        return;
    std::size_t pick = std::min(static_cast<std::size_t>(random() * static_cast<float>(clips.size())), clips.size() - 1);
    if (&clips[pick] == lastClip)
        pick = (pick + 1) % clips.size();
    lastClip = &clips[pick];
    mixer.play({ .clip = lastClip,
                 .at = { at.x, at.y, at.z },
                 .gain = gain * (0.88f + 0.24f * random()),
                 .pitch = pitch * (0.94f + 0.12f * random()) });
}

void Soundscape::blocksChanged(std::span<const BlockChange> changes)
{
    std::array<BlockId, kSoundsPerEdit> heard{};
    std::size_t count = 0;
    for (const BlockChange& change : changes) {
        if (count == kSoundsPerEdit)
            return;
        const bool emptied = isEmpty(change.after);
        const BlockId id = emptied ? change.before : change.after;
        const BlockDefinition& block = blockDefinition(id);
        if (isEmpty(id) || std::find(heard.begin(), heard.begin() + static_cast<std::ptrdiff_t>(count), block.item) !=
                               heard.begin() + static_cast<std::ptrdiff_t>(count))
            continue;
        heard[count++] = block.item;

        const glm::dvec3 at = centreOf(change.cell);
        const SoundMaterial material = soundMaterialOf(id);
        const float light = block.plant || block.shape == BlockShape::Torch || block.shape == BlockShape::Carpet ? 0.5f : 1.0f;
        if (!emptied && opensAndCloses(block) && blockDefinition(change.before).item == block.item)
            play(bank.cue(isOpen(block) ? Cue::DoorOpen : Cue::DoorClose), at, 0.8f,
                 block.shape == BlockShape::Door ? 1.0f : (block.shape == BlockShape::Gate ? 1.22f : 1.12f));
        else if (emptied)
            play(bank.breaks(material), at, 0.95f * light, light < 1.0f ? 1.2f : 1.0f);
        else
            play(bank.places(material), at, 0.90f * light, light < 1.0f ? 1.2f : 1.0f);
    }
}

void Soundscape::chip(BlockId id, const glm::dvec3& at)
{
    play(bank.steps(soundMaterialOf(id)), at, 0.75f, 0.82f);
}

void Soundscape::blocksLanded(std::span<const BlockChange> landings)
{
    for (std::size_t i = 0; i < std::min(landings.size(), kSoundsPerEdit); ++i)
        play(bank.places(soundMaterialOf(landings[i].after)), centreOf(landings[i].cell), 0.7f, 0.92f);
}

void Soundscape::playGroundStep(const MovementEvent& event,
                                const Hearing& hearing,
                                const Engine::Render::WeatherState& weather,
                                ChunkManager& world)
{
    struct Ground {
        BlockId floor = Air;
        BlockId inside = Air;
    };
    const glm::dvec3& feet = hearing.feet;
    const int x = static_cast<int>(std::floor(feet.x));
    const int y = static_cast<int>(std::floor(feet.y + 0.1));
    const int z = static_cast<int>(std::floor(feet.z));
    const Ground ground = world.read([&](BlockView& blocks) { return Ground{ groundUnder(blocks, feet), blocks.get(x, y, z) }; });
    if (ground.floor == Air)
        return;

    SoundMaterial material = soundMaterialOf(ground.floor);
    const std::uint8_t light = world.getLight(x, y, z);
    const bool underSky = light != kUnknownLight && skyLightOf(light) == MaxLight;
    if (underSky && weather.snowCover > kSnowyEnough && material != SoundMaterial::Glass)
        material = SoundMaterial::Snow;

    const float quiet = hearing.sneaking ? 0.35f : 1.0f;
    const float strength = quiet * (0.35f + 0.65f * event.strength);
    if (event.kind == Movement::Land) {
        play(bank.places(material), feet, 0.80f * strength, 0.88f);
        play(bank.steps(material), feet, 0.60f * strength, 0.95f);
        return;
    }
    play(bank.steps(material), feet, 0.85f * strength);
    if (isPlant(ground.inside))
        play(bank.steps(SoundMaterial::Leaves), feet, 0.35f * strength, 1.1f);
    if (underSky && weather.wetness > kWetEnough && material != SoundMaterial::Snow)
        play(bank.cue(Cue::SplashSmall), feet, 0.16f * strength * weather.wetness, 1.35f);
}

void Soundscape::moved(std::span<const MovementEvent> events,
                       const Hearing& hearing,
                       const Engine::Render::WeatherState& weather,
                       ChunkManager& world)
{
    for (const MovementEvent& event : events) {
        switch (event.kind) {
            case Movement::Step:
            case Movement::Jump:
            case Movement::Land:
                playGroundStep(event, hearing, weather, world);
                break;
            case Movement::Climb:
                play(bank.steps(SoundMaterial::Wood), hearing.feet + glm::dvec3(0.0, 1.0, 0.0), 0.5f * event.strength, 1.15f);
                break;
            case Movement::Wade:
                play(bank.cue(Cue::SwimStroke), hearing.feet, 0.75f * event.strength, 1.25f);
                break;
            case Movement::Swim:
                play(bank.cue(Cue::SwimStroke), hearing.feet, 0.90f * event.strength);
                break;
            case Movement::EnterWater:
            case Movement::LeaveWater:
                if (event.strength > 0.4f)
                    play(bank.cue(Cue::SplashBig), hearing.feet, 0.35f + 0.65f * event.strength);
                else
                    play(bank.cue(Cue::SplashSmall), hearing.feet, 0.25f + 1.2f * event.strength);
                break;
        }
    }
}

void Soundscape::queueThunder(const Engine::Render::Strike& strike)
{
    const float distance = strike.distance;
    const float arrival = distance / kSoundSpeed - strike.age;
    const double towardsX = strike.x - ears.x;
    const double towardsZ = strike.z - ears.z;
    const auto add = [&](Cue cue, float gain, float cutoff, double turn, float later) {
        const std::span<const Engine::Audio::Clip> clips = bank.cue(cue);
        const double turnedX = std::cos(turn) * towardsX - std::sin(turn) * towardsZ;
        const double turnedZ = std::sin(turn) * towardsX + std::cos(turn) * towardsZ;
        thunder.push_back(
            { .delay = arrival + later,
              .sound = {
                  .clip = &clips[std::min(static_cast<std::size_t>(random() * static_cast<float>(clips.size())), clips.size() - 1)],
                  .at = { ears.x + turnedX, static_cast<double>(strike.groundY) + 0.35 * static_cast<double>(distance), ears.z + turnedZ },
                  .gain = gain * levels.weather,
                  .pitch = 0.88f + 0.22f * random(),
                  .fullVolumeWithin = 2.0f * distance + 400.0f,
                  .cutoffHertz = cutoff } });
    };
    const float close = std::clamp((620.0f - distance) / 480.0f, 0.0f, 1.0f);
    const float remote = std::clamp((distance - 420.0f) / 700.0f, 0.0f, 1.0f);
    if (close > 0.02f)
        add(Cue::ThunderCrack, 0.35f + 1.05f * close, 1400.0f + 15000.0f * close * close, 0.0, 0.0f);
    const float roll = (0.95f - 0.45f * remote) * (0.85f + 0.30f * random());
    add(Cue::ThunderRoll, 0.75f * roll, 1500.0f - 900.0f * remote, 0.55 + 0.5 * static_cast<double>(random()), 0.02f + 0.18f * random());
    add(Cue::ThunderRoll, 0.60f * roll, 1200.0f - 750.0f * remote, -0.55 - 0.6 * static_cast<double>(random()), 0.25f + 0.80f * random());
    add(Cue::ThunderRumble, 0.45f + 0.30f * remote, 900.0f, 1.8 * (static_cast<double>(random()) - 0.5),
        0.6f + 1.6f * random() * (1.0f - 0.7f * remote));
}

void Soundscape::listenForThunder(float seconds, const Hearing& hearing, const Engine::Render::WeatherState& weather)
{
    for (std::size_t slot = 0; slot < weather.strikes.size(); ++slot) {
        const Engine::Render::Strike& strike = weather.strikes[slot];
        if (!strike.active || strike.seed == heardStrikes[slot])
            continue;
        heardStrikes[slot] = strike.seed;
        queueThunder(strike);
    }
    for (Thunderclap& clap : thunder) {
        clap.delay -= seconds;
        if (clap.delay > 0.0f)
            continue;
        const float shelter = hearing.submerged ? 0.3f : std::max(std::sqrt(around.openSky), 0.65f * around.weatherThroughRoof());
        clap.sound.gain *= std::max(shelter, 0.10f);
        clap.sound.cutoffHertz = std::min(clap.sound.cutoffHertz, 260.0f + 19000.0f * shelter * shelter);
        mixer.play(clap.sound);
    }
    std::erase_if(thunder, [](const Thunderclap& clap) { return clap.delay <= 0.0f; });
}

void Soundscape::setWeatherLoops(const Hearing& hearing, const Engine::Render::WeatherState& weather)
{
    const float open = std::sqrt(std::clamp(around.openSky, 0.0f, 1.0f));
    const float roof = (1.0f - open) * around.weatherThroughRoof();
    const float rain = weather.rain > 0.02f ? std::pow(weather.rain, 0.7f) : 0.0f;
    const float brightness = 700.0f + 18000.0f * open * open;
    mixer.setLoop({ .loop = Loop::Rain, .gain = levels.weather * 0.52f * rain * std::max(open, 0.25f * roof), .cutoffHertz = brightness });
    mixer.setLoop({ .loop = Loop::RoofRain, .gain = levels.weather * 0.50f * rain * roof });

    const float speed = weather.wind.strength();
    const float altitude = std::clamp((static_cast<float>(hearing.ears.position.y) - 100.0f) / 90.0f, 0.0f, 1.0f);
    const float blow =
        0.03f * std::min(speed * 4.0f, 1.0f) + 0.62f * std::pow(speed, 1.8f) + 0.22f * altitude * std::min(speed * 3.0f, 1.0f);
    mixer.setLoop({ .loop = Loop::Wind,
                    .gain = levels.weather * std::min(blow, 1.1f) * std::max(open, 0.22f * roof),
                    .cutoffHertz = brightness,
                    .pitch = 0.82f + 0.36f * std::min(speed, 1.2f) });
    mixer.setLoop({ .loop = Loop::Underwater, .gain = hearing.submerged ? 0.55f : 0.0f });
}

void Soundscape::update(float seconds, const Hearing& hearing, const Engine::Render::WeatherState& weather, ChunkManager& world)
{
    ears = hearing.ears.position;
    sinceSensed += seconds;
    if (sinceSensed >= kSenseInterval) {
        const bool first = sinceSensed > 1.0e8f;
        sinceSensed = 0.0f;
        sensed = world.read([&](BlockView& blocks) { return senseRoom(blocks, hearing.ears.position); });
        if (first)
            around = sensed;
    }
    around = blend(around, sensed, 1.0f - std::exp(-seconds / kRoomSeconds));

    const glm::vec3 forward = hearing.ears.forward();
    const glm::vec3 right = hearing.ears.right();
    mixer.listen({ .at = { ears.x, ears.y, ears.z },
                   .forward = { forward.x, forward.y, forward.z },
                   .right = { right.x, right.y, right.z },
                   .echo = around.echo(),
                   .echoSeconds = around.echoSeconds(),
                   .submerged = hearing.submerged,
                   .volume = muted ? 0.0f : levels.all });
    setWeatherLoops(hearing, weather);
    listenForThunder(seconds, hearing, weather);
}
}
