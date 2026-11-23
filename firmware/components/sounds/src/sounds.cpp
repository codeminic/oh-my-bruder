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

// Alignment is guaranteed by sounds_data.S (.balign 4 before every blob, so the
// int16 reads are safe on Xtensa). init() still verifies it once at startup and
// aborts (not assert(), which can be compiled out) if the data is ever wrong.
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

namespace {
logic::Clip g_table[7];
}

void init() {
  g_table[0] = CLIP(horn);
  g_table[1] = CLIP(engine_start);
  g_table[2] = CLIP(engine_idle);
  g_table[3] = CLIP(engine_drive);
  g_table[4] = CLIP(siren);
  g_table[5] = CLIP(beeper);
  g_table[6] = CLIP(sleepy);
}

const logic::Clip& clip(logic::SoundId id) {
  using logic::SoundId;
  static const logic::Clip* const table = g_table;
  static_assert(sizeof(g_table) / sizeof(g_table[0]) == 7, "one clip per SoundId");
  static_assert(static_cast<int>(SoundId::Horn) == 0 && static_cast<int>(SoundId::EngineStart) == 1 &&
                static_cast<int>(SoundId::EngineIdle) == 2 && static_cast<int>(SoundId::EngineDrive) == 3 &&
                static_cast<int>(SoundId::Siren) == 4 && static_cast<int>(SoundId::Beeper) == 5 &&
                static_cast<int>(SoundId::Sleepy) == 6,
                "table order must match SoundId");
  return table[static_cast<int>(id)];
}

}  // namespace sounds
