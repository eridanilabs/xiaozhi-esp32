#include "bmo_face.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace bmo {
namespace {

using Point = FaceRenderer::Point;
using Points = std::vector<Point>;

// Geometry (docs/face-design.md, "Geometry").
constexpr float kCenterX = 240;
constexpr float kEyeY = 190;
constexpr float kEyeDx = 75;  // half the distance between eye centres
constexpr float kMouthY = 270;
constexpr float kMiddleY = (kEyeY + kMouthY) / 2;  // the setup layout scales around this
constexpr float kPi = 3.14159265f;

lv_color_t Hex(uint32_t c) { return lv_color_hex(c); }

float Ease(float t) { return t * t * (3 - 2 * t); }

// INK at `opa` over the plain SCREEN background, as one solid colour (strokes that overlap
// themselves would darken at the joins if drawn translucent).
lv_color_t Faded(float opa) {
    return lv_color_mix(Hex(kInkColor), Hex(kScreenColor),
                        static_cast<uint8_t>(std::lround(std::clamp(opa, 0.0f, 1.0f) * 255)));
}

void AddQuad(Points& pts, Point p0, Point c, Point p1, int steps = 16) {
    for (int i = pts.empty() ? 0 : 1; i <= steps; i++) {
        float t = static_cast<float>(i) / steps, u = 1 - t;
        pts.push_back({u * u * p0.x + 2 * u * t * c.x + t * t * p1.x,
                       u * u * p0.y + 2 * u * t * c.y + t * t * p1.y});
    }
}

// Elliptical arc from angle a0 to a1 (radians, y down: +pi/2 is the bottom).
void AddArc(Points& pts, float cx, float cy, float rx, float ry, float a0, float a1) {
    int steps = std::max(8, static_cast<int>(std::ceil(std::fabs(a1 - a0) * std::max(rx, ry) / 3)));
    for (int i = 0; i <= steps; i++) {
        float a = a0 + (a1 - a0) * i / steps;
        pts.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
}

Points Ellipse(float cx, float cy, float rx, float ry) {
    Points pts;
    AddArc(pts, cx, cy, rx, ry, 0, 2 * kPi);
    pts.pop_back();  // same as the first point
    return pts;
}

Points RoundRect(float x, float y, float w, float h, float r) {
    r = std::min({r, w / 2, h / 2});
    Points pts;
    AddArc(pts, x + w - r, y + r, r, r, -kPi / 2, 0);
    AddArc(pts, x + w - r, y + h - r, r, r, 0, kPi / 2);
    AddArc(pts, x + r, y + h - r, r, r, kPi / 2, kPi);
    AddArc(pts, x + r, y + r, r, r, kPi, 1.5f * kPi);
    return pts;
}

float SegmentDistance2(Point p, Point a, Point b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len2 = dx * dx + dy * dy;
    float t = len2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0f, 1.0f) : 0;
    float ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
    return ex * ex + ey * ey;
}

struct Preset {
    const char* name;
    Face face;
};

Eye MakeEye(float w, float h, EyeShape shape = EyeShape::kOval, float lid = 0, float tilt = 0) {
    Eye e;
    e.w = w;
    e.h = h;
    e.shape = shape;
    e.lid = lid;
    e.tilt = tilt;
    return e;
}

Brow MakeBrow(float dy, float angle) {
    Brow b;
    b.shown = true;
    b.dy = dy;
    b.angle = angle;
    return b;
}

// Mirrors STATES in docs/face/mockups.py.
std::vector<Preset> BuildPresets() {
    const Face n;
    const Eye wide = MakeEye(40, 58, EyeShape::kWide);
    const Eye happy = MakeEye(34, 46, EyeShape::kHappy);
    const Eye sad = MakeEye(34, 42, EyeShape::kOval, 0.15f, 18);
    std::vector<Preset> p;
    Face f;

    p.push_back({"neutral", n});

    f = n;
    f.left = f.right = wide;
    f.overlay = Overlay::kLevel;
    f.mouth = MouthShape::kO;
    f.open = 0.1f;
    p.push_back({"listening", f});

    f = n;
    f.left = f.right = happy;
    f.offset_y = 10;
    f.curve = 0.8f;
    p.push_back({"heard", f});

    f = n;
    f.look_x = 14;
    f.look_y = -14;
    f.curve = 0.05f;
    f.mouth_w = 52;
    f.mouth_dx = 16;
    f.overlay = Overlay::kDots;
    p.push_back({"thinking", f});

    f = n;
    f.mouth = MouthShape::kOpen;
    f.open = 0.7f;
    p.push_back({"speaking", f});

    f = n;
    f.right = MakeEye(38, 56);
    f.left_brow = MakeBrow(-40, -6);
    f.right_brow = MakeBrow(-62, 14);
    f.mouth = MouthShape::kWavy;
    f.mouth_w = 52;
    f.mouth_dx = 10;
    f.overlay = Overlay::kQuestion;
    p.push_back({"questioning", f});

    f = n;
    f.left = f.right = happy;
    f.mouth = MouthShape::kGrin;
    f.open = 0.4f;
    f.cheeks = true;
    p.push_back({"happy", f});

    f = n;
    f.left = f.right = sad;
    f.look_y = 8;
    f.mouth = MouthShape::kFrown;
    f.curve = -0.55f;
    f.mouth_w = 80;
    p.push_back({"sad", f});

    f = n;
    f.left = f.right = sad;
    f.look_y = 8;
    f.mouth = MouthShape::kWavy;
    f.mouth_w = 64;
    f.overlay = Overlay::kTear;
    p.push_back({"crying", f});

    f = n;
    f.left = f.right = MakeEye(34, 46, EyeShape::kX);
    f.mouth = MouthShape::kWavy;
    f.mouth_w = 60;
    p.push_back({"error", f});

    f = n;
    f.left = f.right = MakeEye(34, 46, EyeShape::kLine);
    f.mouth = MouthShape::kO;
    f.overlay = Overlay::kZzz;
    p.push_back({"sleepy", f});

    f = n;
    f.left = f.right = wide;
    f.mouth = MouthShape::kO;
    f.open = 1;
    p.push_back({"surprised", f});

    f = n;
    f.left = f.right = MakeEye(34, 40, EyeShape::kOval, 0.1f, -20);
    f.left_brow = f.right_brow = MakeBrow(-36, 22);
    f.mouth = MouthShape::kFrown;
    f.curve = -0.3f;
    f.mouth_w = 70;
    p.push_back({"angry", f});

    f = n;
    f.right = happy;
    f.curve = 0.7f;
    f.overlay = Overlay::kSparkle;
    p.push_back({"winking", f});

    f = n;
    f.left = MakeEye(42, 58);
    f.right = MakeEye(26, 34);
    f.mouth = MouthShape::kTongue;
    f.open = 0.2f;
    p.push_back({"silly", f});

    f = n;
    f.left = f.right = happy;
    f.cheeks = true;
    f.curve = 0.7f;
    f.overlay = Overlay::kSparkle;
    p.push_back({"loving", f});

    // Device-state faces without a mockup (not in kPresetNames).
    f = n;
    f.curve = 0.05f;
    f.mouth_w = 52;
    f.overlay = Overlay::kDots;
    p.push_back({"connecting", f});
    return p;
}

const std::vector<Preset>& Presets() {
    static const std::vector<Preset> presets = BuildPresets();
    return presets;
}

}  // namespace

