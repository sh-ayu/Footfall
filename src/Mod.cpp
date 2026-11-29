#include "Acoustics.h"
#include "SoundPack.h"

#include <ll/api/event/EventBus.h>
#include <ll/api/event/world/ClientLevelTickEvent.h>
#include <ll/api/memory/Hook.h>
#include <ll/api/mod/NativeMod.h>
#include <ll/api/mod/RegisterHelper.h>
#include <ll/api/service/TargetedBedrock.h>
#include <mc/client/game/ClientInstance.h>
#include <mc/client/player/LocalPlayer.h>
#include <mc/client/sound/SoundEngine.h>
#include <mc/deps/audio/ServerSoundHandle.h>
#include <mc/deps/core/math/Vec3.h>
#include <mc/deps/ecs/gamerefs_entity/GameRefsEntity.h>
#include <mc/deps/shared_types/legacy/LevelSoundEvent.h>
#include <mc/deps/shared_types/legacy/actor/ArmorSlot.h>
#include <mc/world/actor/Actor.h>
#include <mc/world/actor/ActorType.h>
#include <mc/world/actor/player/PlayerListEntry.h>
#include <mc/world/item/ItemStack.h>
#include <mc/world/level/BlockPalette.h>
#include <mc/world/level/BlockPos.h>
#include <mc/world/level/BlockSource.h>
#include <mc/world/level/Level.h>
#include <mc/world/level/block/Block.h>

#include <rapidjson/document.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace footfall {
namespace {

using SoundEvent = SharedTypes::Legacy::LevelSoundEvent;

struct Config {
    bool enabled = true;
    // Logs how footstep sounds reach the mod, for diagnosing silent installs.
    bool debug = false;
    // Prefer the bundled recordings when their pack is active.
    bool recordedSounds = true;
    Settings settings;
    // Full block identifier to surface; Unknown means "always use the vanilla sound".
    std::unordered_map<std::string, Surface> overrides;
};

struct Pending {
    std::string sound;
    Vec3 pos;
    float volume;
    float pitch;
    std::uint64_t due;
};

std::mutex stateMutex;
Config config;
std::vector<Pending> pending;
std::unordered_map<Actor const*, bool> footedness;
std::unordered_map<std::string, int> misses;
std::unordered_set<std::string> missing;
std::uint64_t ticks = 0;
Random random{static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count())};
thread_local bool busy = false;

ll::mod::NativeMod& self();

// Debug counters: how often each hook saw each sound event, and a budget of detailed lines.
std::unordered_map<std::string, int> hookCounts;
int detailBudget = 0;
int summaries = 0;

void countHook(char const* hook, SoundEvent type) {
    std::lock_guard lock(stateMutex);
    if (config.debug) {
        ++hookCounts[std::string{hook} + ":" + std::to_string(static_cast<int>(type))];
    }
}

void logSummary() {
    std::lock_guard lock(stateMutex);
    if (!config.debug || hookCounts.empty() || summaries >= 30) {
        return;
    }
    ++summaries;
    std::string line;
    for (auto const& [key, count] : hookCounts) {
        line += key + "=" + std::to_string(count) + " ";
    }
    hookCounts.clear();
    self().getLogger().info("[debug] sound events (hook:event=count): {}", line);
}

std::filesystem::path configPath;
std::filesystem::file_time_type configTime{};

constexpr char DefaultConfig[] = R"({
  "enabled": true,
  "debug": false,
  "recordedSounds": true,
  "masterVolume": 1.0,
  "players": true,
  "mobs": true,
  "armorLayer": true,
  "wetLayer": true,
  "mobSurfaceLayer": true,
  "quadrupeds": true,
  "sneakVolume": 0.45,
  "sprintVolume": 1.3,
  "landVolume": 1.6,
  "surfaceVolume": {
    "grass": 1.0, "dirt": 1.0, "gravel": 1.0, "sand": 1.0, "snow": 1.0, "stone": 1.0,
    "wood": 1.0, "metal": 1.0, "glass": 1.0, "wool": 1.0, "leaves": 1.0, "mud": 1.0
  },
  "blockOverrides": {
    "minecraft:example_block": "metal"
  }
}
)";

