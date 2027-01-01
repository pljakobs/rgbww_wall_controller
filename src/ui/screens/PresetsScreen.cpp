#include "ui/screens/PresetsScreen.h"
#include <SmingCore.h>

#include "ui/core/UiTheme.h"
#include "esp_heap_caps.h"

namespace {

uint8_t contrastingValue(uint8_t bgV)
{
    if (bgV < 50) {
        const uint8_t a = bgV + 50;
        const uint8_t b = 100 - bgV;
        return a > b ? a : b;
    }

    const uint8_t a = bgV - 50;
    const uint8_t b = 100 - bgV;
    return a < b ? a : b;
}

lv_color_t adjustedForegroundForBackground(lv_color_t fg, lv_color_t bg)
{
    const lv_color_hsv_t bgHsv = lv_color_to_hsv(bg);
    lv_color_hsv_t fgHsv = lv_color_to_hsv(fg);
    fgHsv.v = contrastingValue(bgHsv.v);
    return lv_color_hsv_to_rgb(fgHsv.h, fgHsv.s, fgHsv.v);
}

} // namespace

namespace lightinator::ui::screens {

PresetsScreen::PresetsScreen(const core::UiTheme& theme)
    : theme_(theme)
{
}

PresetsScreen::~PresetsScreen()
{
    clearRenderedTiles();
}

void PresetsScreen::mount(lv_obj_t* parent)
{
    HeaderOptions header = {};
    header.text = "Presets";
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

    contextLabel_ = lv_label_create(body_);
    lv_obj_set_style_text_font(contextLabel_, theme_.fonts.contentSubheader, 0);
    lv_obj_set_style_text_color(contextLabel_, theme_.colors.contentFg, 0);

    statusLabel_ = lv_label_create(body_);
    lv_obj_set_style_text_font(statusLabel_, theme_.fonts.content, 0);
    lv_obj_set_style_text_color(statusLabel_, theme_.colors.contentFg, 0);

    grid_ = lv_obj_create(body_);
    lv_obj_set_width(grid_, lv_pct(100));
    lv_obj_set_flex_grow(grid_, 1);
    lv_obj_set_style_bg_opa(grid_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid_, 0, 0);
    lv_obj_set_style_pad_all(grid_, 0, 0);
    lv_obj_set_style_pad_row(grid_, 8, 0);
    lv_obj_set_style_pad_column(grid_, 8, 0);
    lv_obj_set_flex_flow(grid_, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(grid_, LV_DIR_VER);
    lv_obj_clear_flag(grid_, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_add_event_cb(grid_, &PresetsScreen::onGridScrollEvent, LV_EVENT_SCROLL, this);

    refresh();
}

void PresetsScreen::setOnCloseRequested(std::function<void()> callback)
{
    onCloseRequested_ = std::move(callback);
}

void PresetsScreen::setOnPresetSelected(std::function<void(const String&)> callback)
{
    onPresetSelected_ = std::move(callback);
}

void PresetsScreen::setSelectedControllerName(const String& controllerName)
{
    controllerName_ = controllerName;
    refresh();
}

void PresetsScreen::setPresets(const std::vector<UiStateStore::PresetViewModel>& presets)
{
    presets_ = presets;
    refresh();
}

void PresetsScreen::setSyncState(bool inProgress, const String& errorMessage)
{
    syncInProgress_ = inProgress;
    errorMessage_ = errorMessage;
    refresh();
}

void PresetsScreen::refresh()
{
    if (contextLabel_ != nullptr) {
        const String text = controllerName_.length() != 0
            ? String("Controller: ") + controllerName_
            : String("No controller selected");
        lv_label_set_text(contextLabel_, text.c_str());
    }

    if (statusLabel_ != nullptr) {
        if (syncInProgress_) {
            lv_label_set_text_static(statusLabel_, "Sync in progress...");
        } else if (errorMessage_.length() != 0) {
            lv_label_set_text(statusLabel_, errorMessage_.c_str());
        } else if (presets_.empty()) {
            lv_label_set_text_static(statusLabel_, "No presets available.");
        } else {
            lv_label_set_text_fmt(statusLabel_, "%u preset(s)", static_cast<unsigned>(presets_.size()));
        }
    }

    if (grid_ == nullptr) {
        return;
    }

    lv_obj_update_layout(grid_);
    lv_coord_t gridWidth = lv_obj_get_content_width(grid_);
    if (gridWidth <= 0) {
        gridWidth = lv_obj_get_width(grid_);
    }
    const lv_coord_t columnGap = lv_obj_get_style_pad_column(grid_, LV_PART_MAIN);
    lv_coord_t tileWidth = (gridWidth - columnGap) / 2;
    if (tileWidth < 80) {
        tileWidth = 80;
    }
    tileWidth_ = tileWidth;
    tileHeight_ = 96;

    const bool countChanged = presetBindings_.size() != presets_.size();
    if (countChanged) {
        clearRenderedTiles();
    }

    while (presetBindings_.size() < presets_.size()) {
        presetBindings_.emplace_back(grid_);
        auto& binding = presetBindings_.back();
        lv_obj_t* tile = binding.tile.get();

        lv_obj_set_style_radius(tile, 0, 0);
        lv_obj_set_style_border_width(tile, 0, 0);
        lv_obj_set_style_border_color(tile, theme_.colors.buttonFg, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_add_event_cb(tile, &PresetsScreen::onPresetTileEvent, LV_EVENT_CLICKED, this);
    }

    for (size_t i = 0; i < presets_.size(); ++i) {
        auto& binding = presetBindings_[i];
        const auto& preset = presets_[i];
        const lv_color_t swatchColor = core::colorFromHexString(preset.colorHex, theme_.colors.buttonBg);

        if (binding.id != preset.id && binding.renderedBuffer != nullptr) {
            free(binding.renderedBuffer);
            binding.renderedBuffer = nullptr;
            binding.rendered = false;
        }

        binding.id = preset.id;
        binding.tile.set_size(tileWidth_, tileHeight_);
        binding.tile.set_style_bg_color(swatchColor);
    }

    renderVisibleTiles();
    refreshActivePresetBorder();
}

void PresetsScreen::renderTile(size_t index)
{
    if (index >= presetBindings_.size() || index >= presets_.size()) {
        return;
    }

    auto& binding = presetBindings_[index];
    lv_obj_t* tile = binding.tile.get();
    if (tile == nullptr || binding.rendered) {
        return;
    }

    const auto& preset = presets_[index];
    const lv_color_t swatchColor = core::colorFromHexString(preset.colorHex, theme_.colors.buttonBg);
    const size_t bufferSize = LV_CANVAS_BUF_SIZE_TRUE_COLOR(tileWidth_, tileHeight_);
    uint8_t* renderedBuffer = static_cast<uint8_t*>(heap_caps_malloc(bufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (renderedBuffer == nullptr) {
        renderedBuffer = static_cast<uint8_t*>(malloc(bufferSize));
    }

    if (renderedBuffer == nullptr) {
        return;
    }

    if (binding.renderedBuffer != nullptr) {
        free(binding.renderedBuffer);
        binding.renderedBuffer = nullptr;
    }

    lv_canvas_set_buffer(tile, renderedBuffer, tileWidth_, tileHeight_, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(tile, swatchColor, LV_OPA_COVER);

    lv_draw_label_dsc_t labelDsc;
    lv_draw_label_dsc_init(&labelDsc);
    labelDsc.font = theme_.fonts.contentHeader;
    labelDsc.color = adjustedForegroundForBackground(theme_.colors.buttonFg, swatchColor);
    labelDsc.opa = LV_OPA_COVER;
    labelDsc.align = LV_TEXT_ALIGN_LEFT;
    lv_canvas_draw_text(tile, 8, 8, tileWidth_ - 16, &labelDsc, preset.name.c_str());

    binding.renderedBuffer = renderedBuffer;
    binding.rendered = true;
}

void PresetsScreen::renderVisibleTiles()
{
    if (grid_ == nullptr || presetBindings_.empty()) {
        return;
    }

    lv_area_t viewport;
    lv_obj_get_coords(grid_, &viewport);
    const lv_coord_t prefetchMargin = tileHeight_ * 2;

    for (size_t i = 0; i < presetBindings_.size(); ++i) {
        auto& binding = presetBindings_[i];
        lv_obj_t* tile = binding.tile.get();
        if (tile == nullptr || binding.rendered) {
            continue;
        }

        lv_area_t tileCoords;
        lv_obj_get_coords(tile, &tileCoords);
        const bool nearViewport =
            tileCoords.y2 >= (viewport.y1 - prefetchMargin) &&
            tileCoords.y1 <= (viewport.y2 + prefetchMargin);

        if (nearViewport) {
            renderTile(i);
        }
    }
}

void PresetsScreen::clearRenderedTiles()
{
    for (auto& binding : presetBindings_) {
        if (binding.renderedBuffer != nullptr) {
            free(binding.renderedBuffer);
            binding.renderedBuffer = nullptr;
        }
        binding.rendered = false;
    }
    presetBindings_.clear();
}

void PresetsScreen::refreshActivePresetBorder()
{
    for (const auto& binding : presetBindings_) {
        lv_obj_t* tile = binding.tile.get();
        if (tile == nullptr) {
            continue;
        }

        const bool isActive = selectedPresetId_.length() != 0 && binding.id == selectedPresetId_;
        binding.tile.set_style_border_width(isActive ? 4 : 0);
        binding.tile.set_style_border_color(isActive ? theme_.colors.contentFg : theme_.colors.buttonFg);
    }
}

void PresetsScreen::onPresetTileEvent(lv_event_t* event)
{
    auto* self = static_cast<PresetsScreen*>(lv_event_get_user_data(event));
    if (self == nullptr || self->onPresetSelected_ == nullptr) {
        return;
    }

    lv_obj_t* tile = lv_event_get_current_target(event);
    for (const auto& binding : self->presetBindings_) {
        if (binding.tile.get() == tile) {
            self->selectedPresetId_ = binding.id;
            self->refreshActivePresetBorder();
            String presetId = binding.id;
            auto cb = self->onPresetSelected_;
            System.queueCallback([cb, presetId]() { cb(presetId); });
            return;
        }
    }
}

void PresetsScreen::onGridScrollEvent(lv_event_t* event)
{
    auto* self = static_cast<PresetsScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }

    self->renderVisibleTiles();
}

} // namespace lightinator::ui::screens
