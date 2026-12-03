#include "bmo_motion.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bmo {

namespace {

constexpr float kPi = 3.14159265f;

// True once `now` has reached `at`, across the 49-day wrap of a millisecond tick.
bool Reached(uint32_t now, uint32_t at) { return static_cast<int32_t>(now - at) >= 0; }

float Ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// 0 -> 1 over `out`, held for `hold`, back to 0 over `back`; `t` from the start.
float Envelope(uint32_t t, uint32_t out, uint32_t hold, uint32_t back) {
    if (t < out) return Ease(static_cast<float>(t) / out);
    if (t < out + hold) return 1;
    return 1 - Ease(static_cast<float>(t - out - hold) / back);
}

// The shake's sideways offset `t` ms in: 0 -> +8 over half a swing, then a whole swing to -8, one
// back to +8, and half a swing to rest.
float ShakeX(uint32_t t) {
    constexpr uint32_t s = FaceMotion::kShakeSwing;
    constexpr float x = FaceMotion::kShakeX;
    const uint32_t at[] = {0, s / 2, s * 3 / 2, s * 5 / 2, s * 3};
    const float to[] = {0, x, -x, x, 0};
    for (int i = 1; i < 5; i++) {
        if (t < at[i]) {
            return to[i - 1] + (to[i] - to[i - 1]) * (t - at[i - 1]) / (at[i] - at[i - 1]);
        }
    }
    return 0;
}

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

constexpr float kSquashMin = 0.1f;  // a 46 px eye is about 4 px high at the swap

// The squash for a change of shape `p` of the way through: flat by the middle, back by the end.
float SquashAt(float p) {
    return p < 0.5f ? Lerp(1, kSquashMin, Ease(2 * p)) : Lerp(kSquashMin, 1, Ease(2 * p - 1));
}

Eye BlendEye(const Eye& a, const Eye& b, float p) {
    if (a.shape != b.shape) {
        Eye e = p < 0.5f ? a : b;
        e.squash *= SquashAt(p);
        return e;
    }
    const float t = Ease(p);
    Eye e = b;
    e.w = Lerp(a.w, b.w, t);
    e.h = Lerp(a.h, b.h, t);
    e.lid = Lerp(a.lid, b.lid, t);
    e.tilt = Lerp(a.tilt, b.tilt, t);
    e.squash = Lerp(a.squash, b.squash, t);
    return e;
}

Brow BlendBrow(const Brow& a, const Brow& b, float p) {
    if (a.shown != b.shown) {
        return p < 0.5f ? a : b;
    }
    const float t = Ease(p);
    Brow r = b;
    r.dy = Lerp(a.dy, b.dy, t);
    r.angle = Lerp(a.angle, b.angle, t);
    r.w = Lerp(a.w, b.w, t);
    return r;
}

}  // namespace

Face Blend(const Face& a, const Face& b, float p) {
    p = std::clamp(p, 0.0f, 1.0f);
    const float t = Ease(p);
    Face f = p < 0.5f ? a : b;  // the overlay and its motion, cheeks, and a changing mouth shape
    f.left = BlendEye(a.left, b.left, p);
    f.right = BlendEye(a.right, b.right, p);
    f.left_brow = BlendBrow(a.left_brow, b.left_brow, p);
    f.right_brow = BlendBrow(a.right_brow, b.right_brow, p);
    f.look_x = Lerp(a.look_x, b.look_x, t);
    f.look_y = Lerp(a.look_y, b.look_y, t);
    f.offset_x = Lerp(a.offset_x, b.offset_x, t);
    f.offset_y = Lerp(a.offset_y, b.offset_y, t);
    if (a.mouth != b.mouth) {
        f.mouth_squash *= SquashAt(p);
    } else {
        f.mouth_w = Lerp(a.mouth_w, b.mouth_w, t);
        f.curve = Lerp(a.curve, b.curve, t);
        f.open = Lerp(a.open, b.open, t);
        f.mouth_dx = Lerp(a.mouth_dx, b.mouth_dx, t);
        f.mouth_squash = Lerp(a.mouth_squash, b.mouth_squash, t);
    }
    return f;
}