ll::mod::NativeMod& self() {
    static auto mod = ll::mod::NativeMod::current();
    return *mod;
}

float readVolume(rapidjson::Value const& object, char const* key, float fallback) {
    auto item = object.FindMember(key);
    if (item == object.MemberEnd() || !item->value.IsNumber()) {
        return fallback;
    }
    return std::clamp(static_cast<float>(item->value.GetDouble()), 0.0f, 4.0f);
}

bool readBool(rapidjson::Value const& object, char const* key, bool fallback) {
    auto item = object.FindMember(key);
    return item != object.MemberEnd() && item->value.IsBool() ? item->value.GetBool() : fallback;
}

Config parseConfig(std::string const& json) {
    Config result;
    rapidjson::Document document;
    document.Parse(json.c_str());
    if (!document.IsObject()) {
        self().getLogger().warn("Could not parse {}; using defaults", configPath.string());
        return result;
    }
    auto& settings = result.settings;
    result.enabled = readBool(document, "enabled", result.enabled);
    result.debug = readBool(document, "debug", result.debug);
    result.recordedSounds = readBool(document, "recordedSounds", result.recordedSounds);
    settings.masterVolume = readVolume(document, "masterVolume", settings.masterVolume);
    settings.players = readBool(document, "players", settings.players);
    settings.mobs = readBool(document, "mobs", settings.mobs);
    settings.armorLayer = readBool(document, "armorLayer", settings.armorLayer);
    settings.wetLayer = readBool(document, "wetLayer", settings.wetLayer);
    settings.mobSurfaceLayer = readBool(document, "mobSurfaceLayer", settings.mobSurfaceLayer);
    settings.quadrupeds = readBool(document, "quadrupeds", settings.quadrupeds);
    settings.sneakVolume = readVolume(document, "sneakVolume", settings.sneakVolume);
    settings.sprintVolume = readVolume(document, "sprintVolume", settings.sprintVolume);
    settings.landVolume = readVolume(document, "landVolume", settings.landVolume);

    if (auto volumes = document.FindMember("surfaceVolume");
        volumes != document.MemberEnd() && volumes->value.IsObject()) {
        for (std::size_t index = 1; index < SurfaceCount; ++index) {
            auto const key = std::string{surfaceKey(static_cast<Surface>(index))};
            settings.surfaceVolume[index] = readVolume(volumes->value, key.c_str(), settings.surfaceVolume[index]);
        }
    }
    if (auto overrides = document.FindMember("blockOverrides");
        overrides != document.MemberEnd() && overrides->value.IsObject()) {
        for (auto const& entry : overrides->value.GetObject()) {
            if (!entry.value.IsString()) {
                continue;
            }
            std::string_view const key{entry.value.GetString(), entry.value.GetStringLength()};
            auto surface = key == "vanilla" ? std::optional{Surface::Unknown} : surfaceFromKey(key);
            if (!surface) {
                self().getLogger().warn("Unknown surface \"{}\" for {}", key, entry.name.GetString());
                continue;
            }
            std::string block{entry.name.GetString(), entry.name.GetStringLength()};
            if (block.find(':') == std::string::npos) {
                block = "minecraft:" + block;
            }
            result.overrides[std::move(block)] = *surface;
        }
    }
    return result;
}

void loadConfig() {
    try {
        std::filesystem::create_directories(configPath.parent_path());
        if (!std::filesystem::exists(configPath)) {
            std::ofstream output(configPath, std::ios::binary);
            output << DefaultConfig;
        }
        std::ifstream input(configPath, std::ios::binary);
        std::string const json{std::istreambuf_iterator<char>{input}, {}};
        auto parsed = parseConfig(json);
        configTime = std::filesystem::last_write_time(configPath);
        std::lock_guard lock(stateMutex);
        config = std::move(parsed);
    } catch (std::exception const& error) {
        self().getLogger().warn("Could not load {}: {}", configPath.string(), error.what());
    }
}

void reloadIfChanged() {
    std::error_code error;
    auto const time = std::filesystem::last_write_time(configPath, error);
    if (!error && time != configTime) {
        loadConfig();
        self().getLogger().info("Reloaded {}", configPath.string());
    }
}

