#ifndef BMO_MOTION_H
#define BMO_MOTION_H

#include <cstdint>

#include "bmo_face.h"

// The face's own animation (blinks, glances, the thinking dart and dots), as plain functions of time
// so the host preview tool runs the same code. Design: docs/face-design.md in eridanilabs/bmo (the
// States table).
namespace bmo {

// xorshift32: small and seedable, so previews are reproducible.
class Random {
public:
    explicit Random(uint32_t seed) : state_(seed != 0 ? seed : 1) {}
    uint32_t Next();
    float Uniform(float lo, float hi);  // [lo, hi)
    bool Chance(float p);

private:
    uint32_t state_;
};

// What a state's face does on its own.
struct MotionOptions {
    bool blink = false;
    bool glance = false;
    bool bob = false;
    bool dart = false;  // eyes jump from side to side (thinking)
    bool dots = false;  // the dots overlay rises one dot at a time (thinking)
};

// The motion for a preset name (unknown names get the idle face, so they move like it).
MotionOptions MotionFor(const char* state);

// The motion for a state, layered over its preset face. Times are milliseconds from any fixed origin
// and must not go backwards.
class FaceMotion {
public:
    static constexpr uint32_t kBlinkClose = 70;
    static constexpr uint32_t kBlinkHold = 40;
    static constexpr uint32_t kBlinkOpen = 110;
    static constexpr uint32_t kBlinkLength = kBlinkClose + kBlinkHold + kBlinkOpen;
    static constexpr uint32_t kBlinkGapMin = 2500;
    static constexpr uint32_t kBlinkGapMax = 6000;
    static constexpr uint32_t kDoubleBlinkGap = 80;
    static constexpr float kDoubleBlinkChance = 0.15f;
    static constexpr uint32_t kGlanceGapMin = 7000;
    static constexpr uint32_t kGlanceGapMax = 14000;
    static constexpr uint32_t kGlanceOut = 250;
    static constexpr uint32_t kGlanceHoldMin = 800;
    static constexpr uint32_t kGlanceHoldMax = 1600;
    static constexpr uint32_t kGlanceBack = 300;
    static constexpr float kGlanceX = 20;
    static constexpr float kGlanceY = 10;
    static constexpr uint32_t kBobPeriod = 4500;
    static constexpr float kBobAmplitude = 2;
    static constexpr uint32_t kDartPeriod = 700;
    static constexpr uint32_t kDartMove = 160;
    static constexpr float kDartX = 18;
    static constexpr uint32_t kDotStep = 300;

    explicit FaceMotion(uint32_t seed = 1) : random_(seed) {}

    // Changes what moves, e.g. when the face's state changes. Motions that start now are scheduled
    // from `now`; ones that keep going carry on undisturbed.
    void SetOptions(const MotionOptions& options, uint32_t now);

    // Writes the motion at `now` over `face`: lowers both lids for a blink, adds the glance to
    // `look_x`/`look_y` and the bob (whole pixels, so a still face isn't redrawn) to `offset_y`,
    // moves `look_x` for the dart and sets `dots`.
    void Apply(uint32_t now, Face* face);

private:
    Random random_;
    MotionOptions options_;
    uint32_t blink_at_ = 0;  // start of the current or next blink
    bool double_blink_ = false;  // another blink follows the current one
    uint32_t glance_at_ = 0;  // start of the current or next glance
    uint32_t glance_hold_ = 0;
    float glance_x_ = 0;
    float glance_y_ = 0;
    uint32_t dart_since_ = 0;
    uint32_t dots_since_ = 0;

    void ScheduleBlink(uint32_t after);
    void ScheduleGlance(uint32_t after);
    float BlinkLid(uint32_t now);
    float GlanceAmount(uint32_t now);
};

}  // namespace bmo

#endif  // BMO_MOTION_H
