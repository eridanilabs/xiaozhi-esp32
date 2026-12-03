#include "bmo_display.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>

#include "application.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

#define TAG "BmoDisplay"

namespace {

constexpr uint32_t kAnimatePeriodMs = 33;
constexpr uint32_t kStatsPeriodMs = 60 * 1000;

// The port advances LVGL's clock in 50 ms steps, too coarse for a 110 ms blink; read the
// microsecond timer instead.
uint32_t TickMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

}  // namespace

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

    chip_.Create(lv_screen_active());
    band_.Create(lv_screen_active());
    if (bottom_bar_ != nullptr) {
        lv_obj_add_flag(bottom_bar_, LV_OBJ_FLAG_HIDDEN);  // the band's place; nothing writes it now
    }

    lv_tick_set_cb(TickMs);
    motion_ = bmo::FaceMotion(esp_random());
    const uint32_t now = lv_tick_get();
    ApplyState(now);
    motion_.StartWake(now);
    UpdateFace(now);  // So the first frame already has the lids shut.
    stats_since_ = now;
    animate_timer_ = lv_timer_create(Animate, kAnimatePeriodMs, this);
    lv_display_add_event_cb(display_, OnRender, LV_EVENT_RENDER_START, this);
    lv_display_add_event_cb(display_, OnRender, LV_EVENT_RENDER_READY, this);

    ApplyColors();
    ESP_LOGI(TAG, "BMO face ready");
}

bool BmoDisplay::SetEmotion(const char* emotion) {
    if (emotion == nullptr) {
        return false;
    }
    ESP_LOGI(TAG, "emotion: %s", emotion);
    DisplayLockGuard lock(this);
    emotion_ = emotion;
    const uint32_t now = lv_tick_get();
    ApplyState(now);
    UpdateFace(now);
    SetStatusChip(nullptr);  // a caption belongs to the emotion it came with
    // Every name gets a face (unknown ones show the idle face), so the request is always honoured.
    return true;
}

void BmoDisplay::SetStatusChip(const char* status, bool alert) {
    DisplayLockGuard lock(this);
    const bool was_shown = chip_.shown();
    // Red for trouble (errors, the bridge's sad alerts); other alerts (activation, upgrades) in ink.
    chip_.Show(status, alert && (state_ == "error" || state_ == "sad" || state_ == "crying"));
    // Back to the stock status text, unless a notification has its place.
    const bool notifying =
        notification_label_ != nullptr && !lv_obj_has_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    if (was_shown && !chip_.shown() && status_label_ != nullptr && !notifying) {
        lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }
    SyncStatusLabel();
}

void BmoDisplay::SetStatus(const char* status) {
    DisplayLockGuard lock(this);
    RgbLcdDisplay::SetStatus(status);  // shows the stock status text again
    SyncStatusLabel();
}

// Every role goes to the subtitle band: "user" is the transcript, "assistant" the sentence being
// spoken (or the start-up wake word hint), "system" a message (alerts, setup, upgrade progress).
// Idle clears it (ClearChatMessages), except while an alert shows.
void BmoDisplay::SetChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    const bool user = role != nullptr && std::strcmp(role, "user") == 0;
    // The firmware's version line at start-up: the wake-up face has the screen to itself. An
    // alert's message (its chip is already up) still shows.
    const DeviceState state = Application::GetInstance().GetDeviceState();
    if (role != nullptr && std::strcmp(role, "system") == 0 && !chip_.shown() &&
        (state == kDeviceStateUnknown || state == kDeviceStateStarting)) {
        content = nullptr;
    }
    band_.Show(content, user);
    // The user's transcript: BMO heard it.
    if (user && content != nullptr && content[0]) {
        const uint32_t now = lv_tick_get();
        motion_.StartHeard(now);
        UpdateFace(now);
    }
}

void BmoDisplay::RemoveChatMessage(const char*, const char* content) {
    DisplayLockGuard lock(this);
    band_.Remove(content);
}

void BmoDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);
    band_.Show(nullptr);
}

void BmoDisplay::SetHideSubtitle(bool hide) {
    DisplayLockGuard lock(this);
    hide_subtitle_ = hide;
    band_.SetVisible(!hide);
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
    for (lv_obj_t* label : {network_label_, status_label_, notification_label_, mute_label_,
                            battery_label_}) {
        if (label != nullptr) {
            lv_obj_set_style_text_color(label, ink, 0);
        }
    }
    lv_obj_invalidate(face_obj_);
}