SoundPlayerInterface* soundPlayer() {
    auto client = ll::service::getClientInstance();
    if (!client) {
        return nullptr;
    }
    auto engine = client->getSoundEngine();
    return engine.get();
}

// Plays one named sound. Returns false when the sound engine could not start it.
bool play(SoundPlayerInterface& player, std::string const& sound, Vec3 const& pos, float volume, float pitch) {
    if (missing.contains(sound)) {
        return false;
    }
    if (player.play(sound, pos, volume, pitch, std::nullopt) != 0) {
        misses.erase(sound);
        return true;
    }
    // Repeated failures mean the sound does not exist in the loaded resource packs.
    if (++misses[sound] >= 8) {
        missing.insert(sound);
        self().getLogger().warn("Sound \"{}\" is unavailable; its layer is skipped", sound);
    }
    return false;
}

Gait gaitOf(SoundEvent type, Actor const& actor) {
    if (type == SoundEvent::Land) return Gait::Land;
    if (type == SoundEvent::Jump) return Gait::Jump;
    if (actor.isSneaking()) return Gait::Sneak;
    if (actor.isSprinting()) return Gait::Sprint;
    return Gait::Walk;
}

bool isFootstep(SoundEvent type) {
    return type == SoundEvent::Step || type == SoundEvent::HeavyStep || type == SoundEvent::StepBaby
        || type == SoundEvent::Land || type == SoundEvent::Jump;
}

float distanceScore(Vec3 const& a, Vec3 const& b) {
    auto const dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    if (dx * dx + dz * dz > 1.0f || std::abs(dy) > 2.2f) {
        return -1.0f;
    }
    return dx * dx + dz * dz + dy * dy * 0.1f;
}

// The sound event does not name its source, so find the actor standing where it played.
Actor* findSource(Level& level, Vec3 const& pos) {
    Actor* best = nullptr;
    float bestScore = 0.0f;
    auto consider = [&](Actor* actor) {
        // Only mobs and players walk; items, arrows and other entities never make step sounds.
        if (!actor || actor->mRemoved
            || (static_cast<int>(actor->getEntityTypeId()) & static_cast<int>(ActorType::Mob)) == 0) {
            return;
        }
        for (auto const& at : {actor->getFeetPos(), actor->getPosition()}) {
            auto const score = distanceScore(at, pos);
            if (score >= 0.0f && (!best || score < bestScore)) {
                best = actor;
                bestScore = score;
            }
        }
    };
    if (auto client = ll::service::getClientInstance()) {
        consider(client->getLocalPlayer());
        if (best && bestScore < 0.05f) {
            return best;
        }
    }
    for (auto const& [uuid, entry] : level.getPlayerList()) {
        consider(level.fetchEntity(entry.mId.get(), false));
    }
    for (auto const& entity : level.getEntities()) {
        if (auto actor = entity.tryUnwrap()) {
            consider(&*actor);
        }
    }
    return best;
}

Surface surfaceOf(std::string const& block, Config const& current) {
    if (auto found = current.overrides.find(block); found != current.overrides.end()) {
        return found->second;
    }
    return classifySurface(block);
}

bool isAir(std::string const& block) { return block.empty() || block == "minecraft:air"; }

Surface surfaceUnder(Actor const& actor, Config const& current) {
    auto const& region = actor.getDimensionBlockSourceConst();
    auto const feet = actor.getFeetPos();
    auto const x = static_cast<int>(std::floor(feet.x));
    auto const z = static_cast<int>(std::floor(feet.z));
    auto const& cover = region.getBlock(BlockPos{x, static_cast<int>(std::floor(feet.y + 0.01f)), z});
    if (isSurfaceCover(cover.getTypeName())) {
        return surfaceOf(cover.getTypeName(), current);
    }
    // A sprinting or jumping body can already be a little above the block it pushed off.
    for (auto depth : {0.2f, 1.0f}) {
        auto const& ground = region.getBlock(BlockPos{x, static_cast<int>(std::floor(feet.y - depth)), z});
        if (!isAir(ground.getTypeName())) {
            return surfaceOf(ground.getTypeName(), current);
        }
    }
    return Surface::Unknown;
}

