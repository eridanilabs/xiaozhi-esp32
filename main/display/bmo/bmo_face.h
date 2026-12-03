#ifndef BMO_FACE_H
#define BMO_FACE_H

#include <lvgl.h>

// LVGL-only face drawing (no ESP-IDF), so the host preview tool can render the same code.
// Design: docs/face-design.md in eridanilabs/bmo.
namespace bmo {

constexpr uint32_t kScreenColor = 0x9FE2BF;
constexpr uint32_t kInkColor = 0x1D2B28;
constexpr uint32_t kBandColor = 0x86CFAE;

// Draws the face into `layer`, laid out for a 480x480 area at `area`.
void DrawFace(lv_layer_t* layer, const lv_area_t& area);

}  // namespace bmo

#endif  // BMO_FACE_H
