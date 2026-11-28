#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace footfall {

// What the foot lands on. Unknown keeps the game's own step sound.
enum class Surface : std::uint8_t {
    Unknown,
    Grass,
    Dirt,
    Gravel,
    Sand,
    Snow,
    Stone,
    Wood,
    Metal,
    Glass,
    Wool,
    Leaves,
    Mud,
    Count,
};
inline constexpr std::size_t SurfaceCount = static_cast<std::size_t>(Surface::Count);

enum class Gait : std::uint8_t { Sneak, Walk, Sprint, Jump, Land };

enum class Armor : std::uint8_t { None, Leather, Turtle, Gold, Chain, Iron, Diamond, Netherite };

enum class BodyPlan : std::uint8_t { Biped, Quadruped, Arthropod };

struct Settings {
    float masterVolume = 1.0f;
    // Use the recordings from the bundled FootfallSounds pack instead of reshaped vanilla sounds.
    bool recordedSounds = false;
    bool players = true;
    bool mobs = true;
    bool armorLayer = true;
    bool wetLayer = true;
    bool mobSurfaceLayer = true;
    bool quadrupeds = true;
    float sneakVolume = 0.45f;
    float sprintVolume = 1.3f;
    float landVolume = 1.6f;
    std::array<float, SurfaceCount> surfaceVolume = [] {
        std::array<float, SurfaceCount> volumes{};
        volumes.fill(1.0f);
        return volumes;
    }();
};

struct StepInput {
    Surface surface = Surface::Unknown;
    Gait gait = Gait::Walk;
    Armor armor = Armor::None;
    BodyPlan body = BodyPlan::Biped;
    bool player = true;
    bool baby = false;
    bool wet = false;
    bool leftFoot = false;
    // Scales the whole step, for example by how far a landing fell.
    float intensity = 1.0f;
};

struct Layer {
    char const* sound;
    float volume;
    float pitch;
    int delayTicks;
};

struct StepPlan {
    // False keeps the vanilla step sound and only adds the layers on top.
    bool replaceVanilla = false;
    // Index into layers of the sound that replaces the vanilla step, if any.
    std::optional<std::size_t> baseLayer;
    std::vector<Layer> layers;
};

// Small deterministic generator so the same seed always produces the same step.
class Random {
public:
    explicit Random(std::uint64_t seed) : state(seed ? seed : 0x9E3779B97F4A7C15ull) {}
    float unit();                    // [0, 1)
    float spread(float amount);      // [1 - amount, 1 + amount)

private:
    std::uint64_t state;
};

std::string_view surfaceKey(Surface surface);
std::optional<Surface> surfaceFromKey(std::string_view key);

// Classifies a block identifier such as "minecraft:oak_planks".
Surface classifySurface(std::string_view blockName);
// True for blocks that cover the block below and decide the sound when stood in.
bool isSurfaceCover(std::string_view blockName);
// Classifies an armor item identifier such as "minecraft:iron_chestplate".
Armor classifyArmor(std::string_view itemName);
BodyPlan bodyPlanOf(std::string_view actorType);

StepPlan compose(StepInput const& input, Settings const& settings, Random& random);

}