// Step events carry the network ID of the block the game chose for the sound, which is exact.
Surface surfaceFor(Level& level, Actor const& actor, int data, Config const& current) {
    if (data > 0) {
        auto const& name = level.getBlockPalette().getBlock(static_cast<uint>(data)).getTypeName();
        if (!isAir(name)) {
            auto const surface = surfaceOf(name, current);
            if (surface != Surface::Unknown || current.overrides.contains(name)) {
                // Carpet and snow layers still win when the game reported the block beneath them.
                auto const under = surfaceUnder(actor, current);
                return under == Surface::Wool || under == Surface::Snow ? under : surface;
            }
        }
    }
    return surfaceUnder(actor, current);
}

Armor armorOf(Actor const& actor) {
    auto heaviest = Armor::None;
    for (auto slot : {SharedTypes::Legacy::ArmorSlot::Torso, SharedTypes::Legacy::ArmorSlot::Legs,
                      SharedTypes::Legacy::ArmorSlot::Feet}) {
        auto const& item = actor.getArmor(slot);
        if (!item.isNull()) {
            heaviest = std::max(heaviest, classifyArmor(item.getTypeName()));
        }
    }
    return heaviest;
}

Settings effectiveSettings() {
    auto settings = config.settings;
    settings.recordedSounds = config.recordedSounds && soundPackActive();
    return settings;
}

// Plays immediate layers and queues delayed ones. Returns false if the replacement base layer failed.
bool playPlan(SoundPlayerInterface& player, StepPlan const& plan, Vec3 const& pos, std::string* results) {
    auto replaced = plan.replaceVanilla;
    for (std::size_t index = 0; index < plan.layers.size(); ++index) {
        auto const& layer = plan.layers[index];
        std::string sound{layer.sound};
        if (layer.delayTicks > 0) {
            if (pending.size() < 256) {
                pending.push_back({std::move(sound), pos, layer.volume, layer.pitch, ticks + layer.delayTicks});
            }
            continue;
        }
        auto const started = play(player, sound, pos, layer.volume, layer.pitch);
        if (results) {
            *results += sound + (started ? "(ok) " : "(failed) ");
        }
        if (!started && plan.baseLayer == index) {
            // The replacement sound is unavailable, so fall back to the game's own step.
            replaced = false;
        }
    }
    return replaced;
}

// Returns true when the vanilla sound must not play.
bool handleStep(char const* hook, Level& level, Actor* source, SoundEvent type, Vec3 const& pos, int data) {
    if (!isFootstep(type)) {
        return false;
    }
    auto const clientSide = level.isClientSide();
    auto* player = clientSide ? soundPlayer() : nullptr;
    std::lock_guard lock(stateMutex);
    auto const detail = config.debug && detailBudget < 150;
    if (detail) {
        ++detailBudget;
    }
    if (!clientSide || !player || !config.enabled) {
        if (detail) {
            self().getLogger().info("[debug] {} event {} at ({:.2f}, {:.2f}, {:.2f}) skipped: client={} engine={} enabled={}",
                                    hook, static_cast<int>(type), pos.x, pos.y, pos.z, clientSide, player != nullptr,
                                    config.enabled);
        }
        return false;
    }
    auto* actor = source ? source : findSource(level, pos);
    if (!actor || (source && (static_cast<int>(actor->getEntityTypeId()) & static_cast<int>(ActorType::Mob)) == 0)) {
        if (detail) {
            self().getLogger().info("[debug] {} event {} at ({:.2f}, {:.2f}, {:.2f}): no walking source", hook,
                                    static_cast<int>(type), pos.x, pos.y, pos.z);
        }
        return false;
    }

    StepInput input;
    input.player = actor->isPlayer();
    input.surface = surfaceFor(level, *actor, data, config);
    input.gait = gaitOf(type, *actor);
    input.armor = armorOf(*actor);
    input.body = input.player ? BodyPlan::Biped : bodyPlanOf(actor->getTypeName());
    input.baby = !input.player && (type == SoundEvent::StepBaby || actor->isBaby());
    // Only players get the wet layer; a herd in the rain would drown out everything else.
    input.wet = input.player && actor->isInWaterOrRain();
    if (footedness.size() > 512) {
        footedness.clear();
    }
    auto& foot = footedness[actor];
    foot = !foot;
    input.leftFoot = foot;

    auto const plan = compose(input, effectiveSettings(), random);
    std::string results;
    auto const replaced = playPlan(*player, plan, pos, detail ? &results : nullptr);
    if (detail) {
        self().getLogger().info("[debug] {} event {} data {} source {} surface {} gait {} armor {} pack {} -> {}{}",
                                hook, static_cast<int>(type), data, actor->getTypeName(), surfaceKey(input.surface),
                                static_cast<int>(input.gait), static_cast<int>(input.armor), soundPackActive(),
                                replaced ? "replaced: " : "vanilla kept: ", results);
    }
    return replaced;
}

