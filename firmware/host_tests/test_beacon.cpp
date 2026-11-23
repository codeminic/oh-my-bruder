#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "logic/beacon.hpp"
#include "logic/settings.hpp"

using logic::BeaconMode;
using logic::BeaconRenderer;
using logic::kMaxBeaconBrightness;
using logic::kMaxInteriorBrightness;
using logic::kNumPixels;
using logic::kRingPixels;
using logic::Rgb;

namespace {
BeaconRenderer make() { return BeaconRenderer(kMaxBeaconBrightness, kMaxInteriorBrightness); }

size_t head_of(const Rgb* px) {
  size_t best = 0;
  for (size_t i = 1; i < kRingPixels; ++i)
    if (px[i].r > px[best].r) best = i;
  return best;
}
bool ring_off(const Rgb* px) {
  for (size_t i = 0; i < kRingPixels; ++i)
    if (px[i].r || px[i].g || px[i].b) return false;
  return true;
}
int ring_sum(const Rgb* px) {
  int s = 0;
  for (size_t i = 0; i < kRingPixels; ++i) s += px[i].r + px[i].g + px[i].b;
  return s;
}
}  // namespace

TEST(Beacon, StartsOff) {
  auto b = make();
  Rgb px[kNumPixels];
  b.render(0, px);
  EXPECT_EQ(b.mode(0), BeaconMode::Off);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
}

TEST(Beacon, NoChannelExceedsCaps) {
  const BeaconMode modes[] = {BeaconMode::Off,   BeaconMode::Rotate, BeaconMode::FastFlash,
                              BeaconMode::Pulse, BeaconMode::Dim,    BeaconMode::FadeOut};
  for (BeaconMode m : modes) {
    auto b = make();
    b.set_interior(true, 0);
    b.set_mode(m, 0);
    for (uint32_t t = 0; t <= 5000; t += 7) {
      Rgb px[kNumPixels];
      b.render(t, px);
      for (size_t i = 0; i < kRingPixels; ++i) {
        EXPECT_LE(px[i].r, 63) << "mode " << int(m) << " t " << t;
        EXPECT_LE(px[i].g, 63);
        EXPECT_LE(px[i].b, 63);
      }
      EXPECT_LE(px[6].r, 25);
      EXPECT_LE(px[6].g, 25);
      EXPECT_LE(px[6].b, 25);
    }
  }
}

TEST(Beacon, RotateColoursAtT0) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 0);
  Rgb px[kNumPixels];
  b.render(0, px);
  // head pixel 0 at 70% of cap, amber (255,100,0): floor(255*.7*.25)=44, floor(100*.7*.25)=17
  EXPECT_EQ(px[0].r, 44);
  EXPECT_EQ(px[0].g, 17);
  EXPECT_EQ(px[0].b, 0);
  // tail trails against the direction of rotation: pixel 5, 4, 3 hold 35%, 12%, 0 of the cap
  EXPECT_EQ(px[5].r, 22);  // floor(255*.35*.25)=22
  EXPECT_EQ(px[4].r, 7);   // floor(255*.12*.25)=7
  EXPECT_EQ(px[3].r, 0);
  EXPECT_EQ(px[1].r, 0);  // nothing ahead of the head
  EXPECT_EQ(px[2].r, 0);
}

TEST(Beacon, RotateHeadAdvancesAt1_2Hz) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 0);
  Rgb px[kNumPixels];
  b.render(0, px);
  EXPECT_EQ(head_of(px), 0u);
  b.render(139, px);  // 1000 / (1.2 * 6) = 138.9 ms per pixel
  EXPECT_EQ(head_of(px), 1u);
  b.render(278, px);
  EXPECT_EQ(head_of(px), 2u);
  b.render(5000, px);  // 36 px = 6 full turns
  EXPECT_EQ(head_of(px), 0u);
  b.render(5139, px);
  EXPECT_EQ(head_of(px), 1u);
}

TEST(Beacon, RotationUsesAbsoluteTime) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 139);  // set mid-run: head is not reset
  Rgb px[kNumPixels];
  b.render(139, px);
  EXPECT_EQ(head_of(px), 1u);
}

