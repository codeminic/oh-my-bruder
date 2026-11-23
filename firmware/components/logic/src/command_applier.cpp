#include "logic/command_applier.hpp"

namespace logic {

void CommandApplier::apply(const Commands& c, uint32_t now_ms, MixerPort& mixer, BeaconPort& beacon) {
  if (c.stop_oneshot) mixer.stop_oneshot();
  if (c.oneshot) mixer.play_oneshot(*c.oneshot, c.oneshot_repeat);

  switch (c.loop) {
    case LoopCmd::Keep:
      break;
    case LoopCmd::Idle:
      mixer.play_loop(SoundId::EngineIdle);
      loop_running_ = true;
      break;
    case LoopCmd::Drive:
      mixer.play_loop(SoundId::EngineDrive);
      loop_running_ = true;
      break;
    case LoopCmd::Stop:
      mixer.stop_loop();
      loop_running_ = false;
      break;
  }
  if (loop_running_) {
    mixer.set_loop_rate(c.drive_rate);
    mixer.set_loop_gain(c.drive_gain);
  }

  if (c.beacon) beacon.set_mode(*c.beacon, now_ms);
  if (c.interior_on) beacon.set_interior(*c.interior_on, now_ms);
}

}  // namespace logic