struct Landing {
    bool airborne = false;
    float peakY = 0.0f;
    float fall = 0.0f;
};
Landing landing;

// Bedrock plays no sound when a player lands, so the local player's landings are detected here.
void detectLanding(Level& level) {
    auto client = ll::service::getClientInstance();
    auto* local = client ? client->getLocalPlayer() : nullptr;
    auto* player = soundPlayer();
    std::lock_guard lock(stateMutex);
    if (!local || !player || &local->getLevel() != &level || !config.enabled || !config.settings.players) {
        landing = {};
        return;
    }
    auto const y = local->getPosition().y;
    if (!local->isOnGround()) {
        if (!landing.airborne) {
            landing = {true, y, 0.0f};
        }
        landing.peakY = std::max(landing.peakY, y);
        landing.fall = std::max({landing.fall, local->getFallDistance(), landing.peakY - y});
        return;
    }
    auto const fall = landing.fall;
    auto const wasAirborne = landing.airborne;
    landing = {};
    if (!wasAirborne || fall < 0.8f || local->isInWater() || local->isGliding() || local->isRiding(nullptr)) {
        return;
    }
    StepInput input;
    input.gait = Gait::Land;
    input.surface = surfaceUnder(*local, config);
    input.armor = armorOf(*local);
    input.intensity = std::clamp(0.6f + (fall - 1.0f) * 0.12f, 0.6f, 1.8f);
    auto const plan = compose(input, effectiveSettings(), random);
    std::string results;
    playPlan(*player, plan, local->getFeetPos(), config.debug ? &results : nullptr);
    if (config.debug && detailBudget < 150) {
        ++detailBudget;
        self().getLogger().info("[debug] landing after {:.2f} blocks on {} -> {}", fall, surfaceKey(input.surface),
                                results);
    }
}

template <class Vanilla>
void process(char const* hook, Level& level, Actor* source, SoundEvent type, Vec3 const& pos, int data,
             Vanilla&& vanilla) {
    countHook(hook, type);
    if (busy) {
        vanilla();
        return;
    }
    busy = true;
    auto suppress = false;
    try {
        suppress = handleStep(hook, level, source, type, pos, data);
    } catch (...) {
        // Never lose a sound to a failed lookup.
    }
    if (!suppress) {
        // Still busy, so overloads that forward to each other are handled once.
        vanilla();
    }
    busy = false;
}

void flushPending() {
    auto* player = soundPlayer();
    std::lock_guard lock(stateMutex);
    ++ticks;
    if (pending.empty()) {
        return;
    }
    auto ready = std::stable_partition(pending.begin(), pending.end(), [](Pending const& p) { return p.due > ticks; });
    if (player) {
        for (auto it = ready; it != pending.end(); ++it) {
            play(*player, it->sound, it->pos, it->volume, it->pitch);
        }
    }
    pending.erase(ready, pending.end());
}

LL_TYPE_INSTANCE_HOOK(
    PlaySound, ll::memory::HookPriority::Normal, Level, &Level::$playSound, void, SoundEvent type,
    Vec3 const& pos, int data, ActorSoundIdentifier const& actorSoundIdentifier, bool isGlobal
) {
    process("Level", *this, nullptr, type, pos, data, [&] { origin(type, pos, data, actorSoundIdentifier, isGlobal); });
}