uint32_t Random::Next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_;
}

float Random::Uniform(float lo, float hi) {
    return lo + (hi - lo) * static_cast<float>(Next() >> 8) / 16777216.0f;
}

bool Random::Chance(float p) { return Uniform(0, 1) < p; }

MotionOptions MotionFor(const char* state) {
    if (std::strcmp(state, "sleepy") == 0) {
        return {};  // eyes shut, the z's are the motion
    }
    if (std::strcmp(state, "thinking") == 0) {
        return {.blink = true, .dart = true, .dots = true};
    }
    if (std::strcmp(state, "listening") == 0) {
        return {.blink = true, .level = true};
    }
    if (std::strcmp(state, "questioning") == 0) {
        return {.blink = true, .question = true};
    }
    if (std::strcmp(state, "error") == 0) {
        return {.shake = true};  // x eyes don't blink
    }
    if (std::strcmp(state, "connecting") == 0) {
        return {.blink = true, .dots = true, .sweep = true};
    }
    Face face;
    if (std::strcmp(state, "neutral") == 0 || !FindPreset(state, &face)) {
        return {.blink = true, .glance = true, .bob = true};
    }
    // Other states keep blinking (the renderer only closes oval and wide eyes); their own motion
    // comes with the state animations.
    return {.blink = true};
}

bool TalkingFace(const char* state, Face* face, MotionOptions* options) {
    if (std::strcmp(state, "error") == 0) {
        return false;
    }
    Face talking;
    FindPreset("speaking", &talking);
    talking.open = 0;
    const bool idle_eyes = std::strcmp(state, "neutral") == 0 || std::strcmp(state, "happy") == 0 ||
                           std::strcmp(state, "speaking") == 0;
    Face f;
    if (idle_eyes || !FindPreset(state, &f)) {
        f = talking;
        *options = MotionFor("speaking");
    } else {
        f.mouth = talking.mouth;
        f.mouth_w = talking.mouth_w;
        f.curve = talking.curve;
        f.open = talking.open;
        f.mouth_dx = talking.mouth_dx;
        f.mouth_squash = talking.mouth_squash;
        if (f.overlay == Overlay::kDots) {
            f.overlay = Overlay::kNone;
        }
        *options = MotionFor(state);
        options->dots = false;
    }
    options->lipsync = true;
    *face = f;
    return true;
}

uint32_t TransitionLength(const char* from, bool from_talking, const char* to, bool to_talking) {
    if (std::strcmp(from, "sad") == 0 || std::strcmp(to, "sad") == 0) {
        return FaceMotion::kSlowTransitionLength;
    }
    if (from_talking && !to_talking) {
        return FaceMotion::kTalkEndLength;
    }
    return FaceMotion::kTransitionLength;
}

void FaceMotion::SetOptions(const MotionOptions& options, uint32_t now) {
    if (options.blink && !options_.blink) ScheduleBlink(now);
    if (options.glance && !options_.glance) ScheduleGlance(now);
    if (options.dart && !options_.dart) dart_since_ = now;
    if (options.dots && !options_.dots) dots_since_ = now;
    if (options.level && !options_.level) {
        level_ = 0;
        level_at_ = now;
    }
    if (options.shake && !options_.shake) {
        shake_at_ = now;
        shaking_ = true;
    }
    if (options.sweep && !options_.sweep) sweep_since_ = now;
    if (options.lipsync && !options_.lipsync) {
        lip_ = 0;
        lip_at_ = now;
    }
    options_ = options;
}

void FaceMotion::StartTransition(const Face& from, uint32_t now, uint32_t length) {
    from_ = from;
    transition_at_ = now;
    transition_length_ = std::max<uint32_t>(length, 1);
    transitioning_ = true;
}

