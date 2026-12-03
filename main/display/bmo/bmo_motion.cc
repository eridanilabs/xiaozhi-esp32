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

}  // namespace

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
    Face face;
    if (std::strcmp(state, "neutral") == 0 || !FindPreset(state, &face)) {
        return {.blink = true, .glance = true, .bob = true};
    }
    // Other states keep blinking (the renderer only closes oval and wide eyes); their own motion
    // comes with the state animations.
    return {.blink = true};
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
    options_ = options;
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
    if (options_.question) {
        // Bobs down and up while it rocks, a quarter of a cycle apart, in whole pixels and degrees.
        const float a = 2 * kPi * static_cast<float>(now % kQuestionPeriod) / kQuestionPeriod;
        face->mark_dy = std::round(kQuestionBob * std::sin(a));
        face->mark_angle = std::round(kQuestionTilt * std::cos(a));
    }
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
            // Over whatever is showing: the heard preset's eyes and mouth, eyes ahead, and a nod.
            Face heard;
            FindPreset("heard", &heard);
            face->left = heard.left;
            face->right = heard.right;
            face->left_brow = heard.left_brow;
            face->right_brow = heard.right_brow;
            face->look_x = heard.look_x;
            face->look_y = heard.look_y;
            face->mouth = heard.mouth;
            face->mouth_w = heard.mouth_w;
            face->curve = heard.curve;
            face->open = heard.open;
            face->mouth_dx = heard.mouth_dx;
            face->offset_y += kHeardNod * Envelope(t, kHeardNodDown, 0, kHeardNodUp);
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
