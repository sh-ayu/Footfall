#include "SoundPack.h"

#include <ll/api/memory/Hook.h>
#include <ll/api/mod/NativeMod.h>
#include <ll/api/service/TargetedBedrock.h>
#include <mc/client/game/ClientInstance.h>
#include <mc/deps/core/resource/PackIdVersion.h>
#include <mc/deps/core/resource/PackType.h>
#include <mc/deps/core/utility/NonOwnerPointer.h>
#include <mc/platform/UUID.h>
#include <mc/resources/IResourcePackRepository.h>
#include <mc/resources/Pack.h>
#include <mc/resources/PackInstance.h>
#include <mc/resources/PackSettingsFactory.h>
#include <mc/resources/ResourcePack.h>
#include <mc/resources/ResourcePackManager.h>
#include <mc/resources/ResourcePackStack.h>
#include <mc/scripting/modules/PackManifest.h>

#include <atomic>

namespace footfall {
namespace {

// Header UUID of resource_packs/FootfallSounds/manifest.json.
constexpr auto PackUuid = "4c22dfb5-d442-41c6-9ef4-a7dd78a18a97";

std::atomic_bool active{false};
std::atomic_bool reported{false};

PackManifest const* manifestOf(ResourcePack const* pack) {
    if (!pack) {
        return nullptr;
    }
    auto const& impl = pack->mImpl.get();
    if (!impl || !impl->mPack.get()) {
        return nullptr;
    }
    return impl->mPack.get()->mManifest.get();
}

bool isOurs(PackInstance const& instance) {
    auto const* manifest = manifestOf(instance.mPack.get().get());
    return manifest && manifest->mIdentity->mId->asString() == PackUuid;
}

// LeviLamina registers mods/Footfall/resource_packs/ but does not activate it, so it is added to the
// client's composed stack here. Its sound names are unique, so its position in the stack doesn't matter.
void ensurePack(ResourcePackManager const* manager, ResourcePackStack& output) {
    auto client = ll::service::getClientInstance();
    if (!client || &client->getResourcePackManager() != manager) {
        return;
    }
    auto const uuid = mce::UUID::tryFromString(PackUuid);
    if (!uuid) {
        return;
    }
    auto& stack = output.mStack.get();
    for (auto const& instance : stack) {
        if (isOurs(instance)) {
            active.store(true);
            return;
        }
    }

    auto& repository = client->getResourcePackRepository();
    ResourcePack* found = nullptr;
    for (auto* pack : repository.getResourcePacksByUUID(*uuid)) {
        if (auto const* manifest = manifestOf(pack); manifest && manifest->mPackType == PackType::Resources) {
            found = pack;
            break;
        }
    }
    auto const* manifest = manifestOf(found);
    auto shared = manifest ? repository.getResourcePackForPackId(manifest->mIdentity.get()) : nullptr;
    if (!shared) {
        active.store(false);
        if (!reported.exchange(true)) {
            ll::mod::NativeMod::current()->getLogger().warn(
                "FootfallSounds pack not found; using reshaped vanilla sounds instead"
            );
        }
        return;
    }

    Bedrock::NonOwnerPointer<IResourcePackRepository const> pointer(repository);
    Bedrock::NotNullNonOwnerPtr<IResourcePackRepository const> notNull(pointer);
    auto* settings = repository.getPackSettingsFactory().getPackSettings(*manifest, std::nullopt);
    auto const before = stack.size();
    output.add(PackInstance(shared, -1, false, settings), notNull, false);
    active.store(stack.size() > before);
    if (!reported.exchange(true)) {
        ll::mod::NativeMod::current()->getLogger().info(
            active.load() ? "FootfallSounds pack activated" : "Could not activate the FootfallSounds pack"
        );
    }
}

LL_TYPE_INSTANCE_HOOK(
    ComposeStack, ll::memory::HookPriority::Normal, ResourcePackManager, &ResourcePackManager::composeFullStack, int,
    ResourcePackStack& output, ResourcePackStack const& globalStack, ResourcePackStack const& levelStack
) {
    thread_local bool inside = false;
    auto const outer = !inside;
    inside = true;
    auto const result = origin(output, globalStack, levelStack);
    if (outer) {
        try {
            ensurePack(this, output);
        } catch (...) {
            active.store(false);
        }
        inside = false;
    }
    return result;
}

}

bool installSoundPack() { return ComposeStack::hook() == 0; }

void uninstallSoundPack() {
    ComposeStack::unhook();
    active.store(false);
}

bool soundPackActive() { return active.load(); }

}
