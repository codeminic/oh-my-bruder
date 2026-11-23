#include "sounds/sounds.hpp"

#include <cstdlib>
#include <cstdint>

#define DECLARE_PCM(name)                                \
  extern "C" const uint8_t _binary_##name##_pcm_start[]; \
  extern "C" const uint8_t _binary_##name##_pcm_end[]

DECLARE_PCM(horn);
DECLARE_PCM(engine_start);
DECLARE_PCM(engine_idle);
DECLARE_PCM(engine_drive);
DECLARE_PCM(siren);
DECLARE_PCM(beeper);
DECLARE_PCM(sleepy);

namespace sounds {
namespace {

// Alignment: EMBED_FILES generates assembly with no .balign directive (see
// build/<name>.pcm.S; the object's .rodata.embedded section has alignment 2**0),
// so alignment is NOT guaranteed by the toolchain. It holds by construction:
// make_sounds.py makes every blob a multiple of 4 bytes and the blobs are packed
// back to back, so each start symbol stays int16-aligned. Xtensa faults on a
// misaligned 16-bit load, so verify at first use and abort loudly (not assert(),
// which can be compiled out) if a future embed breaks this.
logic::Clip make(const uint8_t* start, const uint8_t* end) {
  if (reinterpret_cast<uintptr_t>(start) % alignof(int16_t) != 0 ||
      ((end - start) % sizeof(int16_t)) != 0) {
    abort();
  }
  return logic::Clip{reinterpret_cast<const int16_t*>(start),
                     static_cast<size_t>(end - start) / sizeof(int16_t)};
}

#define CLIP(name) make(_binary_##name##_pcm_start, _binary_##name##_pcm_end)

}  // namespace

const logic::Clip& clip(logic::SoundId id) {
  using logic::SoundId;
  static const logic::Clip table[] = {
      CLIP(horn), CLIP(engine_start), CLIP(engine_idle), CLIP(engine_drive),
      CLIP(siren), CLIP(beeper), CLIP(sleepy),
  };
  static_assert(sizeof(table) / sizeof(table[0]) == 7, "one clip per SoundId");
  static_assert(static_cast<int>(SoundId::Horn) == 0 && static_cast<int>(SoundId::EngineStart) == 1 &&
                static_cast<int>(SoundId::EngineIdle) == 2 && static_cast<int>(SoundId::EngineDrive) == 3 &&
                static_cast<int>(SoundId::Siren) == 4 && static_cast<int>(SoundId::Beeper) == 5 &&
                static_cast<int>(SoundId::Sleepy) == 6,
                "table order must match SoundId");
  return table[static_cast<int>(id)];
}

}  // namespace sounds
