#include "bmo_display.h"

#include <esp_log.h>

#include <initializer_list>

#define TAG "BmoDisplay"

// The LVGL lock is recursive. Each override holds it across the base call and the BMO fix-up, so
// the LVGL task never renders a frame of the stock UI in between.

void BmoDisplay::SetupUI() {
    if (setup_ui_called_) {
        RgbLcdDisplay::SetupUI();  // logs and ignores the duplicate call
        return;
    }
    DisplayLockGuard lock(this);
    RgbLcdDisplay::SetupUI();

    // Hide the emoji's contents too, so nothing shows if the base un-hides the box (previews).
    lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);

    face_obj_ = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(face_obj_);
    lv_obj_set_size(face_obj_, LV_HOR_RES, LV_VER_RES);
    lv_obj_remove_flag(face_obj_, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE |
                                                         LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_add_event_cb(face_obj_, DrawFace, LV_EVENT_DRAW_MAIN, this);
    // Just above the background container, below the status bar and subtitles.
    lv_obj_move_to_index(face_obj_, lv_obj_get_index(container_) + 1);

    ApplyColors();
    ESP_LOGI(TAG, "BMO face ready");
}

bool BmoDisplay::SetEmotion(const char* emotion) {
    if (emotion == nullptr) {
        return false;
    }
    ESP_LOGI(TAG, "emotion: %s", emotion);
    DisplayLockGuard lock(this);
    if (!bmo::FindPreset(emotion, &face_)) {
        bmo::FindPreset("neutral", &face_);
    }
    if (face_obj_ != nullptr) {
        lv_obj_invalidate(face_obj_);
    }
    // Every name gets a face (unknown ones show the idle face), so the request is always honoured.
    return true;
}

void BmoDisplay::SetTheme(Theme* theme) {
    DisplayLockGuard lock(this);
    RgbLcdDisplay::SetTheme(theme);
    ApplyColors();
}

void BmoDisplay::SetPreviewImage(std::unique_ptr<LvglImage> image) {
    DisplayLockGuard lock(this);
    RgbLcdDisplay::SetPreviewImage(std::move(image));
    if (emoji_box_ != nullptr) {
        lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);  // the base shows it again when a preview ends
    }
}

// Call with the display lock held.
void BmoDisplay::ApplyColors() {
    if (face_obj_ == nullptr) {
        return;  // before SetupUI
    }
    const lv_color_t screen = lv_color_hex(bmo::kScreenColor);
    const lv_color_t ink = lv_color_hex(bmo::kInkColor);
    lv_obj_t* scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, screen, 0);
    lv_obj_set_style_text_color(scr, ink, 0);
    lv_obj_set_style_bg_image_src(container_, nullptr, 0);
    lv_obj_set_style_bg_color(container_, screen, 0);
    lv_obj_set_style_border_width(container_, 0, 0);
    if (top_bar_ != nullptr) {
        lv_obj_set_style_bg_opa(top_bar_, LV_OPA_TRANSP, 0);
    }
    if (bottom_bar_ != nullptr) {
        lv_obj_set_style_bg_color(bottom_bar_, lv_color_hex(bmo::kBandColor), 0);
        lv_obj_set_style_bg_opa(bottom_bar_, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(bottom_bar_, ink, 0);
    }
    for (lv_obj_t* label : {network_label_, status_label_, notification_label_, mute_label_,
                            battery_label_, chat_message_label_}) {
        if (label != nullptr) {
            lv_obj_set_style_text_color(label, ink, 0);
        }
    }
    lv_obj_invalidate(face_obj_);
}

// Runs in the LVGL task with the display lock held.
void BmoDisplay::DrawFace(lv_event_t* e) {
    auto* self = static_cast<BmoDisplay*>(lv_event_get_user_data(e));
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(e), &area);
    self->renderer_.Draw(lv_event_get_layer(e), area, self->face_);
}