void FaceMotion::StartWake(uint32_t now) {
    wake_at_ = now;
    waking_ = true;
    blink_at_ = now + kWakeDelay + kWakeOpen + kWakeBlink;
    double_blink_ = false;
}

void FaceMotion::StartHeard(uint32_t now) {
    heard_at_ = now;
    heard_ = true;
}

void FaceMotion::Apply(uint32_t now, Face* face) {
    if (options_.blink) {
        const float lid = BlinkLid(now);
        face->left.lid = std::max(face->left.lid, lid);
        face->right.lid = std::max(face->right.lid, lid);
    }
    if (waking_) {
        const uint32_t t = now - wake_at_;
        if (t >= kWakeDelay + kWakeOpen) {
            waking_ = false;
        } else {
            const float lid =
                t < kWakeDelay ? 1 : 1 - Ease(static_cast<float>(t - kWakeDelay) / kWakeOpen);
            face->left.lid = std::max(face->left.lid, lid);
            face->right.lid = std::max(face->right.lid, lid);
        }
    }
    if (options_.glance) {
        const float a = GlanceAmount(now);
        face->look_x += a * glance_x_;
        face->look_y += a * glance_y_;
    }
    if (options_.bob) {
        const float phase = static_cast<float>(now % kBobPeriod) / kBobPeriod;
        face->offset_y += std::round(kBobAmplitude * std::sin(2 * kPi * phase));
    }
    if (options_.dart) {
        // Right, left, right…: each jump eases over kDartMove, the first from the preset's look.
        const uint32_t t = now - dart_since_;
        const uint32_t jump = t / kDartPeriod;
        const float to = jump % 2 == 0 ? kDartX : -kDartX;
        const float from = jump == 0 ? face->look_x : -to;
        face->look_x = from + (to - from) * Ease(static_cast<float>(t % kDartPeriod) / kDartMove);
    }
    if (options_.sweep) {
        const float a = 2 * kPi * static_cast<float>((now - sweep_since_) % kSweepPeriod) / kSweepPeriod;
        face->look_x += kSweepX * std::sin(a);
    }
    if (options_.dots) {
        // -1 (none raised) .. 3 (none): each dot rises and falls in turn, kDotStep apart.
        const uint32_t cycle = 4 * kDotStep;
        face->dots = static_cast<float>((now - dots_since_) % cycle) / kDotStep - 1;
    }
    if (options_.level) {
        const float dt = static_cast<float>(now - level_at_);
        level_at_ = now;
        const float tau = level_target_ > level_ ? kLevelAttack : kLevelRelease;
        level_ += (level_target_ - level_) * (1 - std::exp(-dt / tau));
        // In silence the bars breathe a little, so the face still looks like it's listening.
        const float phase = static_cast<float>(now % kPulsePeriod) / kPulsePeriod;
        const float pulse = kPulseLevel * (0.5f - 0.5f * std::cos(2 * kPi * phase));
        // Whole steps, so a steady level doesn't redraw.
        face->level = std::round(std::clamp(std::max(level_, pulse), 0.0f, 1.0f) * kLevelSteps) /
                      kLevelSteps;
    }
    if (options_.lipsync) {
        const float dt = static_cast<float>(now - lip_at_);
        lip_at_ = now;
        const float target =
            std::clamp((lip_db_ - kLipFloorDb) / (kLipCeilDb - kLipFloorDb), 0.0f, 1.0f);
        const float tau = target > lip_ ? kLipAttack : kLipRelease;
        lip_ += (target - lip_) * (1 - std::exp(-dt / tau));
        // Whole steps, so a steady level doesn't redraw.
        face->open = std::round(lip_ * kLipSteps) / kLipSteps;
    }
    if (options_.question) {
        // Bobs down and up while it rocks, a quarter of a cycle apart, in whole pixels and degrees.
        const float a = 2 * kPi * static_cast<float>(now % kQuestionPeriod) / kQuestionPeriod;
        face->mark_dy = std::round(kQuestionBob * std::sin(a));
        face->mark_angle = std::round(kQuestionTilt * std::cos(a));
    }
    if (transitioning_) {
        const uint32_t t = now - transition_at_;
        if (t >= transition_length_) {
            transitioning_ = false;
        } else {
            *face = Blend(from_, *face, static_cast<float>(t) / transition_length_);
        }
    }
    // After the blend, so a change into error still shakes at full size.
    if (options_.shake && shaking_) {
        const uint32_t t = now - shake_at_;
        if (t >= kShakeLength) {
            shaking_ = false;
        } else {
            face->offset_x += std::round(ShakeX(t));
        }
    }
    if (heard_ && Reached(now, heard_at_)) {
        const uint32_t t = now - heard_at_;
        if (t >= kHeardLength) {
            heard_ = false;
        } else {
            // Over whatever is showing: the heard preset's eyes and mouth, eyes ahead, and a nod;
            // then back to what's showing over kHeardEyesBack.
            Face heard;
            FindPreset("heard", &heard);
            Face over = *face;
            over.left = heard.left;
            over.right = heard.right;
            over.left_brow = heard.left_brow;
            over.right_brow = heard.right_brow;
            over.look_x = heard.look_x;
            over.look_y = heard.look_y;
            over.mouth = heard.mouth;
            over.mouth_w = heard.mouth_w;
            over.curve = heard.curve;
            over.open = heard.open;
            over.mouth_dx = heard.mouth_dx;
            over.mouth_squash = heard.mouth_squash;
            over.offset_y += kHeardNod * Envelope(t, kHeardNodDown, 0, kHeardNodUp);
            const uint32_t back = kHeardLength - kHeardEyesBack;
            *face = t < back ? over
                             : Blend(over, *face, static_cast<float>(t - back) / kHeardEyesBack);
        }
    }
}