const char* const kPresetNames[] = {"neutral", "listening", "heard",  "thinking", "speaking",
                                    "questioning", "happy", "sad",   "crying",   "error",
                                    "sleepy",  "surprised", "angry", "winking",  "silly",
                                    "loving"};
const size_t kPresetCount = sizeof(kPresetNames) / sizeof(kPresetNames[0]);

bool FindPreset(const char* name, Face* face) {
    if (name == nullptr) {
        return false;
    }
    for (const auto& p : Presets()) {
        if (std::strcmp(p.name, name) == 0) {
            *face = p.face;
            return true;
        }
    }
    return false;
}

const char* PresetFor(const char* emotion) {
    static const struct {
        const char* name;
        const char* preset;
    } kAliases[] = {
        {"confused", "questioning"}, {"laughing", "happy"},  {"funny", "happy"},
        {"relaxed", "happy"},        {"confident", "happy"}, {"shocked", "surprised"},
        {"kissy", "loving"},         {"delicious", "silly"}, {"warning", "error"},
        {"cancel", "error"},         {"cloud_off", "error"}, {"download", "thinking"},
        {"cloud_download", "thinking"},
    };
    if (emotion == nullptr) {
        return "neutral";
    }
    for (const auto& alias : kAliases) {
        if (std::strcmp(alias.name, emotion) == 0) {
            return alias.preset;
        }
    }
    for (size_t i = 0; i < kPresetCount; i++) {
        if (std::strcmp(kPresetNames[i], emotion) == 0) {
            return kPresetNames[i];
        }
    }
    return "neutral";
}

