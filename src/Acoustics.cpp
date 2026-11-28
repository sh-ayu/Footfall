#include "Acoustics.h"

#include <algorithm>
#include <initializer_list>

namespace footfall {
namespace {

// Vanilla step events play at roughly this volume; every layer is scaled from it.
constexpr float StepVolume = 0.30f;

std::string_view stripNamespace(std::string_view name) {
    if (auto const colon = name.find(':'); colon != std::string_view::npos) {
        return name.substr(colon + 1);
    }
    return name;
}

bool has(std::string_view name, std::string_view part) { return name.find(part) != std::string_view::npos; }

bool hasAny(std::string_view name, std::initializer_list<std::string_view> parts) {
    return std::any_of(parts.begin(), parts.end(), [&](auto part) { return has(name, part); });
}

struct Profile {
    char const* sound;
    float volume;
    float pitch;
};

Profile profileOf(Surface surface) {
    switch (surface) {
    case Surface::Grass: return {"step.grass", 1.0f, 1.0f};
    case Surface::Dirt: return {"step.gravel", 0.8f, 0.9f};
    case Surface::Gravel: return {"step.gravel", 1.0f, 1.0f};
    case Surface::Sand: return {"step.sand", 1.0f, 1.0f};
    case Surface::Snow: return {"step.snow", 1.0f, 1.0f};
    case Surface::Stone: return {"step.stone", 1.0f, 1.0f};
    case Surface::Wood: return {"step.wood", 1.0f, 1.0f};
    case Surface::Metal: return {"step.stone", 0.9f, 1.35f};
    case Surface::Glass: return {"step.stone", 0.9f, 1.55f};
    case Surface::Wool: return {"step.cloth", 0.8f, 1.0f};
    case Surface::Leaves: return {"step.grass", 0.9f, 1.15f};
    case Surface::Mud: return {"step.mud", 1.0f, 1.0f};
    default: return {nullptr, 0.0f, 1.0f};
    }
}

// Recorded steps from the bundled FootfallSounds pack; each name has several variants.
Profile recordedProfileOf(Surface surface) {
    switch (surface) {
    case Surface::Grass: return {"footfall.step.grass", 0.8f, 1.0f};
    case Surface::Dirt: return {"footfall.step.dirt", 0.8f, 1.0f};
    case Surface::Gravel: return {"footfall.step.gravel", 0.8f, 1.0f};
    case Surface::Sand: return {"footfall.step.sand", 0.8f, 1.0f};
    case Surface::Snow: return {"footfall.step.snow", 0.8f, 1.0f};
    case Surface::Stone: return {"footfall.step.stone", 0.8f, 1.0f};
    case Surface::Wood: return {"footfall.step.wood", 0.8f, 1.0f};
    case Surface::Metal: return {"footfall.step.metal", 0.8f, 1.0f};
    case Surface::Glass: return {"footfall.step.glass", 0.8f, 1.0f};
    case Surface::Wool: return {"footfall.step.wool", 0.8f, 1.0f};
    case Surface::Leaves: return {"footfall.step.leaves", 0.8f, 1.0f};
    case Surface::Mud: return {"footfall.step.mud", 0.8f, 1.0f};
    default: return {nullptr, 0.0f, 1.0f};
    }
}

float gaitVolume(Gait gait, Settings const& settings) {
    switch (gait) {
    case Gait::Sneak: return settings.sneakVolume;
    case Gait::Sprint: return settings.sprintVolume;
    case Gait::Jump: return 0.6f;
    case Gait::Land: return settings.landVolume;
    default: return 1.0f;
    }
}

float gaitPitch(Gait gait) {
    switch (gait) {
    case Gait::Sneak: return 0.96f;
    case Gait::Sprint: return 1.04f;
    case Gait::Jump: return 1.05f;
    case Gait::Land: return 0.85f;
    default: return 1.0f;
    }
}

struct ArmorSound {
    char const* sound;
    float volume;
    float pitch;
};

ArmorSound armorSound(Armor armor) {
    switch (armor) {
    case Armor::Leather: return {"armor.equip_leather", 0.10f, 1.5f};
    case Armor::Turtle: return {"armor.equip_generic", 0.08f, 1.6f};
    case Armor::Gold: return {"armor.equip_gold", 0.10f, 1.7f};
    case Armor::Chain: return {"armor.equip_chain", 0.14f, 1.7f};
    case Armor::Iron: return {"armor.equip_iron", 0.12f, 1.6f};
    case Armor::Diamond: return {"armor.equip_diamond", 0.10f, 1.7f};
    case Armor::Netherite: return {"armor.equip_netherite", 0.12f, 1.4f};
    default: return {nullptr, 0.0f, 1.0f};
    }
}

float armorGait(Gait gait) {
    switch (gait) {
    case Gait::Sneak: return 0.3f;
    case Gait::Sprint: return 1.4f;
    case Gait::Jump: return 0.6f;
    case Gait::Land: return 2.0f;
    default: return 1.0f;
    }
}

constexpr std::array<std::string_view, SurfaceCount> SurfaceKeys{
    "unknown", "grass", "dirt", "gravel", "sand", "snow", "stone",
    "wood", "metal", "glass", "wool", "leaves", "mud",
};

}

float Random::unit() {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return static_cast<float>(state >> 40) / static_cast<float>(1ull << 24);
}

float Random::spread(float amount) { return 1.0f + (unit() * 2.0f - 1.0f) * amount; }

std::string_view surfaceKey(Surface surface) {
    auto const index = static_cast<std::size_t>(surface);
    return index < SurfaceKeys.size() ? SurfaceKeys[index] : SurfaceKeys[0];
}

std::optional<Surface> surfaceFromKey(std::string_view key) {
    for (std::size_t index = 0; index < SurfaceKeys.size(); ++index) {
        if (SurfaceKeys[index] == key) {
            return static_cast<Surface>(index);
        }
    }
    return std::nullopt;
}

Surface classifySurface(std::string_view blockName) {
    auto const name = stripNamespace(blockName);
    if (name.empty() || hasAny(name, {"air", "water", "lava", "fire", "portal", "light_block"})) {
        return Surface::Unknown;
    }
    // Most specific names first: several families share words such as "stone" or "sand".
    if (name.ends_with("_ore") || hasAny(name, {"ancient_debris", "sandstone", "mud_brick", "bedrock", "mossy"})) {
        return Surface::Stone;
    }
    if (has(name, "concrete_powder")) {
        return Surface::Sand;
    }
    if (hasAny(name, {"carpet", "wool"}) || name == "bed") {
        return Surface::Wool;
    }
    if (has(name, "snow")) {
        return Surface::Snow;
    }
    if (hasAny(name, {"leaves", "azalea", "vine"})) {
        return Surface::Leaves;
    }
    if (hasAny(name, {"glass", "ice", "amethyst"})) {
        return Surface::Glass;
    }
    if (hasAny(name, {"iron", "copper", "gold_block", "netherite_block", "anvil", "cauldron", "hopper",
                      "chain", "lantern", "bell", "rail", "weighted_pressure_plate", "lightning_rod",
                      "heavy_core"})) {
        return Surface::Metal;
    }
    if (has(name, "muddy") || name == "mud") {
        return Surface::Mud;
    }
    if (hasAny(name, {"planks", "log", "wood", "stem", "hyphae", "bamboo", "barrel", "bookshelf", "chest",
                      "crafting_table", "door", "fence", "sign", "ladder", "scaffolding", "composter",
                      "lectern", "loom", "note_block", "jukebox", "beehive", "bee_nest", "mushroom_block",
                      "cartography_table", "fletching_table", "roots", "chiseled_bookshelf"})) {
        return Surface::Wood;
    }
    if (has(name, "gravel")) {
        return Surface::Gravel;
    }
    if (has(name, "sand")) {
        return Surface::Sand;
    }
    if (hasAny(name, {"path", "dirt", "farmland", "podzol", "mycelium", "clay", "soul_soil", "packed_mud",
                      "nylium"})) {
        return Surface::Dirt;
    }
    if (hasAny(name, {"grass", "fern", "moss", "hay", "flower", "sapling", "wheat", "carrots", "potatoes",
                      "beetroot", "dripleaf", "sweet_berry", "sugar_cane", "kelp", "seagrass"})) {
        return Surface::Grass;
    }
    if (hasAny(name, {"stone", "cobble", "brick", "deepslate", "granite", "diorite", "andesite", "basalt",
                      "tuff", "calcite", "obsidian", "netherrack", "prismarine", "quartz", "terracotta",
                      "concrete", "purpur", "furnace", "smoker", "dripstone", "magma", "sea_lantern",
                      "bone_block", "smooth", "polished", "tiles", "end_rod", "lodestone", "observer",
                      "dispenser", "dropper", "piston", "enchanting_table", "stonecutter", "grindstone"})) {
        return Surface::Stone;
    }
    return Surface::Unknown;
}

bool isSurfaceCover(std::string_view blockName) {
    auto const name = stripNamespace(blockName);
    return hasAny(name, {"carpet", "snow_layer", "pressure_plate"});
}

Armor classifyArmor(std::string_view itemName) {
    auto const name = stripNamespace(itemName);
    if (!hasAny(name, {"helmet", "chestplate", "leggings", "boots", "turtle"})) {
        return Armor::None;
    }
    if (has(name, "netherite")) return Armor::Netherite;
    if (has(name, "diamond")) return Armor::Diamond;
    if (has(name, "iron")) return Armor::Iron;
    if (has(name, "chainmail")) return Armor::Chain;
    if (has(name, "golden")) return Armor::Gold;
    if (has(name, "turtle")) return Armor::Turtle;
    if (has(name, "leather")) return Armor::Leather;
    return Armor::None;
}

BodyPlan bodyPlanOf(std::string_view actorType) {
    auto const name = stripNamespace(actorType);
    if (name == "spider" || name == "cave_spider") {
        return BodyPlan::Arthropod;
    }
    static constexpr std::array<std::string_view, 25> Quadrupeds{
        "cow", "mooshroom", "pig", "sheep", "goat", "horse", "donkey", "mule", "skeleton_horse",
        "zombie_horse", "llama", "trader_llama", "camel", "wolf", "cat", "ocelot", "fox", "polar_bear",
        "panda", "sniffer", "armadillo", "hoglin", "zoglin", "ravager", "camel_husk",
    };
    if (std::find(Quadrupeds.begin(), Quadrupeds.end(), name) != Quadrupeds.end()) {
        return BodyPlan::Quadruped;
    }
    return BodyPlan::Biped;
}

StepPlan compose(StepInput const& input, Settings const& settings, Random& random) {
    StepPlan plan;
    if (input.player ? !settings.players : !settings.mobs) {
        return plan;
    }

    auto const recorded = settings.recordedSounds;
    auto const profile = recorded ? recordedProfileOf(input.surface) : profileOf(input.surface);
    auto const known = profile.sound != nullptr;
    auto const gaitVol = gaitVolume(input.gait, settings);
    // Recordings already sound heavy when louder; dropping their pitch as far as the vanilla mode
    // does makes a landing sound like a different material.
    auto const landPitch = recorded && input.gait == Gait::Land ? 0.95f / 0.85f : 1.0f;
    auto const pitch = gaitPitch(input.gait) * landPitch * (input.leftFoot ? 0.985f : 1.015f)
        * (input.baby ? 1.3f : 1.0f);
    auto const surfaceVol = settings.surfaceVolume[static_cast<std::size_t>(input.surface)];
    auto const volume = StepVolume * settings.masterVolume * surfaceVol * gaitVol * input.intensity
        * (input.baby ? 0.6f : 1.0f);

    auto add = [&](char const* sound, float layerVolume, float layerPitch, int delay) {
        if (!sound || layerVolume <= 0.001f) {
            return;
        }
        plan.layers.push_back({
            sound,
            layerVolume * random.spread(0.1f),
            std::clamp(layerPitch * random.spread(0.07f), 0.5f, 2.0f),
            delay,
        });
    };
    auto const hard = input.gait == Gait::Sprint || input.gait == Gait::Land;

    if (known && input.player) {
        plan.replaceVanilla = true;
        plan.baseLayer = plan.layers.size();
        add(profile.sound, volume * profile.volume, profile.pitch * pitch, 0);
        if (plan.layers.empty()) {
            // A muted surface still replaces the vanilla step.
            plan.baseLayer.reset();
        }
        // Every surface gets its own texture, so a step never sounds like the plain vanilla one.
        auto const soft = input.gait == Gait::Sneak ? 0.5f : 1.0f;
        if (recorded) {
            // Recordings already carry their own texture; only a few surfaces get an extra resonance.
            switch (input.surface) {
            case Surface::Wood: add("footfall.accent.wood", volume * 0.3f * soft, pitch, 0); break;
            case Surface::Metal: add("footfall.accent.metal", volume * 0.25f * soft, pitch, 0); break;
            case Surface::Glass: add("footfall.accent.glass", volume * 0.2f * soft, pitch, 0); break;
            default: break;
            }
        } else switch (input.surface) {
        case Surface::Grass: add("dig.grass", volume * 0.3f * soft, 1.4f * pitch, 0); break;
        case Surface::Dirt: add("step.grass", volume * 0.4f * soft, 0.8f * pitch, 0); break;
        case Surface::Gravel: add("step.gravel", volume * (hard ? 0.6f : 0.4f), 0.75f * pitch, 1); break;
        case Surface::Sand: add("step.sand", volume * 0.4f * soft, 0.75f * pitch, 1); break;
        case Surface::Snow: add("step.snow", volume * (hard ? 0.55f : 0.4f), 0.8f * pitch, 1); break;
        case Surface::Stone: add("step.stone", volume * 0.4f * soft, 0.65f * pitch, 0); break;
        case Surface::Wood: add("step.wood", volume * 0.5f * soft, 0.65f * pitch, 0); break;
        case Surface::Metal: add("step.chain", volume * 0.6f * soft, 1.25f * pitch, 0); break;
        case Surface::Glass: add("step.amethyst_block", volume * 0.4f * soft, 1.6f * pitch, 0); break;
        case Surface::Leaves: add("dig.grass", volume * 0.35f * soft, 1.3f * pitch, 0); break;
        case Surface::Mud: add("step.mud", volume * 0.4f * soft, 0.7f * pitch, 1); break;
        default: break;
        }
        // Heel then toe: every stride lands as two strikes a tick apart. Recordings already contain
        // a whole step, and doubling them makes hard surfaces flam.
        if (!recorded && input.surface != Surface::Wool && input.gait != Gait::Jump) {
            auto const toe = input.gait == Gait::Sprint ? 0.6f : input.gait == Gait::Land ? 0.5f : 0.4f;
            add(profile.sound, volume * toe * profile.volume, profile.pitch * pitch * 1.12f, 1);
        }
        if (input.gait == Gait::Land) {
            add(profile.sound, volume * 0.8f * profile.volume, profile.pitch * pitch * (recorded ? 0.88f : 0.65f), 0);
        }
    } else if (known) {
        if (settings.mobSurfaceLayer) {
            add(profile.sound, volume * 0.45f * profile.volume, profile.pitch * pitch, 0);
        }
        if (settings.quadrupeds && input.body == BodyPlan::Quadruped) {
            add(profile.sound, volume * 0.35f * profile.volume, profile.pitch * pitch * 0.95f, 2);
        } else if (settings.quadrupeds && input.body == BodyPlan::Arthropod) {
            add(profile.sound, volume * 0.18f * profile.volume, profile.pitch * pitch * 1.35f, 1);
            add(profile.sound, volume * 0.15f * profile.volume, profile.pitch * pitch * 1.45f, 2);
        }
    }

    if (settings.armorLayer && input.armor != Armor::None) {
        auto const armor = armorSound(input.armor);
        add(armor.sound, armor.volume * settings.masterVolume * armorGait(input.gait),
            armor.pitch * (input.gait == Gait::Land ? 0.9f : 1.0f), 0);
    }
    if (settings.wetLayer && input.wet) {
        add("random.swim", 0.05f * settings.masterVolume * gaitVol, 1.6f, 0);
    }
    return plan;
}

}