void FaceMotion::ScheduleBlink(uint32_t after) {
    blink_at_ = after + static_cast<uint32_t>(random_.Uniform(kBlinkGapMin, kBlinkGapMax));
    double_blink_ = random_.Chance(kDoubleBlinkChance);
}

void FaceMotion::ScheduleGlance(uint32_t after) {
    glance_at_ = after + static_cast<uint32_t>(random_.Uniform(kGlanceGapMin, kGlanceGapMax));
    glance_hold_ = static_cast<uint32_t>(random_.Uniform(kGlanceHoldMin, kGlanceHoldMax));
    // At least half the range sideways, so every glance is visible.
    glance_x_ = random_.Uniform(kGlanceX / 2, kGlanceX) * (random_.Chance(0.5f) ? 1 : -1);
    glance_y_ = random_.Uniform(-kGlanceY, kGlanceY);
}

float FaceMotion::BlinkLid(uint32_t now) {
    while (Reached(now, blink_at_ + kBlinkLength)) {
        const uint32_t end = blink_at_ + kBlinkLength;
        if (double_blink_) {
            blink_at_ = end + kDoubleBlinkGap;
            double_blink_ = false;
        } else {
            ScheduleBlink(end);
        }
    }
    if (!Reached(now, blink_at_)) return 0;
    return Envelope(now - blink_at_, kBlinkClose, kBlinkHold, kBlinkOpen);
}

float FaceMotion::GlanceAmount(uint32_t now) {
    while (Reached(now, glance_at_ + kGlanceOut + glance_hold_ + kGlanceBack)) {
        ScheduleGlance(glance_at_ + kGlanceOut + glance_hold_ + kGlanceBack);
    }
    if (!Reached(now, glance_at_)) return 0;
    return Envelope(now - glance_at_, kGlanceOut, glance_hold_, kGlanceBack);
}

}  // namespace bmo