uint8_t* FaceRenderer::NewMask(int32_t w, int32_t h, lv_image_dsc_t** image) {
    if (used_ == masks_.size()) {
        masks_.emplace_back();
        images_.emplace_back();
    }
    auto& buf = masks_[used_];
    buf.assign(static_cast<size_t>(w) * h, 0);
    lv_image_dsc_t* img = &images_[used_];
    used_++;
    std::memset(img, 0, sizeof(*img));
    img->header.magic = LV_IMAGE_HEADER_MAGIC;
    img->header.cf = LV_COLOR_FORMAT_A8;
    img->header.w = w;
    img->header.h = h;
    img->header.stride = w;
    img->data_size = buf.size();
    img->data = buf.data();
    *image = img;
    return buf.data();
}

void FaceRenderer::Blit(lv_image_dsc_t* image, int32_t x, int32_t y, lv_color_t color,
                        lv_opa_t opa) {
    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = image;
    dsc.recolor = color;
    dsc.recolor_opa = LV_OPA_COVER;
    dsc.opa = opa;
    lv_area_t a = {origin_x_ + x, origin_y_ + y, origin_x_ + x + image->header.w - 1,
                   origin_y_ + y + image->header.h - 1};
    lv_draw_image(layer_, &dsc, &a);
}

void FaceRenderer::SetSetupLayout(bool setup) { setup_ = setup; }

const Points& FaceRenderer::Placed(const Points& pts) {
    if (squash_ == 1 && !setup_) {
        return pts;
    }
    placed_ = pts;
    for (Point& p : placed_) {
        p.y = squash_y_ + (p.y - squash_y_) * squash_;
        if (setup_) {
            p.x = kCenterX + (p.x - kCenterX) * kSetupScale;
            p.y = kSetupMiddleY + (p.y - kMiddleY) * kSetupScale;
        }
    }
    return placed_;
}

