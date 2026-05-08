#include "ui/screens/ControllerSelectionScreen.h"
#include <SmingCore.h>
#include "lvgl_runtime_adapter/lvgl_runtime_adapter.h"

namespace lightinator::ui::screens {

ControllerSelectionScreen::ControllerSelectionScreen(const core::UiTheme& theme)
    : theme_(theme)
{
}

void ControllerSelectionScreen::mount(lv_obj_t* parent)
{
    HeaderOptions header = {};
    header.text = "Controllers";
    header.showClose = true;
    header.height = theme_.headerHeight;
    header.color = theme_.colors.headerBg;
    header.font = theme_.fonts.header;

    decorated_ = std::make_unique<DecoratedScreen>(header);
    decorated_->setOnCloseRequested([this]() {
        if (onCloseRequested_) {
            onCloseRequested_();
        }
    });
    decorated_->mount(parent);
    setRoot(decorated_->root());

    body_ = lv_obj_create(decorated_->bodySlot());
    lv_obj_set_size(body_, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(body_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body_, 0, 0);
    lv_obj_set_style_pad_all(body_, 0, 0);
    lv_obj_set_style_pad_row(body_, 12, 0);
    lv_obj_set_flex_flow(body_, LV_FLEX_FLOW_COLUMN);

    statusLabel_ = lv_label_create(body_);
    lv_obj_set_style_text_font(statusLabel_, theme_.fonts.content, 0);
    lv_obj_set_style_text_color(statusLabel_, theme_.colors.contentFg, 0);
    lv_label_set_text_static(statusLabel_, "Select a controller to sync from.");

    list_ = lv_list_create(body_);
    lv_obj_set_size(list_, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(list_, theme_.colors.contentBg, 0);
    lv_obj_set_style_bg_opa(list_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(list_, 1, 0);
    lv_obj_set_style_border_color(list_, theme_.colors.shadow, 0);
    lv_obj_set_style_radius(list_, 10, 0);
    lv_obj_set_style_pad_all(list_, 0, 0);
    lv_obj_set_style_pad_row(list_, 0, 0);

    refresh();
}

void ControllerSelectionScreen::setOnCloseRequested(std::function<void()> callback)
{
    onCloseRequested_ = std::move(callback);
}

void ControllerSelectionScreen::setOnControllerSelected(std::function<void(const String&)> callback)
{
    onControllerSelected_ = std::move(callback);
}

void ControllerSelectionScreen::setControllers(const std::vector<ControllerRow>& controllers)
{
    controllers_ = controllers;
    refresh();
}

void ControllerSelectionScreen::setSyncState(bool inProgress, const String& errorMessage)
{
    syncInProgress_ = inProgress;
    errorMessage_ = errorMessage;
    refresh();
}

void ControllerSelectionScreen::onControllerButtonEvent(lv_event_t* event)
{
    auto* self = static_cast<ControllerSelectionScreen*>(lv_event_get_user_data(event));
    if (self == nullptr || self->onControllerSelected_ == nullptr) {
        return;
    }

    lv_obj_t* button = lv_event_get_target(event);
    for (const auto& binding : self->bindings_) {
        if (binding.button == button) {
            String id = binding.id; // copy before potential invalidation
            auto cb = self->onControllerSelected_;
            System.queueCallback([cb, id]() { cb(id); });
            return;
        }
    }
}

void ControllerSelectionScreen::refresh()
{
    if (statusLabel_ != nullptr) {
        if (syncInProgress_) {
            lvgl_label_set_text_q(statusLabel_, "Sync in progress...");
        } else if (errorMessage_.length() != 0) {
            lvgl_label_set_text_q(statusLabel_, errorMessage_.c_str());
        } else {
            lvgl_label_set_text_q(statusLabel_, "Select a controller to sync from.");
        }
    }

    if (list_ == nullptr) {
        return;
    }

    bindings_.clear();
    lv_obj_clean(list_);
    if (controllers_.empty()) {
        lv_obj_t* label = lv_label_create(list_);
        lv_obj_set_style_text_font(label, theme_.fonts.content, 0);
        lv_obj_set_style_text_color(label, theme_.colors.contentFg, 0);
        lv_label_set_text_static(label, "No controllers discovered");
        return;
    }

    for (const auto& controller : controllers_) {
        const String state = controller.online ? String("online") : String("offline");
        const String prefix = controller.selected ? String("* ") : String();
        const String text = prefix + controller.name + "\n" + controller.ip + "  [" + state + "]";

        lv_obj_t* button = lv_list_add_btn(list_, nullptr, text.c_str());
        lv_obj_set_style_text_font(button, theme_.fonts.contentHeader, 0);
        lv_obj_set_style_text_color(button, theme_.colors.contentFg, 0);
        lvgl_obj_set_style_bg_color_q(button,
                          controller.selected ? theme_.colors.buttonBg : theme_.colors.contentBg);
        lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
        lvgl_obj_set_style_border_width_q(button, 0);
        lv_obj_set_style_min_height(button, 72, 0);
        if (!controller.online) {
            lv_obj_add_state(button, LV_STATE_DISABLED);
        }
        lv_obj_add_event_cb(button, onControllerButtonEvent, LV_EVENT_CLICKED, this);
        bindings_.push_back({button, controller.id});
    }
}

} // namespace lightinator::ui::screens