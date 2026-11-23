#include "logic/toy_controller.hpp"

#include <algorithm>

namespace logic {

namespace {
constexpr uint32_t kEngineStartMs = 1200;  // EngineStart clip length (Ruling R3)
constexpr uint32_t kEngineOffMs = 4000;
// Drive is left only after the speed has stayed below the threshold this long.
// MotionTracker reads 0 for up to 250 ms between sparse steps, so this must exceed that.
constexpr uint32_t kDriveDwellMs = 300;
constexpr uint32_t kSirenMs = 3000;
constexpr uint32_t kIdleTimeoutMs = 90000;
constexpr uint32_t kFadeMs = 2000;
constexpr uint32_t kLowBatterySleepMs = 5000;
constexpr uint32_t kGuardMs = 10000;
constexpr float kIdleGain = 0.7f;

bool elapsed(uint32_t now_ms, uint32_t t0, uint32_t dur) { return now_ms - t0 >= dur; }
// The later of two timestamps, wraparound-safe for spans under ~24 days.
uint32_t later(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) >= 0 ? a : b; }
}  // namespace

ToyController::ToyController(const Settings& s) : drive_threshold_hz_(s.drive_threshold_hz) {}

void ToyController::on_wake(WakeReason r, BatteryLevel b, uint32_t now_ms) {
  const float thr = drive_threshold_hz_;
  *this = ToyController(Settings{});
  drive_threshold_hz_ = thr;
  wake_ms_ = now_ms;
  activity_ms_ = now_ms;

  if (b == BatteryLevel::Cut) {
    go_to_sleep();
    return;
  }
  pending_.rails_on = true;
  if (b == BatteryLevel::Low) {
    state_ = ToyState::LowBattery;
    emit_oneshot(SoundId::Sleepy);
    pending_.beacon = BeaconMode::Dim;
    return;
  }
  state_ = ToyState::Awake;
  pending_.beacon = BeaconMode::Rotate;
  pending_.interior_on = true;
  guard_armed_ = (r == WakeReason::Touch);
}

void ToyController::on_tap(Zone z, uint32_t now_ms) {
  if (state_ != ToyState::Awake && state_ != ToyState::FadingOut) return;
  guard_armed_ = false;
  note_activity(now_ms);
  if (state_ == ToyState::FadingOut) cancel_fade();

  switch (z) {
    case Zone::Roof:
      emit_oneshot(SoundId::Horn);
      pending_.beacon = BeaconMode::Pulse;
      break;
    case Zone::BackLeft:
      pending_.interior_on = true;
      start_engine(now_ms);
      break;
    case Zone::BackRight:
      emit_oneshot(SoundId::Siren);
      pending_.beacon = BeaconMode::FastFlash;
      siren_pending_ = true;
      siren_ms_ = now_ms;
      break;
  }
}

void ToyController::on_motion(const MotionState& m, uint32_t) {
  if (state_ != ToyState::Awake && state_ != ToyState::FadingOut) return;
  if (m.last_motion_ms != seen_motion_ms_) {  // a new accepted wheel step
    seen_motion_ms_ = m.last_motion_ms;
    have_motion_ = true;
    guard_armed_ = false;
    note_activity(m.last_motion_ms);
    if (state_ == ToyState::FadingOut) cancel_fade();
  }
  if (m.reversing && !motion_.reversing) {
    emit_oneshot(SoundId::Beeper, true);
  } else if (!m.reversing && motion_.reversing && beeper_playing_) {
    pending_.oneshot.reset();
    pending_.oneshot_repeat = false;
    pending_.stop_oneshot = true;
    beeper_playing_ = false;
  }
  motion_ = m;
}

void ToyController::on_pickup(uint32_t) {
  if (state_ == ToyState::Awake) guard_armed_ = false;
}

void ToyController::on_battery(BatteryLevel b, uint32_t) {
  if (state_ == ToyState::Asleep) return;
  if (b == BatteryLevel::Cut) go_to_sleep();  // Low: no change until the next wake
}