// Scanline fill (even-odd): exact horizontal coverage, 4 sub-scanlines per row.
void FaceRenderer::Fill(const Points& shape, lv_color_t color, lv_opa_t opa) {
    const Points& poly = Placed(shape);
    if (poly.size() < 3) {
        return;
    }
    float minx = poly[0].x, maxx = minx, miny = poly[0].y, maxy = miny;
    for (const auto& p : poly) {
        minx = std::min(minx, p.x);
        maxx = std::max(maxx, p.x);
        miny = std::min(miny, p.y);
        maxy = std::max(maxy, p.y);
    }
    const int32_t x0 = static_cast<int32_t>(std::floor(minx));
    const int32_t y0 = static_cast<int32_t>(std::floor(miny));
    const int32_t w = static_cast<int32_t>(std::ceil(maxx)) - x0;
    const int32_t h = static_cast<int32_t>(std::ceil(maxy)) - y0;
    if (w <= 0 || h <= 0) {
        return;
    }
    lv_image_dsc_t* image;
    uint8_t* mask = NewMask(w, h, &image);
    constexpr int kSub = 4;
    coverage_.resize(w);
    for (int32_t row = 0; row < h; row++) {
        std::fill(coverage_.begin(), coverage_.end(), 0.0f);
        for (int s = 0; s < kSub; s++) {
            const float sy = y0 + row + (s + 0.5f) / kSub;
            crossings_.clear();
            for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
                const Point& a = poly[j];
                const Point& b = poly[i];
                if ((a.y <= sy) != (b.y <= sy)) {
                    crossings_.push_back(a.x + (sy - a.y) * (b.x - a.x) / (b.y - a.y) - x0);
                }
            }
            std::sort(crossings_.begin(), crossings_.end());
            for (size_t i = 0; i + 1 < crossings_.size(); i += 2) {
                float l = std::clamp(crossings_[i], 0.0f, static_cast<float>(w));
                float r = std::clamp(crossings_[i + 1], 0.0f, static_cast<float>(w));
                if (r <= l) {
                    continue;
                }
                int32_t il = static_cast<int32_t>(l), ir = static_cast<int32_t>(r);
                if (il == ir) {
                    coverage_[il] += r - l;
                    continue;
                }
                coverage_[il] += il + 1 - l;
                for (int32_t k = il + 1; k < ir; k++) {
                    coverage_[k] += 1;
                }
                if (ir < w) {
                    coverage_[ir] += r - ir;
                }
            }
        }
        for (int32_t c = 0; c < w; c++) {
            mask[row * w + c] =
                static_cast<uint8_t>(std::lround(std::min(1.0f, coverage_[c] / kSub) * 255));
        }
    }
    Blit(image, x0, y0, color, opa);
}

// Round-capped, round-joined stroke from the distance to the polyline.
void FaceRenderer::Stroke(const Points& line, float width, lv_color_t color, bool closed) {
    const Points& pts = Placed(line);
    if (pts.size() < 2) {
        return;
    }
    const float hw = width * (setup_ ? kSetupScale : 1) / 2;
    float minx = pts[0].x, maxx = minx, miny = pts[0].y, maxy = miny;
    for (const auto& p : pts) {
        minx = std::min(minx, p.x);
        maxx = std::max(maxx, p.x);
        miny = std::min(miny, p.y);
        maxy = std::max(maxy, p.y);
    }
    const int32_t x0 = static_cast<int32_t>(std::floor(minx - hw - 1));
    const int32_t y0 = static_cast<int32_t>(std::floor(miny - hw - 1));
    const int32_t w = static_cast<int32_t>(std::ceil(maxx + hw + 1)) - x0;
    const int32_t h = static_cast<int32_t>(std::ceil(maxy + hw + 1)) - y0;
    lv_image_dsc_t* image;
    uint8_t* mask = NewMask(w, h, &image);
    const size_t segments = closed ? pts.size() : pts.size() - 1;
    for (int32_t row = 0; row < h; row++) {
        for (int32_t c = 0; c < w; c++) {
            const Point p = {x0 + c + 0.5f, y0 + row + 0.5f};
            float d2 = 1e18f;
            for (size_t i = 0; i < segments; i++) {
                d2 = std::min(d2, SegmentDistance2(p, pts[i], pts[(i + 1) % pts.size()]));
            }
            const float cov = std::clamp(hw + 0.5f - std::sqrt(d2), 0.0f, 1.0f);
            mask[row * w + c] = static_cast<uint8_t>(std::lround(cov * 255));
        }
    }
    Blit(image, x0, y0, color, LV_OPA_COVER);
}

