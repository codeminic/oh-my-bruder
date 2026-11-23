#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <vector>

#include "logic/mixer.hpp"
#include "logic/settings.hpp"

using logic::Clip;
using logic::kMaxVolume;
using logic::Mixer;

namespace {
std::vector<int16_t> render(Mixer& m, size_t n) {
  std::vector<int16_t> out(n, 12345);  // poison: render must overwrite every sample
  m.render(out.data(), n);
  return out;
}
std::vector<int16_t> constant(int16_t v, size_t n) { return std::vector<int16_t>(n, v); }
std::vector<int16_t> ramp(int16_t step, size_t n) {
  std::vector<int16_t> d(n);
  for (size_t i = 0; i < n; ++i) d[i] = static_cast<int16_t>(step * static_cast<int>(i));
  return d;
}
}  // namespace

TEST(Mixer, SilentWhenIdle) {
  Mixer m;
  for (int16_t s : render(m, 256)) EXPECT_EQ(s, 0);
  EXPECT_FALSE(m.oneshot_active());
}

TEST(Mixer, OneshotPlaysScaledThenSilence) {
  Mixer m;
  m.set_volume(0.5f);
  auto d = constant(1000, 100);
  m.play_oneshot(Clip{d.data(), d.size()});
  EXPECT_TRUE(m.oneshot_active());
  auto out = render(m, 150);
  for (size_t i = 0; i < 100; ++i) EXPECT_EQ(out[i], 500) << i;
  for (size_t i = 100; i < 150; ++i) EXPECT_EQ(out[i], 0) << i;
  EXPECT_FALSE(m.oneshot_active());
}

TEST(Mixer, OneshotEndingExactlyAtBufferEndIsInactive) {
  Mixer m;
  auto d = constant(1000, 100);
  m.play_oneshot(Clip{d.data(), d.size()});
  render(m, 100);
  EXPECT_FALSE(m.oneshot_active());
}

TEST(Mixer, VolumeIsClampedToCompileTimeMax) {
  Mixer m;
  m.set_volume(1.0f);  // clamps to kMaxVolume = 0.5
  auto d = constant(1000, 8);
  m.play_oneshot(Clip{d.data(), d.size()});
  for (int16_t s : render(m, 8)) EXPECT_EQ(s, 500);
  m.set_volume(-1.0f);  // clamps to 0
  m.play_oneshot(Clip{d.data(), d.size()});
  for (int16_t s : render(m, 8)) EXPECT_EQ(s, 0);
}

TEST(Mixer, LoopWrapsWithoutGap) {
  Mixer m;
  m.set_volume(0.5f);
  auto d = ramp(100, 10);  // 0,100,...,900
  m.play_loop(Clip{d.data(), d.size()});
  auto out = render(m, 25);
  for (size_t i = 0; i < 25; ++i) EXPECT_EQ(out[i], 50 * static_cast<int>(i % 10)) << i;
  // Phase continues across render calls.
  auto more = render(m, 5);
  for (size_t i = 0; i < 5; ++i) EXPECT_EQ(more[i], 50 * static_cast<int>((25 + i) % 10)) << i;
}

TEST(Mixer, RateTwoSkipsEverySecondSample) {
  Mixer m;
  m.set_volume(0.5f);
  auto d = ramp(200, 10);  // 0,200,...,1800
  m.play_loop(Clip{d.data(), d.size()}, 2.0f);
  auto out = render(m, 10);
  for (size_t i = 0; i < 10; ++i) EXPECT_EQ(out[i], 100 * static_cast<int>((2 * i) % 10)) << i;  // 0.5 * 200 * (2i mod 10)
}

TEST(Mixer, HalfRateInterpolatesLinearly) {
  Mixer m;
  m.set_volume(0.5f);
  std::vector<int16_t> d = {0, 1000};
  m.play_loop(Clip{d.data(), d.size()}, 0.5f);
  auto out = render(m, 5);
  const int16_t expect[5] = {0, 250, 500, 250, 0};  // wraps 1000 -> 0
  for (size_t i = 0; i < 5; ++i) EXPECT_EQ(out[i], expect[i]) << i;
}

TEST(Mixer, LoopRateIsClamped) {
  Mixer m;
  m.set_volume(0.5f);
  auto d = ramp(200, 10);
  m.play_loop(Clip{d.data(), d.size()}, 8.0f);  // clamps to 2.0
  auto out = render(m, 3);
  EXPECT_EQ(out[0], 0);
  EXPECT_EQ(out[1], 200);  // samples 0, 2, 4 of the ramp, * 0.5
  EXPECT_EQ(out[2], 400);
  m.play_loop(Clip{d.data(), d.size()}, 0.0f);  // clamps to 0.5
  m.set_loop_rate(0.1f);
  out = render(m, 3);
  EXPECT_EQ(out[0], 0);
  EXPECT_EQ(out[1], 50);   // 100 * 0.5
  EXPECT_EQ(out[2], 100);  // 200 * 0.5
}