TEST(Beacon, FastFlashNeverFasterThan3Hz) {
  auto b = make();
  b.set_mode(BeaconMode::FastFlash, 0);
  bool prev_on = false;
  bool seen_on = false, seen_off = false;
  int last_rise = -1;
  for (uint32_t t = 0; t <= 5000; ++t) {
    Rgb px[kNumPixels];
    b.render(t, px);
    const bool on = px[0].r != 0;
    for (size_t i = 1; i < kRingPixels; ++i) EXPECT_EQ(px[i].r != 0, on) << "all ring pixels agree, t=" << t;
    (on ? seen_on : seen_off) = true;
    if (on && !prev_on) {
      if (last_rise >= 0) EXPECT_GE(static_cast<int>(t) - last_rise, 333) << "t=" << t;
      last_rise = static_cast<int>(t);
    }
    prev_on = on;
  }
  EXPECT_TRUE(seen_on);
  EXPECT_TRUE(seen_off);
}

TEST(Beacon, FastFlashHasHalfDuty) {
  auto b = make();
  b.set_mode(BeaconMode::FastFlash, 0);
  int on_ms = 0;
  for (uint32_t t = 0; t < 3000; ++t) {
    Rgb px[kNumPixels];
    b.render(t, px);
    on_ms += px[0].r != 0;
  }
  EXPECT_EQ(on_ms, 1500);
}

TEST(Beacon, PulseUsesFullCapThenRevertsToRotateAfter1s) {
  auto b = make();
  b.set_mode(BeaconMode::Pulse, 0);
  Rgb px[kNumPixels];
  b.render(0, px);
  EXPECT_EQ(b.mode(0), BeaconMode::Pulse);
  EXPECT_EQ(px[0].r, 63);  // 100% of cap: floor(255*.25)
  EXPECT_EQ(px[0].g, 25);
  EXPECT_EQ(b.mode(999), BeaconMode::Pulse);
  EXPECT_EQ(b.mode(1000), BeaconMode::Rotate);
  // Same rotation phase as Rotate: at t=5000 the head is pixel 0, now at 70%.
  b.render(5000, px);
  EXPECT_EQ(b.mode(5000), BeaconMode::Rotate);
  EXPECT_EQ(head_of(px), 0u);
  EXPECT_EQ(px[0].r, 44);
}

TEST(Beacon, PulseHeadFollowsSameRotationAsRotate) {
  auto b = make();
  b.set_mode(BeaconMode::Pulse, 0);
  Rgb px[kNumPixels];
  b.render(139, px);
  EXPECT_EQ(head_of(px), 1u);
}

TEST(Beacon, DimIsStaticAt30PercentOfCap) {
  auto b = make();
  b.set_mode(BeaconMode::Dim, 0);
  for (uint32_t t : {0u, 139u, 1234u, 99999u}) {
    Rgb px[kNumPixels];
    b.render(t, px);
    for (size_t i = 0; i < kRingPixels; ++i) {
      EXPECT_EQ(px[i].r, 19) << "floor(255*.3*.25)";
      EXPECT_EQ(px[i].g, 7) << "floor(100*.3*.25)";
      EXPECT_EQ(px[i].b, 0);
    }
  }
}

TEST(Beacon, OffIsDark) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 0);
  b.set_mode(BeaconMode::Off, 100);
  Rgb px[kNumPixels];
  b.render(200, px);
  EXPECT_TRUE(ring_off(px));
}

TEST(Beacon, FadeOutReachesOffAt2s) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Rotate, 0);
  Rgb px[kNumPixels];
  b.render(1000, px);  // interior fully on
  EXPECT_EQ(px[6].r, 25);
  b.set_mode(BeaconMode::FadeOut, 1000);
  EXPECT_EQ(b.mode(1000), BeaconMode::FadeOut);
  EXPECT_EQ(b.mode(2999), BeaconMode::FadeOut);
  EXPECT_EQ(b.mode(3000), BeaconMode::Off);
  b.render(3000, px);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
  b.render(9000, px);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
  EXPECT_EQ(b.mode(9000), BeaconMode::Off);
}

