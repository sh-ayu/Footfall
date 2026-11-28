#pragma once

namespace footfall {

// Keeps the bundled FootfallSounds resource pack in the client's active pack stack.
bool installSoundPack();
void uninstallSoundPack();
// True once the pack is part of the composed stack, so its "footfall.*" sounds can play.
bool soundPackActive();

}
