#ifndef BMO_MOTION_H
#define BMO_MOTION_H

#include <cstdint>

#include "bmo_face.h"

// The face's own animation (blinks, glances, the thinking dart and dots, ...), as plain functions of time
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
    bool level = false;  // the level bars follow the mic (listening)
    bool question = false;  // the "?" bobs and rocks (questioning)
    bool shake = false;  // the face shakes once when the state starts (error)
    bool sweep = false;  // eyes sweep from side to side (connecting)
};

// The face `p` (0..1) of the way from `from` to `to`: numbers ease across; a different eye or mouth
// shape squashes flat by the middle, swaps, and grows back; other switches happen at the middle.
Face Blend(const Face& from, const Face& to, float p);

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
    static constexpr float kLevelAttack = 50;   // ms time constants
    static constexpr float kLevelRelease = 150;
    static constexpr float kLevelSteps = 28;  // the middle bar's height range, so 1 px per step
    static constexpr uint32_t kPulsePeriod = 1200;
    static constexpr float kPulseLevel = 0.15f;
    static constexpr uint32_t kHeardNodDown = 120;
    static constexpr uint32_t kHeardNodUp = 200;
    static constexpr uint32_t kHeardLength = 450;
    static constexpr float kHeardNod = 10;
    static constexpr uint32_t kQuestionPeriod = 1200;
    static constexpr float kQuestionBob = 6;
    static constexpr float kQuestionTilt = 8;
    static constexpr uint32_t kShakeSwing = 60;  // three swings: +8, -8, +8 px and back
    static constexpr uint32_t kShakeLength = 3 * kShakeSwing;
    static constexpr float kShakeX = 8;
    static constexpr uint32_t kSweepPeriod = 1600;
    static constexpr float kSweepX = 20;
    static constexpr uint32_t kHeardEyesBack = 130;  // the end of the nod, back to the state
    static constexpr uint32_t kTransitionLength = 180;
    static constexpr uint32_t kSlowTransitionLength = 300;  // into or out of sad
    static constexpr uint32_t kWakeDelay = 300;
    static constexpr uint32_t kWakeOpen = 400;
    static constexpr uint32_t kWakeBlink = 250;  // after the eyes are open

    explicit FaceMotion(uint32_t seed = 1) : random_(seed) {}

    // Changes what moves, e.g. when the face's state changes. Motions that start now are scheduled
    // from `now`; ones that keep going carry on undisturbed.
    void SetOptions(const MotionOptions& options, uint32_t now);

    // The mic level, 0..1, as often as it's known; the bars follow it smoothed.
    void SetInputLevel(float level) { level_target_ = level; }

    // Plays the heard nod from `now`: happy eyes and a big smile over the face for kHeardLength.
    void StartHeard(uint32_t now);

    // Eases from `from` (the face last shown) to the new state's face over `length`.
    void StartTransition(const Face& from, uint32_t now, uint32_t length);

    // Wakes up from `now`: eyes shut, then they open and blink once (the device starting).
    void StartWake(uint32_t now);

    // Writes the motion at `now` over `face`: lowers both lids for a blink, adds the glance to
    // `look_x`/`look_y` and the bob (whole pixels, so a still face isn't redrawn) to `offset_y`,
    // moves `look_x` for the dart and sweep, sets `dots`, `level` and the "?"'s
    // `mark_dy`/`mark_angle`, adds the shake to `offset_x`, closes the lids while waking, blends in
    // from the previous state during a transition, and plays the heard nod.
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
    float level_target_ = 0;
    float level_ = 0;
    uint32_t level_at_ = 0;  // when level_ was last brought up to date
    uint32_t heard_at_ = 0;
    bool heard_ = false;
    uint32_t shake_at_ = 0;
    bool shaking_ = false;
    uint32_t sweep_since_ = 0;
    Face from_;  // the transition's start
    uint32_t transition_at_ = 0;
    uint32_t transition_length_ = 0;
    bool transitioning_ = false;
    uint32_t wake_at_ = 0;
    bool waking_ = false;

    void ScheduleBlink(uint32_t after);
    void ScheduleGlance(uint32_t after);
    float BlinkLid(uint32_t now);
    float GlanceAmount(uint32_t now);
};

}  // namespace bmo

#endif  // BMO_MOTION_H
