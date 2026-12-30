// =====================================================================
//  Cassette reel geometry (pure logic, PC-tested in ralph/tests/test_cassette_reels.cpp).
//  Tape is conserved: the supply reel's pack area plus the take-up reel's
//  pack area stays constant. Tape runs at a constant linear speed, so the
//  emptier reel (smaller radius) spins faster, as on a real deck.
// =====================================================================
#pragma once
#include <math.h>

struct CassetteReels {
  float hub_radius = 7.0f;
  float full_pack_radius = 18.0f;
  float tape_pixels_per_second = 14.0f;   // linear tape speed at normal play
  float supply_reel_angle = 0.0f;         // radians, left reel
  float takeup_reel_angle = 0.0f;         // radians, right reel

  static float clampPlayedFraction(float played_fraction) {
    if (!(played_fraction >= 0.0f)) return 0.0f;   // also catches NaN
    return played_fraction > 1.0f ? 1.0f : played_fraction;
  }
  float packRadiusForShare(float tape_share) const {
    float hub_area = hub_radius * hub_radius, full_area = full_pack_radius * full_pack_radius;
    return sqrtf(hub_area + tape_share * (full_area - hub_area));
  }
  float supplyRadius(float played_fraction) const { return packRadiusForShare(1.0f - clampPlayedFraction(played_fraction)); }
  float takeupRadius(float played_fraction) const { return packRadiusForShare(clampPlayedFraction(played_fraction)); }
  // radians per second; speed_multiplier is 1 for play, >1 winding, negative rewinding, 0 stopped
  float angularSpeed(float pack_radius, float speed_multiplier) const {
    return pack_radius > 0.0f ? tape_pixels_per_second * speed_multiplier / pack_radius : 0.0f;
  }
  // advance both reels by real elapsed time, not by frame count
  void advance(float elapsed_seconds, float played_fraction, float speed_multiplier) {
    const float full_turn = 6.2831853f;
    supply_reel_angle = fmodf(supply_reel_angle + angularSpeed(supplyRadius(played_fraction), speed_multiplier) * elapsed_seconds, full_turn);
    takeup_reel_angle = fmodf(takeup_reel_angle + angularSpeed(takeupRadius(played_fraction), speed_multiplier) * elapsed_seconds, full_turn);
  }
};
