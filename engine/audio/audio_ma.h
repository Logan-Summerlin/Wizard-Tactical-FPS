// Private bridge to miniaudio (tp_miniaudio is a PRIVATE dependency of
// grim_audio): include only from engine/audio/*.cpp, never from a header that
// other modules or tests include.
#pragma once

#include <miniaudio.h>

#include "engine/core/memory.h"

namespace grim::audio_detail {

// Allocation callbacks that route miniaudio's internal allocations to the
// tracked heap under `tag` (decoders, contexts, devices).
ma_allocation_callbacks ma_callbacks(MemTag tag);

}  // namespace grim::audio_detail