void FaceRenderer::DrawEye(float cx, float cy, const Eye& e, int side) {
    const lv_color_t ink = Hex(kInkColor);
    switch (e.shape) {
        case EyeShape::kHappy: {  // upturned arc
            const float r = e.w * 0.62f;
            Points pts;
            AddQuad(pts, {cx - r, cy + r * 0.35f}, {cx, cy - r * 1.05f}, {cx + r, cy + r * 0.35f});
            Stroke(pts, 9, ink);
            return;
        }
        case EyeShape::kLine: {
            const float r = e.w * 0.6f;
            Stroke({{cx - r, cy}, {cx + r, cy}}, 9, ink);
            return;
        }
        case EyeShape::kX: {
            const float r = e.w * 0.55f;
            Stroke({{cx - r, cy - r}, {cx + r, cy + r}}, 10, ink);
            Stroke({{cx - r, cy + r}, {cx + r, cy - r}}, 10, ink);
            return;
        }
        case EyeShape::kOval:
        case EyeShape::kWide:
            break;
    }
    const float w = e.w, h = e.h;
    Fill(Ellipse(cx, cy, w / 2, h / 2), ink);
    if (e.shape == EyeShape::kWide) {  // catch-light
        const float r = w * 0.13f;
        Fill(Ellipse(cx + w * 0.18f, cy - h * 0.2f, r, r), Hex(kScreenColor));
    }
    if (e.lid > 0 || e.tilt != 0) {
        // A screen-coloured block lowered over the top of the eye, rotated by tilt around the
        // middle of its bottom edge.
        const float top = cy - h / 2 - 2 + e.lid * h;
        const float a = e.tilt * side * kPi / 180;
        const float ca = std::cos(a), sa = std::sin(a);
        Points lid;
        for (Point p : {Point{cx - w, top - h * 1.5f}, Point{cx + w, top - h * 1.5f},
                        Point{cx + w, top}, Point{cx - w, top}}) {
            const float dx = p.x - cx, dy = p.y - top;
            lid.push_back({cx + dx * ca - dy * sa, top + dx * sa + dy * ca});
        }
        Fill(lid, Hex(kScreenColor));
    }
}

void FaceRenderer::DrawBrow(float cx, float cy, const Brow& b, int side) {
    const float y = cy + b.dy;
    const float a = b.angle * kPi / 180 * side;
    const float dx = std::cos(a) * b.w / 2, dy = std::sin(a) * b.w / 2;
    Stroke({{cx - dx, y + dy}, {cx + dx, y - dy}}, 8, Hex(kInkColor));
}

void FaceRenderer::DrawMouth(const Face& f, float ox, float oy) {
    const lv_color_t ink = Hex(kInkColor);
    const float cx = kCenterX + f.mouth_dx + ox, cy = kMouthY + oy, w = f.mouth_w;
    switch (f.mouth) {
        case MouthShape::kSmile:
        case MouthShape::kFrown: {
            const float sag = f.curve * 26;  // + dips down (smile), - bows up (frown)
            Points pts;
            AddQuad(pts, {cx - w / 2, cy}, {cx, cy + 2 * sag}, {cx + w / 2, cy});
            Stroke(pts, 9, ink);
            return;
        }
        case MouthShape::kWavy: {  // two periods, amplitude 5
            const float q = w / 4;
            Points pts;
            for (int i = 0; i < 4; i++) {
                const float x = cx - 2 * q + i * q;
                AddQuad(pts, {x, cy}, {x + q / 2, cy + (i % 2 ? 10.0f : -10.0f)}, {x + q, cy}, 8);
            }
            Stroke(pts, 8, ink);
            return;
        }
        case MouthShape::kO: {
            const float r = 10 + 14 * f.open;
            const Points o = Ellipse(cx, cy + 4, r * 0.85f, r);
            Fill(o, Hex(kMouthColor));
            Stroke(o, 6, ink, true);
            return;
        }
        case MouthShape::kOpen: {  // speaking: a pill whose height follows the playback level
            const float h = 10 + 52 * f.open;
            const float mw = w * (0.86f + 0.14f * f.open);
            const float y = cy - h / 2 + 6;
            const Points pill = RoundRect(cx - mw / 2, y, mw, h, std::min(h, mw) / 2);
            Fill(pill, Hex(kMouthColor));
            if (f.open > 0.35f) {
                const float th = h * 0.38f;
                Fill(Ellipse(cx, y + h - th / 2 - 3, mw * 0.27f, th / 2), Hex(kTongueColor));
            }
            Stroke(pill, 6, ink, true);
            return;
        }
        case MouthShape::kGrin:
        case MouthShape::kTongue: {  // the lower half of an ellipse
            const float d = 18 + 40 * f.open;
            Points grin;
            AddArc(grin, cx, cy, w / 2, d, kPi, 0);
            Fill(grin, Hex(kMouthColor));
            Stroke(grin, 6, ink, true);
            if (f.mouth == MouthShape::kTongue) {
                Points t = {{cx + 4, cy}};
                AddArc(t, cx + 18, cy + d * 0.9f, 14, 14, kPi, 0);
                t.push_back({cx + 32, cy});
                Fill(t, Hex(kTongueColor));
                Stroke(t, 5, ink, true);
            } else {
                Fill(Ellipse(cx, cy + d * 0.62f, w * 0.22f, d * 0.3f), Hex(kTongueColor));
            }
            return;
        }
    }
}