LL_TYPE_INSTANCE_HOOK(
    PlaySoundInRegion, ll::memory::HookPriority::Normal, Level, &Level::$playSound, void,
    IConstBlockSource const& region, SoundEvent type, Vec3 const& pos, int data,
    ActorSoundIdentifier const& actorSoundIdentifier, bool isGlobal
) {
    process("LevelRegion", *this, nullptr, type, pos, data,
            [&] { origin(region, type, pos, data, actorSoundIdentifier, isGlobal); });
}

LL_TYPE_INSTANCE_HOOK(
    PlaySoundInDimension, ll::memory::HookPriority::Normal, Level, &Level::$playSound, void,
    DimensionType dimension, SoundEvent type, Vec3 const& pos, int data,
    ActorSoundIdentifier const& actorSoundIdentifier, bool isGlobal
) {
    process("LevelDimension", *this, nullptr, type, pos, data,
            [&] { origin(dimension, type, pos, data, actorSoundIdentifier, isGlobal); });
}

// Actor entry points name the source directly, so no position lookup is needed.
LL_TYPE_INSTANCE_HOOK(
    ActorPlaySound, ll::memory::HookPriority::Normal, Actor, &Actor::playSound, void,
    IConstBlockSource const& region, SoundEvent type, Vec3 const& pos, int data
) {
    process("Actor", getLevel(), this, type, pos, data, [&] { origin(region, type, pos, data); });
}

LL_TYPE_INSTANCE_HOOK(
    ActorPlaySynchronizedSound, ll::memory::HookPriority::Normal, Actor, &Actor::playSynchronizedSound, void,
    SoundEvent type, Vec3 const& pos, int data, bool isGlobal, std::optional<Vec3> const& listenerPos
) {
    process("ActorSync", getLevel(), this, type, pos, data, [&] { origin(type, pos, data, isGlobal, listenerPos); });
}

class Mod {
public:
    bool load() {
        configPath = self().getConfigDir() / "config.json";
        loadConfig();
        // Installed at load so the first resource pack composition already includes the recordings.
        if (!installSoundPack()) {
            self().getLogger().warn("Could not hook the resource pack stack; using reshaped vanilla sounds");
        }
        return true;
    }

    bool enable() {
        if (PlaySound::hook() != 0 || PlaySoundInRegion::hook() != 0 || PlaySoundInDimension::hook() != 0
            || ActorPlaySound::hook() != 0 || ActorPlaySynchronizedSound::hook() != 0) {
            self().getLogger().error("Could not install the level sound hooks");
            disable();
            return false;
        }
        tickListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
            [](ll::event::ClientLevelTickEvent& event) {
                try {
                    flushPending();
                    detectLanding(event.level());
                    if (ticks % 40 == 0) {
                        reloadIfChanged();
                    }
                    if (ticks % 200 == 0) {
                        logSummary();
                    }
                } catch (...) {
                    // Keep ticking even if a delayed layer fails.
                }
            },
            ll::event::EventPriority::Normal, ll::mod::NativeMod::current()
        );
        self().getLogger().info("Footsteps enabled; settings in {}", configPath.string());
        return true;
    }

    bool disable() {
        if (tickListener) {
            ll::event::EventBus::getInstance().removeListener<ll::event::ClientLevelTickEvent>(std::exchange(tickListener, {}));
        }
        PlaySound::unhook();
        PlaySoundInRegion::unhook();
        PlaySoundInDimension::unhook();
        ActorPlaySound::unhook();
        ActorPlaySynchronizedSound::unhook();
        std::lock_guard lock(stateMutex);
        pending.clear();
        footedness.clear();
        return true;
    }

    // The pack hook is installed at load, so it is removed at unload rather than on disable.
    bool unload() {
        uninstallSoundPack();
        return true;
    }

private:
    ll::event::ListenerPtr tickListener;
};

Mod mod;

}
}

LL_REGISTER_MOD(footfall::Mod, footfall::mod)
