#pragma once

#include <cstddef>
#include <cstdint>

namespace lightinator::ui {

class ShellFramebuffer {
public:
    static constexpr uint16_t kWidth = 480;
    static constexpr uint16_t kHeight = 480;
    static constexpr size_t kBytesPerPixel = sizeof(uint16_t);
    static constexpr size_t kPixelCount =
        static_cast<size_t>(kWidth) * kHeight;
    static constexpr size_t kByteCount = kPixelCount * kBytesPerPixel;

    enum class Storage {
        ExternalDriver,
        ExternalPanelOwned,
        Internal,
    };

    bool bind(void* pixels, size_t capacity, Storage storage)
    {
        reset();
        if (pixels == nullptr || capacity < kByteCount ||
            storage != Storage::ExternalDriver) {
            return false;
        }
        pixels_ = pixels;
        return true;
    }

    void reset()
    {
        pixels_ = nullptr;
    }

    bool isBound() const
    {
        return pixels_ != nullptr;
    }

    void* data()
    {
        return pixels_;
    }

    const void* data() const
    {
        return pixels_;
    }

    size_t byteCount() const
    {
        return kByteCount;
    }

private:
    void* pixels_ = nullptr;
};

} // namespace lightinator::ui