void FaceRenderer::DrawOverlay(const Face& f, float ox, float oy) {
    const lv_color_t ink = Hex(kInkColor);
    switch (f.overlay) {
        case Overlay::kNone:
            return;
        case Overlay::kDots:  // a raised dot is 6 px up and opaque; the rest at 45 %
            for (int i = 0; i < 3; i++) {
                const float up = Ease(1 - std::min(1.0f, std::fabs(f.dots - i)));
                Fill(Ellipse(kCenterX + (i - 1) * 26 + ox, 332 - 6 * up + oy, 7, 7), ink,
                     static_cast<lv_opa_t>(115 + 140 * up));
            }
            return;
        case Overlay::kLevel: {  // mic level bars: 6 px at silence, the mockup's heights at 1
            const float heights[] = {10, 22, 34, 22, 10};
            for (int i = 0; i < 5; i++) {
                const float h = 6 + f.level * (heights[i] - 6);
                Fill(RoundRect(kCenterX + (i - 2) * 18 - 5 + ox, 336 - h / 2 + oy, 10, h, 5), ink,
                     static_cast<lv_opa_t>(204));
            }
            return;
        }
        case Overlay::kQuestion: {  // a stroked "?", so no 72 px font is needed
            const float x = 387 + ox, y = 103 + oy + f.mark_dy, r = 14;
            Points hook;
            AddArc(hook, x, y, r, r, kPi * 200 / 180, kPi * 450 / 180);
            hook.push_back({x, y + r + 5});
            Points dot = Ellipse(x, y + r + 17, 6.5f, 6.5f);
            if (f.mark_angle != 0) {  // lean it around its middle
                const float a = f.mark_angle * kPi / 180, ca = std::cos(a), sa = std::sin(a);
                const Point c = {x, y + 10};
                for (Points* pts : {&hook, &dot}) {
                    for (Point& p : *pts) {
                        const float dx = p.x - c.x, dy = p.y - c.y;
                        p = {c.x + dx * ca - dy * sa, c.y + dx * sa + dy * ca};
                    }
                }
            }
            Stroke(hook, 11, ink);
            Fill(dot, ink);
            return;
        }
        case Overlay::kZzz:
            for (int i = 0; i < 3; i++) {
                const float s = 26 + i * 8, x = 340 + i * 26 + ox, base = 140 - i * 30 + oy;
                const float sw = s * 0.15f, top = base - s * 0.52f + sw / 2, bottom = base - sw / 2;
                const float left = x + sw / 2, right = x + s * 0.55f - sw / 2;
                Stroke({{left, top}, {right, top}, {left, bottom}, {right, bottom}}, sw,
                       Faded(0.5f + i * 0.25f));
            }
            return;
        case Overlay::kTear: {
            const float x = kCenterX - kEyeDx + 10 + ox, y = kEyeY + 40 + oy;
            Points t;
            AddQuad(t, {x, y}, {x - 11, y + 18}, {x, y + 26});
            AddQuad(t, {x, y + 26}, {x + 11, y + 18}, {x, y});
            t.pop_back();
            Fill(t, Hex(kTearColor));
            Stroke(t, 3, ink, true);
            return;
        }
        case Overlay::kSparkle: {
            const float x = kCenterX + kEyeDx + 54 + ox, y = kEyeY - 52 + oy;
            Fill({{x, y - 16}, {x + 4, y - 4}, {x + 16, y}, {x + 4, y + 4}, {x, y + 16},
                  {x - 4, y + 4}, {x - 16, y}, {x - 4, y - 4}},
                 ink);
            return;
        }
    }
}

