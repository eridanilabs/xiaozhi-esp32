#include "bmo_face.h"

#include <algorithm>
#include <cmath>

namespace bmo {
namespace {

constexpr int32_t kEyeY = 190;
constexpr int32_t kEyeDx = 75;
constexpr int32_t kEyeW = 34;
constexpr int32_t kEyeH = 46;
constexpr int32_t kMouthY = 270;
constexpr int32_t kMouthW = 96;
constexpr float kMouthCurve = 0.45f;  // sagitta = 26 px x curve
constexpr int32_t kStroke = 9;

void DrawEllipse(lv_layer_t* layer, int32_t cx, int32_t cy, int32_t w, int32_t h,
                 lv_color_t color) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.radius = LV_RADIUS_CIRCLE;
    lv_area_t area = {cx - w / 2, cy - h / 2, cx - w / 2 + w - 1, cy - h / 2 + h - 1};
    lv_draw_rect(layer, &dsc, &area);
}

// A stroked arc through (cx - w/2, cy) and (cx + w/2, cy) that dips `sag` px in the middle
// (negative bows up, for a frown).
void DrawSmile(lv_layer_t* layer, int32_t cx, int32_t cy, int32_t w, float sag, int32_t stroke,
               lv_color_t color) {
    if (std::fabs(sag) < 1.0f) {
        sag = sag < 0 ? -1.0f : 1.0f;  // keep the radius finite; 1 px reads as flat
    }
    float s = std::fabs(sag);
    float half = w / 2.0f;
    float r = (half * half + s * s) / (2 * s);
    float sweep = std::asin(std::min(1.0f, half / r)) * 180.0f / static_cast<float>(M_PI);
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = stroke;
    dsc.rounded = 1;
    // lv_draw_arc's radius is the outer edge; centre the stroke on the curve.
    dsc.radius = static_cast<uint16_t>(std::lround(r + stroke / 2.0f));
    if (sag > 0) {  // centre above the mouth, arc at the bottom (90 deg is 6 o'clock)
        dsc.center = {cx, static_cast<int32_t>(std::lround(cy + s - r))};
        dsc.start_angle = 90 - sweep;
        dsc.end_angle = 90 + sweep;
    } else {
        dsc.center = {cx, static_cast<int32_t>(std::lround(cy - s + r))};
        dsc.start_angle = 270 - sweep;
        dsc.end_angle = 270 + sweep;
    }
    lv_draw_arc(layer, &dsc);
}

}  // namespace

void DrawFace(lv_layer_t* layer, const lv_area_t& area) {
    const lv_color_t ink = lv_color_hex(kInkColor);
    const int32_t cx = area.x1 + lv_area_get_width(&area) / 2;
    const int32_t y0 = area.y1;

    // Placeholder: the neutral face for every emotion. The parametric renderer replaces this (#49).
    DrawEllipse(layer, cx - kEyeDx, y0 + kEyeY, kEyeW, kEyeH, ink);
    DrawEllipse(layer, cx + kEyeDx, y0 + kEyeY, kEyeW, kEyeH, ink);
    DrawSmile(layer, cx, y0 + kMouthY, kMouthW, kMouthCurve * 26, kStroke, ink);
}

}  // namespace bmo