TEST(Beacon, FadeOutStartsFromCurrentLookAndDecreasesLinearly) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Dim, 0);
  Rgb before[kNumPixels], px[kNumPixels];
  b.render(1000, before);
  b.set_mode(BeaconMode::FadeOut, 1000);
  b.render(1000, px);
  for (size_t i = 0; i < kNumPixels; ++i) {
    EXPECT_EQ(px[i].r, before[i].r);
    EXPECT_EQ(px[i].g, before[i].g);
    EXPECT_EQ(px[i].b, before[i].b);
  }
  b.render(2000, px);  // half way: Dim 19/7/0 -> 9/3/0, interior 25/14/4 -> 12/7/2
  EXPECT_EQ(px[0].r, 9);
  EXPECT_EQ(px[0].g, 3);
  EXPECT_EQ(px[6].r, 12);
  EXPECT_EQ(px[6].g, 7);
  EXPECT_EQ(px[6].b, 2);
  int prev = 1 << 30;
  for (uint32_t t = 1000; t <= 3000; t += 50) {
    b.render(t, px);
    int s = ring_sum(px) + px[6].r + px[6].g + px[6].b;
    EXPECT_LE(s, prev) << t;
    prev = s;
  }
}

TEST(Beacon, FadeOutKeepsRotating) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 0);
  b.set_mode(BeaconMode::FadeOut, 100);
  Rgb px[kNumPixels];
  b.render(300, px);  // phase 2.16 -> head pixel 2, still visible
  EXPECT_FALSE(ring_off(px));
  EXPECT_EQ(head_of(px), 2u);
}

TEST(Beacon, FadeOutFromOffStaysDark) {
  auto b = make();
  b.set_mode(BeaconMode::FadeOut, 0);
  Rgb px[kNumPixels];
  b.render(500, px);
  EXPECT_TRUE(ring_off(px));
}

TEST(Beacon, InteriorFadesIn500ms) {
  auto b = make();
  b.set_interior(true, 1000);
  Rgb px[kNumPixels];
  b.render(1000, px);
  EXPECT_EQ(px[6].r, 0);
  EXPECT_EQ(px[6].g, 0);
  EXPECT_EQ(px[6].b, 0);
  b.render(1250, px);  // half way: 12.75, 7.0, 2.0 floored
  EXPECT_EQ(px[6].r, 12);
  EXPECT_EQ(px[6].g, 7);
  EXPECT_EQ(px[6].b, 2);
  b.render(1500, px);
  EXPECT_EQ(px[6].r, 25);
  EXPECT_EQ(px[6].g, 14);
  EXPECT_EQ(px[6].b, 4);
  b.render(5000, px);
  EXPECT_EQ(px[6].r, 25);
}

TEST(Beacon, InteriorFadesOutFromWhereItIs) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_interior(false, 250);  // reverses at 50%
  Rgb px[kNumPixels];
  b.render(250, px);
  EXPECT_EQ(px[6].r, 12);
  b.render(500, px);  // 25 % after another 250 ms
  EXPECT_EQ(px[6].r, 6);
  EXPECT_EQ(px[6].g, 3);
  b.render(750, px);  // full-range fade would take 500 ms; from 50 % it ends 250 ms later
  EXPECT_EQ(px[6].r, 0);
  EXPECT_EQ(px[6].g, 0);
}

TEST(Beacon, InteriorIsIndependentOfRingMode) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::FastFlash, 0);
  for (uint32_t t = 500; t < 1000; t += 13) {
    Rgb px[kNumPixels];
    b.render(t, px);
    EXPECT_EQ(px[6].r, 25);
  }
}

TEST(Beacon, ModeSurvivesTimeWrap) {
  auto b = make();
  b.set_mode(BeaconMode::Pulse, 0xFFFFFF00u);
  EXPECT_EQ(b.mode(0xFFFFFF00u + 999u), BeaconMode::Pulse);
  EXPECT_EQ(b.mode(0x000002E7u), BeaconMode::Pulse);   // 0xFFFFFF00 + 999 wraps to 0x2E7
  EXPECT_EQ(b.mode(0x000002E8u), BeaconMode::Rotate);
}

namespace {
// FadeOut at t=1000 with the interior on, a request at t=1500, cancel at t=2000.
Rgb cancel_fade_with_request(bool request_on, bool request_before_cancel) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Rotate, 0);
  b.set_mode(BeaconMode::FadeOut, 1000);
  if (request_before_cancel) b.set_interior(request_on, 1500);
  b.set_mode(BeaconMode::Rotate, 2000);
  if (!request_before_cancel) b.set_interior(request_on, 2000);
  EXPECT_EQ(b.mode(2000), BeaconMode::Rotate);
  Rgb px[kNumPixels];
  b.render(2600, px);  // > 500 ms after the last request
  EXPECT_EQ(b.mode(2600), BeaconMode::Rotate);
  return px[6];
}
}  // namespace