void FaceRenderer::Draw(lv_layer_t* layer, const lv_area_t& area, const Face& f) {
    layer_ = layer;
    origin_x_ = area.x1;
    origin_y_ = area.y1;
    used_ = 0;  // LVGL has finished with the previous frame's masks

    const float ox = f.offset_x, oy = f.offset_y;
    for (int side : {-1, 1}) {
        const Eye& eye = side < 0 ? f.left : f.right;
        const Brow& brow = side < 0 ? f.left_brow : f.right_brow;
        const float cx = kCenterX + side * kEyeDx + f.look_x + ox, cy = kEyeY + f.look_y + oy;
        squash_ = eye.squash;
        squash_y_ = cy;
        DrawEye(cx, cy, eye, side);
        squash_ = 1;
        if (brow.shown) {
            DrawBrow(cx, cy, brow, side);
        }
    }
    if (f.cheeks) {
        for (int s : {-1, 1}) {
            Fill(Ellipse(kCenterX + s * (kEyeDx + 22) + ox, kEyeY + 52 + oy, 22, 12),
                 Hex(kCheekColor), static_cast<lv_opa_t>(153));
        }
    }
    squash_ = f.mouth_squash;
    squash_y_ = kMouthY + oy;
    DrawMouth(f, ox, oy);
    squash_ = 1;
    DrawOverlay(f, ox, oy);
}

namespace {
constexpr int32_t kChipPadX = 16;
constexpr int32_t kChipPadY = 4;
constexpr int32_t kBandPadX = 18;
constexpr int32_t kBandPadY = 6;
constexpr int32_t kBandRadius = 18;
constexpr lv_opa_t kTranscriptOpa = 179;  // 70 %

// The board's font has no "…" (the bridge ends shortened captions with it).
std::string PlainEllipsis(const char* text) {
    std::string out = text != nullptr ? text : "";
    constexpr const char* kEllipsis = "\xE2\x80\xA6";
    for (size_t at; (at = out.find(kEllipsis)) != std::string::npos;) {
        out.replace(at, std::strlen(kEllipsis), "...");
    }
    return out;
}
}  // namespace