Commands ToyController::tick(uint32_t now_ms) {
  switch (state_) {
    case ToyState::Asleep:
      break;
    case ToyState::LowBattery:
      if (elapsed(now_ms, wake_ms_, kLowBatterySleepMs)) go_to_sleep();
      break;
    case ToyState::FadingOut:
      if (keep_awake_) {
        cancel_fade();
        note_activity(now_ms);
      } else if (elapsed(now_ms, fade_ms_, kFadeMs)) {
        go_to_sleep();
      }
      break;
    case ToyState::Awake:
      if (keep_awake_) {
        note_activity(now_ms);
        guard_armed_ = false;
      }
      update_engine(now_ms);
      if (siren_pending_ && elapsed(now_ms, siren_ms_, kSirenMs)) {
        siren_pending_ = false;
        pending_.beacon = BeaconMode::Rotate;
      }
      if (guard_armed_ ? elapsed(now_ms, wake_ms_, kGuardMs) : elapsed(now_ms, activity_ms_, kIdleTimeoutMs)) {
        start_fade(now_ms);
      }
      break;
  }
  if (engine_ == Engine::Idle) {
    pending_.drive_rate = 1.0f;
    pending_.drive_gain = kIdleGain;
  } else if (engine_ == Engine::Drive) {
    const float rate = std::clamp(1.0f + 0.04f * (motion_.steps_per_s - drive_threshold_hz_), 1.0f, 1.6f);
    pending_.drive_rate = rate;
    pending_.drive_gain = kIdleGain + 0.5f * (rate - 1.0f);
  }
  Commands out = pending_;
  pending_ = Commands{};
  return out;
}

ToyState ToyController::state() const { return state_; }

void ToyController::emit_oneshot(SoundId s, bool repeat) {
  pending_.oneshot = s;
  pending_.oneshot_repeat = repeat;
  pending_.stop_oneshot = false;
  beeper_playing_ = (s == SoundId::Beeper);
}

// EngineStart now; the loop follows at the hand-off. A running loop is stopped
// so the start clip plays on its own and the hand-off restarts the loop cleanly.
void ToyController::start_engine(uint32_t now_ms) {
  if (engine_ == Engine::Idle || engine_ == Engine::Drive) pending_.loop = LoopCmd::Stop;
  emit_oneshot(SoundId::EngineStart);
  engine_ = Engine::Starting;
  engine_start_ms_ = now_ms;
}

LoopCmd ToyController::wanted_loop() const {
  const bool moving = motion_.direction != Direction::Stopped;
  return moving && motion_.steps_per_s >= drive_threshold_hz_ ? LoopCmd::Drive : LoopCmd::Idle;
}

void ToyController::update_engine(uint32_t now_ms) {
  const bool moving = motion_.direction != Direction::Stopped;
  switch (engine_) {
    case Engine::Stopped:
      if (moving) start_engine(now_ms);
      return;
    case Engine::Starting:
      if (!elapsed(now_ms, engine_start_ms_, kEngineStartMs)) return;
      engine_ref_ms_ = engine_start_ms_ + kEngineStartMs;
      if (have_motion_) engine_ref_ms_ = later(engine_ref_ms_, seen_motion_ms_);
      if (wanted_loop() == LoopCmd::Drive) {
        enter_drive();
      } else {
        pending_.loop = LoopCmd::Idle;
        engine_ = Engine::Idle;
      }
      return;
    case Engine::Idle:
    case Engine::Drive: {
      if (have_motion_) engine_ref_ms_ = later(engine_ref_ms_, seen_motion_ms_);
      if (!moving && elapsed(now_ms, engine_ref_ms_, kEngineOffMs)) {
        pending_.loop = LoopCmd::Stop;
        engine_ = Engine::Stopped;
        return;
      }
      const bool want_drive = wanted_loop() == LoopCmd::Drive;
      if (engine_ == Engine::Idle) {
        if (want_drive) enter_drive();
      } else if (want_drive) {
        low_pending_ = false;
      } else if (!low_pending_) {
        low_pending_ = true;
        low_since_ms_ = now_ms;
      } else if (elapsed(now_ms, low_since_ms_, kDriveDwellMs)) {
        pending_.loop = LoopCmd::Idle;
        engine_ = Engine::Idle;
      }
      return;
    }
  }
}

void ToyController::enter_drive() {
  pending_.loop = LoopCmd::Drive;
  engine_ = Engine::Drive;
  low_pending_ = false;
}

void ToyController::start_fade(uint32_t now_ms) {
  state_ = ToyState::FadingOut;
  fade_ms_ = now_ms;
  guard_armed_ = false;
  siren_pending_ = false;
  pending_.beacon = BeaconMode::FadeOut;
  if (engine_ != Engine::Stopped) {
    pending_.loop = LoopCmd::Stop;
    engine_ = Engine::Stopped;
  }
}

void ToyController::cancel_fade() {
  state_ = ToyState::Awake;
  pending_.beacon = BeaconMode::Rotate;
  pending_.interior_on = true;
}

void ToyController::go_to_sleep() {
  state_ = ToyState::Asleep;
  pending_ = Commands{};
  pending_.sleep = true;
  engine_ = Engine::Stopped;
  siren_pending_ = false;
}

void ToyController::note_activity(uint32_t t_ms) { activity_ms_ = later(activity_ms_, t_ms); }

}  // namespace logic