TEST(Beacon, InteriorOffRequestDuringFadeSurvivesCancelInEitherOrder) {
  for (bool before : {true, false}) {
    Rgb i = cancel_fade_with_request(false, before);
    EXPECT_EQ(i.r, 0) << before;
    EXPECT_EQ(i.g, 0);
    EXPECT_EQ(i.b, 0);
  }
}

TEST(Beacon, InteriorOnRequestDuringFadeSurvivesCancelInEitherOrder) {
  for (bool before : {true, false}) {
    auto b = make();
    b.set_mode(BeaconMode::Rotate, 0);
    b.set_mode(BeaconMode::FadeOut, 1000);
    if (before) b.set_interior(true, 1500);
    b.set_mode(BeaconMode::Rotate, 2000);
    if (!before) b.set_interior(true, 2000);
    Rgb px[kNumPixels];
    b.render(2600, px);
    EXPECT_EQ(b.mode(2600), BeaconMode::Rotate);
    EXPECT_EQ(px[6].r, 25) << before;
    EXPECT_EQ(px[6].g, 14);
    EXPECT_EQ(px[6].b, 4);
  }
}

TEST(Beacon, InteriorRequestDuringFadeIsInvisibleUntilCancelled) {
  auto b = make();
  b.set_mode(BeaconMode::Rotate, 0);
  b.set_mode(BeaconMode::FadeOut, 1000);
  b.set_interior(true, 1200);
  Rgb px[kNumPixels];
  b.render(1800, px);
  EXPECT_EQ(px[6].r, 0);
}

TEST(Beacon, FadeWithInteriorRequestsStillEndsAllOff) {
  auto b = make();
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Rotate, 0);
  b.set_mode(BeaconMode::FadeOut, 1000);
  b.set_interior(false, 1200);
  b.set_interior(true, 1800);
  Rgb px[kNumPixels];
  b.render(3000, px);
  EXPECT_EQ(b.mode(3000), BeaconMode::Off);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
  b.render(9000, px);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
}

namespace {
// Summed red channel of the ring over 1 s at 7 ms steps; returns max - min.
int ring_red_spread(BeaconMode m) {
  auto b = make();
  b.set_mode(m, 0);
  int lo = 1 << 30, hi = -1;
  for (uint32_t t = 0; t < 1000; t += 7) {
    Rgb px[kNumPixels];
    b.render(t, px);
    if (b.mode(t) != m) break;  // Pulse reverts after 1 s
    int s = 0;
    for (size_t i = 0; i < kRingPixels; ++i) s += px[i].r;
    lo = std::min(lo, s);
    hi = std::max(hi, s);
  }
  return hi - lo;
}
}  // namespace

// The ring total must not flicker as the head moves (a 7.2 Hz sawtooth would
// break "nothing above 3 Hz at full contrast"). Only floor quantisation remains:
// at most 1 LSB per pixel.
TEST(Beacon, RotateRingTotalIsConstant) { EXPECT_LE(ring_red_spread(BeaconMode::Rotate), 3); }
TEST(Beacon, PulseRingTotalIsConstant) { EXPECT_LE(ring_red_spread(BeaconMode::Pulse), 3); }

TEST(Beacon, CapsAreClampedToCompileTimeMaxima) {
  BeaconRenderer b(1.0f, 1.0f);
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Pulse, 0);
  Rgb px[kNumPixels];
  b.render(0, px);
  int max_ring = 0;
  for (size_t i = 0; i < kRingPixels; ++i) max_ring = std::max<int>(max_ring, px[i].r);
  EXPECT_EQ(max_ring, 63);
  b.set_mode(BeaconMode::Dim, 600);
  b.render(600, px);
  EXPECT_EQ(px[6].r, 25);
}

TEST(Beacon, NegativeAndNanCapsAreDark) {
  BeaconRenderer b(-1.0f, std::nanf(""));
  b.set_interior(true, 0);
  b.set_mode(BeaconMode::Dim, 0);
  Rgb px[kNumPixels];
  b.render(600, px);
  for (const Rgb& p : px) EXPECT_TRUE(p.r == 0 && p.g == 0 && p.b == 0);
}