void StatusChip::Create(lv_obj_t* parent) {
    label_ = lv_label_create(parent);
    lv_obj_set_style_bg_color(label_, Hex(kInkColor), 0);
    lv_obj_set_style_bg_opa(label_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(label_, Hex(kScreenColor), 0);
    lv_obj_set_style_radius(label_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(label_, kChipPadX, 0);
    lv_obj_set_style_pad_ver(label_, kChipPadY, 0);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label_, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(label_, LV_ALIGN_TOP_MID, 0, kTop);
    lv_obj_add_flag(label_, LV_OBJ_FLAG_HIDDEN);
}

void StatusChip::Show(const char* text, bool alert) {
    if (text == nullptr || text[0] == '\0') {
        Hide();
        return;
    }
    if (label_ == nullptr) return;
    const std::string line = PlainEllipsis(text);
    lv_label_set_text(label_, line.c_str());
    lv_obj_set_style_bg_color(label_, Hex(alert ? kAlertColor : kInkColor), 0);
    lv_obj_set_style_text_color(label_, alert ? lv_color_white() : Hex(kScreenColor), 0);
    // One line, as wide as the text up to the maximum; longer text ends in dots.
    const lv_font_t* font = lv_obj_get_style_text_font(label_, LV_PART_MAIN);
    lv_point_t size;
    lv_text_get_size(&size, line.c_str(), font,
                     lv_obj_get_style_text_letter_space(label_, LV_PART_MAIN), 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    lv_obj_set_size(label_, std::min(size.x + 2 * kChipPadX, kMaxWidth),
                    lv_font_get_line_height(font) + 2 * kChipPadY);
    lv_obj_move_foreground(label_);
    lv_obj_remove_flag(label_, LV_OBJ_FLAG_HIDDEN);
    shown_ = true;
}

void StatusChip::Hide() {
    if (label_ != nullptr && shown_) {
        lv_obj_add_flag(label_, LV_OBJ_FLAG_HIDDEN);
    }
    shown_ = false;
}

void SubtitleBand::Create(lv_obj_t* parent) {
    label_ = lv_label_create(parent);
    lv_obj_set_style_bg_color(label_, Hex(kBandColor), 0);
    lv_obj_set_style_bg_opa(label_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(label_, Hex(kInkColor), 0);
    lv_obj_set_style_radius(label_, kBandRadius, 0);
    lv_obj_set_style_pad_hor(label_, kBandPadX, 0);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label_, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_add_flag(label_, LV_OBJ_FLAG_HIDDEN);
}

void SubtitleBand::Show(const char* text, bool transcript) {
    text_ = PlainEllipsis(text);
    if (label_ != nullptr && !text_.empty()) {
        lv_label_set_text(label_, text_.c_str());
        lv_obj_set_style_text_opa(label_, transcript ? kTranscriptOpa : lv_opa_t{LV_OPA_COVER}, 0);
        Layout();
    }
    Sync();
}

bool SubtitleBand::Remove(const char* text) {
    if (text_.empty() || text_ != PlainEllipsis(text)) {
        return false;
    }
    Show(nullptr);
    return true;
}

void SubtitleBand::SetTall(bool tall) {
    if (tall_ == tall) return;
    tall_ = tall;
    if (label_ != nullptr && !text_.empty()) {
        Layout();
    }
}

void SubtitleBand::SetVisible(bool visible) {
    visible_ = visible;
    Sync();
}

// As tall as the wrapped text, up to two lines, with its bottom at y 456; tall, it fills
// y 250-456 with the text in the middle. The label's dots mode ends text that doesn't fit.
void SubtitleBand::Layout() {
    const lv_font_t* font = lv_obj_get_style_text_font(label_, LV_PART_MAIN);
    const int32_t line_h = lv_font_get_line_height(font);
    const int32_t space = lv_obj_get_style_text_line_space(label_, LV_PART_MAIN);
    lv_point_t size;
    lv_text_get_size(&size, text_.c_str(), font,
                     lv_obj_get_style_text_letter_space(label_, LV_PART_MAIN), space,
                     kWidth - 2 * kBandPadX, LV_TEXT_FLAG_NONE);
    const int32_t height = tall_ ? kBottom - kTallTop : 0;
    const int32_t max_lines =
        tall_ ? std::max<int32_t>(1, (height - 2 * kBandPadY + space) / (line_h + space)) : 2;
    const int32_t lines =
        std::clamp<int32_t>((size.y + space) / (line_h + space), 1, max_lines);
    const int32_t text_h = lines * line_h + (lines - 1) * space;
    const int32_t pad_top = tall_ ? (height - text_h) / 2 : kBandPadY;
    lv_obj_set_style_pad_top(label_, pad_top, 0);
    lv_obj_set_style_pad_bottom(label_, tall_ ? height - text_h - pad_top : kBandPadY, 0);
    const int32_t band_h = tall_ ? height : text_h + 2 * kBandPadY;
    lv_obj_set_size(label_, kWidth, band_h);
    lv_obj_align(label_, LV_ALIGN_TOP_MID, 0, kBottom - band_h);
}

void SubtitleBand::Sync() {
    const bool show = visible_ && !text_.empty();
    if (label_ == nullptr || show == shown_) {
        shown_ = show && label_ != nullptr;
        return;
    }
    if (show) {
        lv_obj_move_foreground(label_);
        lv_obj_remove_flag(label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(label_, LV_OBJ_FLAG_HIDDEN);
    }
    shown_ = show;
}

}  // namespace bmo
