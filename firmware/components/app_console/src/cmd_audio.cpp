#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "commands.hpp"
#include "hw/hw.hpp"
#include "sounds/sounds.hpp"

namespace app_console {
namespace {

struct SoundName {
  const char* name;
  logic::SoundId id;
};

constexpr SoundName kOneshots[] = {
    {"horn", logic::SoundId::Horn},     {"engine_start", logic::SoundId::EngineStart},
    {"siren", logic::SoundId::Siren},   {"beeper", logic::SoundId::Beeper},
    {"sleepy", logic::SoundId::Sleepy},
};

constexpr SoundName kLoops[] = {
    {"idle", logic::SoundId::EngineIdle},
    {"drive", logic::SoundId::EngineDrive},
};

const SoundName* find(const SoundName* begin, const SoundName* end, const char* name) {
  for (const SoundName* s = begin; s != end; ++s) {
    if (strcmp(s->name, name) == 0) return s;
  }
  return nullptr;
}

int cmd_play(int argc, char** argv) {
  const SoundName* s =
      argc == 2 ? find(std::begin(kOneshots), std::end(kOneshots), argv[1]) : nullptr;
  if (!s) {
    printf("usage: play horn|engine_start|siren|beeper|sleepy\n");
    return 1;
  }
  hw::audio_lock();
  ctx().mixer->play_oneshot(sounds::clip(s->id));
  hw::audio_unlock();
  printf("play=%s\n", s->name);
  return 0;
}

int cmd_loop(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "stop") == 0) {
    hw::audio_lock();
    ctx().mixer->stop_loop();
    hw::audio_unlock();
    printf("loop=stop\n");
    return 0;
  }
  const SoundName* s =
      (argc == 2 || argc == 3) ? find(std::begin(kLoops), std::end(kLoops), argv[1]) : nullptr;
  float rate = 1.0f;
  char* end = nullptr;
  if (s && argc == 3) {
    rate = strtof(argv[2], &end);
    if (end == argv[2] || *end != '\0') s = nullptr;
  }
  if (!s) {
    printf("usage: loop idle|drive|stop [rate]\n");
    return 1;
  }
  hw::audio_lock();
  ctx().mixer->play_loop(sounds::clip(s->id));
  ctx().mixer->set_loop_rate(rate);  // clamps to [0.5, 2.0]
  hw::audio_unlock();
  printf("loop=%s rate=%.2f\n", s->name, static_cast<double>(rate));
  return 0;
}

}  // namespace

void register_audio_commands() {
  add_command("play", "horn|engine_start|siren|beeper|sleepy", "Play a one-shot", cmd_play);
  add_command("loop", "idle|drive|stop [rate]", "Start or stop the engine loop", cmd_loop);
}

}  // namespace app_console
