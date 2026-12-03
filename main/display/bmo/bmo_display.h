#ifndef BMO_DISPLAY_H
#define BMO_DISPLAY_H

#include "device_state.h"
#include "lcd_display.h"

#include <string>

#include "bmo_face.h"
#include "bmo_motion.h"

// Draws an original, BMO-inspired face instead of the stock emoji, on top of the stock layout so
// the status line keeps working; the subtitle band replaces the stock chat text. Design: docs/face-design.md in eridanilabs/bmo.
class BmoDisplay : public RgbLcdDisplay {
public:
    using RgbLcdDisplay::RgbLcdDisplay;

    void SetupUI() override;
    bool SetEmotion(const char* emotion) override;
    void SetStatusChip(const char* status, bool alert = false) override;
    void SetStatus(const char* status) override;
    void SetChatMessage(const char* role, const char* content) override;
    void RemoveChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    void SetHideSubtitle(bool hide) override;
    void SetTheme(Theme* theme) override;
    void SetPreviewImage(std::unique_ptr<LvglImage> image) override;

private:
    lv_obj_t* face_obj_ = nullptr;
    std::string emotion_ = "neutral";  // the last SetEmotion
    DeviceState device_state_ = kDeviceStateUnknown;
    std::string state_;  // the preset showing, from the emotion and the device state
    bool talking_ = false;  // with the lip-sync mouth (device speaking)
    bool setup_ = false;  // the Wi-Fi setup / activation layout
    bmo::Face base_;  // the state's face
    bmo::Face face_;  // what's on screen: base_ plus motion
    bmo::FaceMotion motion_;
    bmo::FaceRenderer renderer_;
    bmo::StatusChip chip_;
    bmo::SubtitleBand band_;
    lv_timer_t* animate_timer_ = nullptr;
    lv_indev_t* touch_ = nullptr;  // the touch panel, once the board has added it

    // Render timing, logged once a minute.
    uint32_t render_start_us_ = 0;
    uint32_t renders_ = 0;
    uint64_t render_total_us_ = 0;
    uint32_t render_max_us_ = 0;
    uint32_t stats_since_ = 0;

    void ApplyColors();
    void ApplyState(uint32_t now);
    void UpdateFace(uint32_t now);
    void SyncStatusLabel();
    void LogStats(uint32_t now);
    static void DrawFace(lv_event_t* e);
    static void Animate(lv_timer_t* timer);
    static void OnRender(lv_event_t* e);
    static void OnTap(lv_event_t* e);
    void AttachTouch();
};

#endif  // BMO_DISPLAY_H
