#ifndef BMO_DISPLAY_H
#define BMO_DISPLAY_H

#include "lcd_display.h"

#include "bmo_face.h"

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
    bmo::Face face_;
    bmo::FaceRenderer renderer_;

    void ApplyColors();
    static void DrawFace(lv_event_t* e);
};

#endif  // BMO_DISPLAY_H
