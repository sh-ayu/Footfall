#include "Acoustics.h"

#include <cstdio>
#include <cstring>
#include <string_view>

using namespace footfall;

namespace {

int failures = 0;

void check(bool condition, char const* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

float total(StepPlan const& plan) {
    float sum = 0;
    for (auto const& layer : plan.layers) sum += layer.volume;
    return sum;
}

bool hasSound(StepPlan const& plan, char const* sound) {
    for (auto const& layer : plan.layers) {
        if (std::strcmp(layer.sound, sound) == 0) return true;
    }
    return false;
}

bool hasDelayed(StepPlan const& plan) {
    for (auto const& layer : plan.layers) {
        if (layer.delayTicks > 0) return true;
    }
    return false;
}

StepPlan plan(StepInput input, Settings const& settings = {}, std::uint64_t seed = 7) {
    Random random{seed};
    return compose(input, settings, random);
}

}

int main() {
    struct Case {
        std::string_view block;
        Surface surface;
    };
    Case const cases[]{
        {"minecraft:grass_block", Surface::Grass},
        {"minecraft:dirt", Surface::Dirt},
        {"minecraft:grass_path", Surface::Dirt},
        {"minecraft:dirt_path", Surface::Dirt},
        {"minecraft:gravel", Surface::Gravel},
        {"minecraft:suspicious_gravel", Surface::Gravel},
        {"minecraft:sand", Surface::Sand},
        {"minecraft:red_sandstone", Surface::Stone},
        {"minecraft:white_concrete_powder", Surface::Sand},
        {"minecraft:white_concrete", Surface::Stone},
        {"minecraft:snow", Surface::Snow},
        {"minecraft:snow_layer", Surface::Snow},
        {"minecraft:stone", Surface::Stone},
        {"minecraft:mossy_cobblestone", Surface::Stone},
        {"minecraft:moss_block", Surface::Grass},
        {"minecraft:deepslate_iron_ore", Surface::Stone},
        {"minecraft:iron_block", Surface::Metal},
        {"minecraft:iron_door", Surface::Metal},
        {"minecraft:oak_door", Surface::Wood},
        {"minecraft:waxed_cut_copper", Surface::Metal},
        {"minecraft:oak_planks", Surface::Wood},
        {"minecraft:stripped_spruce_log", Surface::Wood},
        {"minecraft:crimson_stem", Surface::Wood},
        {"minecraft:glass", Surface::Glass},
        {"minecraft:packed_ice", Surface::Glass},
        {"minecraft:white_wool", Surface::Wool},
        {"minecraft:red_carpet", Surface::Wool},
        {"minecraft:oak_leaves", Surface::Leaves},
        {"minecraft:mud", Surface::Mud},
        {"minecraft:muddy_mangrove_roots", Surface::Mud},
        {"minecraft:mud_bricks", Surface::Stone},
        {"minecraft:packed_mud", Surface::Dirt},
        {"minecraft:air", Surface::Unknown},
        {"minecraft:water", Surface::Unknown},
        {"minecraft:slime", Surface::Unknown},
        {"mymod:strange_block", Surface::Unknown},
    };
    for (auto const& item : cases) {
        auto const got = classifySurface(item.block);
        if (got != item.surface) {
            std::printf("FAIL: %.*s -> %.*s, expected %.*s\n", int(item.block.size()), item.block.data(),
                        int(surfaceKey(got).size()), surfaceKey(got).data(), int(surfaceKey(item.surface).size()),
                        surfaceKey(item.surface).data());
            ++failures;
        }
    }

    check(isSurfaceCover("minecraft:red_carpet"), "carpet covers the block below");
    check(isSurfaceCover("minecraft:snow_layer"), "snow layer covers the block below");
    check(!isSurfaceCover("minecraft:snow"), "full snow block is not a cover");
    check(!isSurfaceCover("minecraft:stone"), "stone is not a cover");

    check(classifyArmor("minecraft:iron_chestplate") == Armor::Iron, "iron chestplate");
    check(classifyArmor("minecraft:chainmail_boots") == Armor::Chain, "chainmail boots");
    check(classifyArmor("minecraft:netherite_leggings") == Armor::Netherite, "netherite leggings");
    check(classifyArmor("minecraft:golden_boots") == Armor::Gold, "golden boots");
    check(classifyArmor("minecraft:elytra") == Armor::None, "elytra has no armor sound");
    check(classifyArmor("minecraft:iron_ingot") == Armor::None, "iron ingot is not armor");

    check(bodyPlanOf("minecraft:horse") == BodyPlan::Quadruped, "horse is a quadruped");
    check(bodyPlanOf("minecraft:spider") == BodyPlan::Arthropod, "spider is an arthropod");
    check(bodyPlanOf("minecraft:zombie") == BodyPlan::Biped, "zombie is a biped");

    for (std::size_t index = 0; index < SurfaceCount; ++index) {
        auto const surface = static_cast<Surface>(index);
        check(surfaceFromKey(surfaceKey(surface)) == surface, "surface keys round-trip");
    }
    check(!surfaceFromKey("lava").has_value(), "unknown key is rejected");

    // Players on a known surface replace the vanilla sound with a base layer.
    auto const walk = plan({.surface = Surface::Wood, .gait = Gait::Walk});
    check(walk.replaceVanilla && walk.baseLayer == 0u, "player step replaces vanilla");
    check(hasSound(walk, "step.wood"), "wood uses the wood sound");
    check(hasDelayed(walk), "walking lands heel then toe");
    check(walk.layers.size() >= 3, "a player step is layered, not a single vanilla sound");
    check(!hasDelayed(plan({.surface = Surface::Wool})), "wool stays a single muffled strike");

    // With the sound pack active, the recordings replace the reshaped vanilla sounds.
    Settings recorded;
    recorded.recordedSounds = true;
    auto const recordedWood = plan({.surface = Surface::Wood}, recorded);
    check(recordedWood.replaceVanilla && hasSound(recordedWood, "footfall.step.wood"), "recorded wood step");
    check(!hasDelayed(plan({.surface = Surface::Stone}, recorded)), "recordings are not doubled heel to toe");
    for (auto const& layer : plan({.surface = Surface::Grass, .gait = Gait::Land}, recorded).layers) {
        check(layer.pitch > 0.7f, "recorded landings keep the surface's character");
    }
    check(hasSound(recordedWood, "footfall.accent.wood") && !hasSound(recordedWood, "step.wood"),
          "recorded wood uses its own accent and no vanilla layer");
    auto const recordedCow = plan({.surface = Surface::Grass, .body = BodyPlan::Quadruped, .player = false}, recorded);
    check(!recordedCow.replaceVanilla && hasSound(recordedCow, "footfall.step.grass"), "recorded mob surface layer");

    // Harder landings are louder.
    auto const soft = plan({.surface = Surface::Stone, .gait = Gait::Land, .intensity = 0.6f});
    auto const hardLanding = plan({.surface = Surface::Stone, .gait = Gait::Land, .intensity = 1.8f});
    check(total(soft) < total(hardLanding), "landing intensity scales volume");

    // Unknown surfaces keep vanilla and add nothing without armor.
    auto const unknown = plan({.surface = Surface::Unknown});
    check(!unknown.replaceVanilla && unknown.layers.empty(), "unknown surface keeps vanilla");

    // Gaits scale loudness.
    auto const sneak = plan({.surface = Surface::Stone, .gait = Gait::Sneak});
    auto const sprint = plan({.surface = Surface::Stone, .gait = Gait::Sprint});
    auto const land = plan({.surface = Surface::Stone, .gait = Gait::Land});
    auto const stoneWalk = plan({.surface = Surface::Stone, .gait = Gait::Walk});
    check(total(sneak) < total(stoneWalk), "sneaking is quieter than walking");
    check(total(stoneWalk) < total(sprint), "sprinting is louder than walking");
    check(total(sprint) < total(land), "landing is louder than sprinting");
    check(hasDelayed(sprint), "sprinting adds a delayed scuff");

    // Armor adds a layer, also over vanilla sounds.
    auto const armored = plan({.surface = Surface::Unknown, .armor = Armor::Iron});
    check(!armored.replaceVanilla && hasSound(armored, "armor.equip_iron"), "armor layers over vanilla");
    Settings noArmor;
    noArmor.armorLayer = false;
    check(plan({.surface = Surface::Unknown, .armor = Armor::Iron}, noArmor).layers.empty(), "armor layer toggle");

    // Mobs keep their own step sound; quadrupeds add a delayed hind step.
    auto const cow = plan({.surface = Surface::Grass, .body = BodyPlan::Quadruped, .player = false});
    check(!cow.replaceVanilla && !cow.baseLayer, "mobs keep vanilla");
    check(hasDelayed(cow), "quadruped hind step is delayed");
    auto const zombie = plan({.surface = Surface::Grass, .body = BodyPlan::Biped, .player = false});
    check(!hasDelayed(zombie), "bipeds have no hind step");
    Settings noMobs;
    noMobs.mobs = false;
    check(plan({.surface = Surface::Grass, .armor = Armor::Iron, .player = false}, noMobs).layers.empty(),
          "mob toggle silences mob layers");

    // Volume settings scale and mute.
    Settings muted;
    muted.surfaceVolume[static_cast<std::size_t>(Surface::Wood)] = 0.0f;
    auto const silentWood = plan({.surface = Surface::Wood}, muted);
    check(silentWood.replaceVanilla && !silentWood.baseLayer && silentWood.layers.empty(),
          "muted surface replaces vanilla with silence");
    Settings loud;
    loud.masterVolume = 2.0f;
    check(total(plan({.surface = Surface::Grass}, loud)) > total(plan({.surface = Surface::Grass})),
          "master volume scales layers");

    // Same seed, same step; pitches stay playable.
    auto const a = plan({.surface = Surface::Gravel, .gait = Gait::Land}, {}, 42);
    auto const b = plan({.surface = Surface::Gravel, .gait = Gait::Land}, {}, 42);
    check(a.layers.size() == b.layers.size() && a.layers[0].volume == b.layers[0].volume, "deterministic");
    for (std::uint64_t seed = 1; seed < 500; ++seed) {
        for (auto const& layer :
             plan({.surface = Surface::Glass, .gait = Gait::Sprint, .baby = true}, {}, seed).layers) {
            if (layer.pitch < 0.5f || layer.pitch > 2.0f || layer.volume <= 0.0f) {
                check(false, "layer stays in the playable range");
                seed = 500;
                break;
            }
        }
    }

    if (failures == 0) {
        std::printf("All acoustics tests passed\n");
    }
    return failures == 0 ? 0 : 1;
}