// Call with the display lock held. A fatal error wins; then the emotion's face, except that the idle
// face gives way to the device state's (the firmware sets `neutral` on most state changes). The
// Wi-Fi setup and activation alerts (`gear`, `link`) show a small idle face over the tall band.
// While the device speaks, the face talks: the mouth follows the playback level.
void BmoDisplay::ApplyState(uint32_t now) {
    const bool setup = device_state_ != kDeviceStateFatalError &&
                       (emotion_ == "gear" || emotion_ == "link");
    if (setup != setup_) {
        setup_ = setup;
        renderer_.SetSetupLayout(setup);
        band_.SetTall(setup);
        if (face_obj_ != nullptr) {
            lv_obj_invalidate(face_obj_);
        }
    }
    const char* state = setup ? "neutral" : bmo::PresetFor(emotion_.c_str());
    if (device_state_ == kDeviceStateFatalError) {
        state = "error";
    } else if (!setup && std::strcmp(state, "neutral") == 0) {
        switch (device_state_) {
            case kDeviceStateListening:
                state = "listening";
                break;
            case kDeviceStateConnecting:
            case kDeviceStateActivating:
                state = "connecting";
                break;
            case kDeviceStateUpgrading:
                state = "thinking";  // the upgrading face; progress is in the status text
                break;
            default:
                break;
        }
    }
    bmo::Face face;
    bmo::MotionOptions options;
    const bool talking = device_state_ == kDeviceStateSpeaking &&
                         bmo::TalkingFace(state, &face, &options);
    if (state_ == state && talking_ == talking) {
        return;
    }
    if (!state_.empty()) {  // not the first face
        motion_.StartTransition(face_, now,
                                bmo::TransitionLength(state_.c_str(), talking_, state, talking));
    }
    state_ = state;
    talking_ = talking;
    if (!talking) {
        bmo::FindPreset(state, &face);
        options = bmo::MotionFor(state);
    }
    base_ = face;
    motion_.SetOptions(options, now);
}

// Call with the display lock held. Redraws only when the face changed: every redraw is a full
// 480x480 frame.
void BmoDisplay::UpdateFace(uint32_t now) {
    bmo::Face next = base_;
    motion_.Apply(now, &next);
    if (next == face_) {
        return;
    }
    face_ = next;
    if (face_obj_ != nullptr) {
        lv_obj_invalidate(face_obj_);
    }
}

// Call with the display lock held. The chip sits where the stock status text is, so that text stays
// hidden while it shows (the base un-hides it in SetStatus and when a notification ends).
void BmoDisplay::SyncStatusLabel() {
    if (chip_.shown() && status_label_ != nullptr &&
        !lv_obj_has_flag(status_label_, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }
}

// Call with the display lock held.
void BmoDisplay::LogStats(uint32_t now) {
    const uint32_t elapsed = now - stats_since_;
    if (elapsed < kStatsPeriodMs) {
        return;
    }
    ESP_LOGI(TAG, "render: %.1f fps, avg %lu ms, max %lu ms; free internal %u, PSRAM %u",
             renders_ * 1000.0f / elapsed,
             static_cast<unsigned long>(renders_ ? render_total_us_ / renders_ / 1000 : 0),
             static_cast<unsigned long>(render_max_us_ / 1000),
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    renders_ = 0;
    render_total_us_ = 0;
    render_max_us_ = 0;
    stats_since_ = now;
}

// The timers and events below run in the LVGL task with the display lock held.

void BmoDisplay::Animate(lv_timer_t* timer) {
    auto* self = static_cast<BmoDisplay*>(lv_timer_get_user_data(timer));
    const uint32_t now = lv_tick_get();
    auto& app = Application::GetInstance();
    const DeviceState state = app.GetDeviceState();
    if (state != self->device_state_ && state == kDeviceStateListening) {
        self->band_.Show(nullptr);  // BMO's last sentence; the next transcript goes here
    }
    self->device_state_ = state;
    self->ApplyState(now);
    self->motion_.SetInputLevel(app.GetAudioService().GetInputLevel());
    self->motion_.SetOutputLevel(app.GetAudioService().GetOutputLevel());
    self->UpdateFace(now);
    self->SyncStatusLabel();
    self->LogStats(now);
    self->AttachTouch();
}

// Call with the display lock held. The board adds its touch panel after it builds the display, so
// this looks for it on every animation tick until it's there. LVGL sends the panel's own events
// whatever object is under the finger.
void BmoDisplay::AttachTouch() {
    if (touch_ != nullptr) {
        return;
    }
    for (lv_indev_t* indev = lv_indev_get_next(nullptr); indev != nullptr;
         indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER &&
            lv_indev_get_display(indev) == display_) {
            touch_ = indev;
            lv_indev_add_event_cb(indev, OnTap, LV_EVENT_SHORT_CLICKED, this);
            ESP_LOGI(TAG, "Touch: tap to talk or to interrupt");
            return;
        }
    }
}

// A tap anywhere on the screen (not a long press) does what a click of BOOT does: idle starts
// listening, speaking stops BMO, listening closes the audio channel. In other states (starting,
// Wi-Fi setup, activation, an upgrade) BOOT does other things, so a stray tap does nothing.
void BmoDisplay::OnTap(lv_event_t*) {
    auto& app = Application::GetInstance();
    const DeviceState state = app.GetDeviceState();
    ESP_LOGI(TAG, "Tap (device state %d)", static_cast<int>(state));
    if (state == kDeviceStateIdle || state == kDeviceStateListening ||
        state == kDeviceStateSpeaking) {
        app.ToggleChatState();
    }
}

void BmoDisplay::OnRender(lv_event_t* e) {
    auto* self = static_cast<BmoDisplay*>(lv_event_get_user_data(e));
    const uint32_t now_us = static_cast<uint32_t>(esp_timer_get_time());
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) {
        self->render_start_us_ = now_us;
        return;
    }
    const uint32_t took = now_us - self->render_start_us_;
    self->renders_++;
    self->render_total_us_ += took;
    self->render_max_us_ = std::max(self->render_max_us_, took);
}

void BmoDisplay::DrawFace(lv_event_t* e) {
    auto* self = static_cast<BmoDisplay*>(lv_event_get_user_data(e));
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(e), &area);
    self->renderer_.Draw(lv_event_get_layer(e), area, self->face_);
}
