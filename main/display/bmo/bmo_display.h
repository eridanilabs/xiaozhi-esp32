#ifndef BMO_DISPLAY_H
#define BMO_DISPLAY_H

#include "lcd_display.h"

#include "bmo_face.h"
#include "bmo_motion.h"

// Draws an original, BMO-inspired face instead of the stock emoji, on top of the stock layout so
// the status line and subtitles keep working. Design: docs/face-design.md in eridanilabs/bmo.
class BmoDisplay : public RgbLcdDisplay {
public:
    using RgbLcdDisplay::RgbLcdDisplay;

    void SetupUI() override;
    bool SetEmotion(const char* emotion) override;
    void SetTheme(Theme* theme) override;
    void SetPreviewImage(std::unique_ptr<LvglImage> image) override;

private:
    lv_obj_t* face_obj_ = nullptr;
    bmo::Face base_;  // the state's face
    bmo::Face face_;  // what's on screen: base_ plus motion
    bmo::IdleMotion motion_;
    bmo::FaceRenderer renderer_;
    lv_timer_t* animate_timer_ = nullptr;

    // Render timing, logged once a minute.
    uint32_t render_start_us_ = 0;
    uint32_t renders_ = 0;
    uint64_t render_total_us_ = 0;
    uint32_t render_max_us_ = 0;
    uint32_t stats_since_ = 0;

    void ApplyColors();
    void UpdateFace(uint32_t now);
    void LogStats(uint32_t now);
    static void DrawFace(lv_event_t* e);
    static void Animate(lv_timer_t* timer);
    static void OnRender(lv_event_t* e);
};

#endif  // BMO_DISPLAY_H