TEST(Mixer, PlayLoopRestartsFromZero) {
  Mixer m;
  m.set_volume(0.5f);
  auto d = ramp(100, 10);
  m.play_loop(Clip{d.data(), d.size()});
  render(m, 7);
  m.play_loop(Clip{d.data(), d.size()});
  EXPECT_EQ(render(m, 1)[0], 0);
}

TEST(Mixer, StopLoopSilences) {
  Mixer m;
  auto d = constant(1000, 10);
  m.play_loop(Clip{d.data(), d.size()});
  render(m, 5);
  m.stop_loop();
  for (int16_t s : render(m, 20)) EXPECT_EQ(s, 0);
}

TEST(Mixer, LoopGainScalesLoopOnly) {
  Mixer m;
  m.set_volume(0.5f);
  auto loop = constant(1000, 10);
  auto shot = constant(200, 10);
  m.play_loop(Clip{loop.data(), loop.size()});
  m.set_loop_gain(0.5f);
  for (int16_t s : render(m, 10)) EXPECT_EQ(s, 250);  // 1000*0.5*0.5
  m.play_oneshot(Clip{shot.data(), shot.size()});
  // (1000*0.5*0.4 + 200) * 0.5 = 200: loop halved, one-shot unscaled
  for (int16_t s : render(m, 10)) EXPECT_EQ(s, 200);
  m.set_loop_gain(7.0f);  // clamps to 1
  for (int16_t s : render(m, 4)) EXPECT_EQ(s, 500);
}

TEST(Mixer, LoopDuckedTo40PercentDuringOneshot) {
  Mixer m;
  m.set_volume(0.5f);
  auto loop = constant(1000, 10);
  auto shot = constant(0, 50);
  m.play_loop(Clip{loop.data(), loop.size()});
  m.play_oneshot(Clip{shot.data(), shot.size()});
  auto out = render(m, 60);
  for (size_t i = 0; i < 50; ++i) EXPECT_EQ(out[i], 200) << i;  // 1000*0.4*0.5
  for (size_t i = 50; i < 60; ++i) EXPECT_EQ(out[i], 500) << i;  // restored
}

TEST(Mixer, NewOneshotReplacesCurrent) {
  Mixer m;
  m.set_volume(0.5f);
  auto a = constant(1000, 100);
  auto b = constant(2000, 100);
  m.play_oneshot(Clip{a.data(), a.size()});
  for (int16_t s : render(m, 10)) EXPECT_EQ(s, 500);
  m.play_oneshot(Clip{b.data(), b.size()});
  auto out = render(m, 100);
  for (size_t i = 0; i < 100; ++i) EXPECT_EQ(out[i], 1000) << i;  // B from its start, full length
  EXPECT_FALSE(m.oneshot_active());
}

TEST(Mixer, RepeatingOneshotLoopsUntilStopped) {
  Mixer m;
  m.set_volume(0.5f);
  std::vector<int16_t> d = {100, 200, 300, 400};
  m.play_oneshot(Clip{d.data(), d.size()}, true);
  auto out = render(m, 10);
  for (size_t i = 0; i < 10; ++i) EXPECT_EQ(out[i], d[i % 4] / 2) << i;
  EXPECT_TRUE(m.oneshot_active());
  m.stop_oneshot();
  EXPECT_FALSE(m.oneshot_active());
  for (int16_t s : render(m, 8)) EXPECT_EQ(s, 0);
}

TEST(Mixer, RepeatingOneshotStillDucksLoop) {
  Mixer m;
  m.set_volume(0.5f);
  auto loop = constant(1000, 10);
  auto shot = constant(0, 4);
  m.play_loop(Clip{loop.data(), loop.size()});
  m.play_oneshot(Clip{shot.data(), shot.size()}, true);
  for (int16_t s : render(m, 20)) EXPECT_EQ(s, 200);
  m.stop_oneshot();
  for (int16_t s : render(m, 5)) EXPECT_EQ(s, 500);
}

TEST(Mixer, NeverExceedsCapOnFullScaleInput) {
  Mixer m;
  m.set_volume(1.0f);
  auto loop = constant(32767, 64);
  auto neg = constant(-32768, 64);
  m.play_loop(Clip{loop.data(), loop.size()});
  m.play_oneshot(Clip{loop.data(), loop.size()}, true);
  const double bound = 32767.0 * kMaxVolume * 1.4;
  for (int16_t s : render(m, 256)) {
    EXPECT_GT(s, 0);  // no wrap to negative
    EXPECT_LE(std::abs(static_cast<int>(s)), bound);
  }
  m.play_loop(Clip{neg.data(), neg.size()});
  m.play_oneshot(Clip{neg.data(), neg.size()}, true);
  for (int16_t s : render(m, 256)) {
    EXPECT_LT(s, 0);
    EXPECT_LE(std::abs(static_cast<int>(s)), 32768.0 * kMaxVolume * 1.4);
  }
}
