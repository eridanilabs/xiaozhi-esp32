#ifndef BMO_FACE_H
#define BMO_FACE_H

#include <lvgl.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

// LVGL-only face model and renderer (no ESP-IDF), so the host preview tool renders the same code.
// Design: docs/face-design.md in eridanilabs/bmo; docs/face/mockups.py draws the same model as SVG.
namespace bmo {

// Palette.
constexpr uint32_t kScreenColor = 0x9FE2BF;
constexpr uint32_t kInkColor = 0x1D2B28;
constexpr uint32_t kMouthColor = 0x24564A;
constexpr uint32_t kTongueColor = 0x5FB38C;
constexpr uint32_t kCheekColor = 0xF4A3A3;
constexpr uint32_t kTearColor = 0x5AA9E6;
constexpr uint32_t kBandColor = 0x86CFAE;
constexpr uint32_t kAlertColor = 0xC8463D;

enum class EyeShape : uint8_t { kOval, kWide, kHappy, kLine, kX };

struct Eye {
    float w = 34;
    float h = 46;
    EyeShape shape = EyeShape::kOval;
    float lid = 0;   // 0 open .. 1 closed
    float tilt = 0;  // degrees; + droops the outer corner (sad), - the inner (angry)
    float squash = 1;  // height scale around the centre, for changes of shape (1 as designed)

    bool operator==(const Eye&) const = default;
};

struct Brow {
    bool shown = false;
    float dy = -48;    // from the eye centre
    float angle = 0;   // degrees; + raises the outer end
    float w = 40;

    bool operator==(const Brow&) const = default;
};

enum class MouthShape : uint8_t { kSmile, kFrown, kOpen, kGrin, kO, kWavy, kTongue };

enum class Overlay : uint8_t { kNone, kDots, kLevel, kQuestion, kZzz, kTear, kSparkle };

// Everything the face can show. States are values of this struct; animations interpolate them.
struct Face {
    Eye left;
    Eye right;
    float look_x = 0;  // moves both eyes and brows
    float look_y = 0;
    Brow left_brow;
    Brow right_brow;
    MouthShape mouth = MouthShape::kSmile;
    float mouth_w = 96;
    float curve = 0.45f;  // smile/frown: sagitta = 26 px x curve (negative bows up)
    float open = 0;       // open/grin/o/tongue: 0..1
    float mouth_dx = 0;
    float mouth_squash = 1;  // as Eye::squash, around the mouth line
    float offset_x = 0;  // whole face
    float offset_y = 0;
    bool cheeks = false;
    Overlay overlay = Overlay::kNone;
    float dots = 1;  // kDots: which dot is raised, 0..2; between two, both partly (the wave)
    float level = 1;  // kLevel: mic level 0..1 (1 draws the mockup's bars)
    float mark_dy = 0;     // kQuestion: the "?" moves down by this (px)...
    float mark_angle = 0;  // ...and leans right by this (degrees)

    bool operator==(const Face&) const = default;
};

// The spec's states (docs/face/<name>.svg), face part only, and the device-state faces that have no
// mockup ("connecting"). Returns false for an unknown name.
bool FindPreset(const char* name, Face* face);
extern const char* const kPresetNames[];  // the mockups' states
extern const size_t kPresetCount;

// The preset for an emotion or alert icon name (docs/face-design.md, Emotion mapping): a preset's
// own name, an alias such as "confused" -> "questioning" or "cancel" -> "error", else "neutral".
const char* PresetFor(const char* emotion);

// The pill at the top centre showing what the bridge is doing ("Running command"). Doesn't move with
// the face. Uses the parent's text font. Call with the display lock held.
class StatusChip {
public:
    static constexpr int32_t kTop = 24;
    static constexpr int32_t kMaxWidth = 432;

    void Create(lv_obj_t* parent);
    void Show(const char* text, bool alert = false);  // empty text hides it; alert: red
    void Hide();
    bool shown() const { return shown_; }

private:
    lv_obj_t* label_ = nullptr;
    bool shown_ = false;
};

// The rounded band at the bottom with what's being said: the user's transcript (dimmed), the
// sentence BMO is speaking, or a message (alerts, setup, upgrades). Up to two lines, ending in dots
// if longer; tall, it fills y 250-456 for the Wi-Fi setup and activation text. Uses the parent's
// text font. Call with the display lock held.
class SubtitleBand {
public:
    static constexpr int32_t kWidth = 432;
    static constexpr int32_t kBottom = 456;
    static constexpr int32_t kTallTop = 250;

    void Create(lv_obj_t* parent);
    void Show(const char* text, bool transcript = false);  // empty text clears it
    bool Remove(const char* text);  // clears it if it shows this text
    void SetTall(bool tall);
    void SetVisible(bool visible);  // hidden keeps the text for later
    bool shown() const { return shown_; }

private:
    lv_obj_t* label_ = nullptr;
    std::string text_;
    bool tall_ = false;
    bool visible_ = true;
    bool shown_ = false;

    void Layout();
    void Sync();
};

// Draws a Face into an LVGL layer, laid out for a 480x480 area. Call from an LV_EVENT_DRAW_MAIN
// handler. Filled shapes and strokes are rasterised here into anti-aliased A8 masks (LVGL has no
// ellipses or paths without its vector backend); the masks live until the next Draw, which is after
// LVGL has rendered them. Relies on LVGL's image cache being off (LV_CACHE_DEF_SIZE 0), since the
// mask buffers are reused.
class FaceRenderer {
public:
    void Draw(lv_layer_t* layer, const lv_area_t& area, const Face& face);

    // The Wi-Fi setup and activation layout: the face at 60 %, its middle (between the eyes and
    // the mouth, y 230) moved up to y 120, over the tall subtitle band.
    static constexpr float kSetupScale = 0.6f;
    static constexpr float kSetupMiddleY = 120;
    void SetSetupLayout(bool setup);

    struct Point {
        float x;
        float y;
    };

private:
    lv_layer_t* layer_ = nullptr;
    int32_t origin_x_ = 0;
    int32_t origin_y_ = 0;
    std::vector<std::vector<uint8_t>> masks_;
    std::deque<lv_image_dsc_t> images_;
    size_t used_ = 0;
    std::vector<float> coverage_;
    std::vector<float> crossings_;
    float squash_ = 1;  // Fill and Stroke scale heights by this around squash_y_
    float squash_y_ = 0;
    bool setup_ = false;  // the setup layout
    std::vector<Point> placed_;

    // The points squashed, then laid out (setup layout); the same points if neither applies.
    const std::vector<Point>& Placed(const std::vector<Point>& pts);

    uint8_t* NewMask(int32_t w, int32_t h, lv_image_dsc_t** image);
    void Blit(lv_image_dsc_t* image, int32_t x, int32_t y, lv_color_t color, lv_opa_t opa);
    void Fill(const std::vector<Point>& poly, lv_color_t color, lv_opa_t opa = LV_OPA_COVER);
    void Stroke(const std::vector<Point>& pts, float width, lv_color_t color, bool closed = false);

    void DrawEye(float cx, float cy, const Eye& eye, int side);
    void DrawBrow(float cx, float cy, const Brow& brow, int side);
    void DrawMouth(const Face& face, float ox, float oy);
    void DrawOverlay(const Face& face, float ox, float oy);
};

}  // namespace bmo

#endif  // BMO_FACE_H
