#include "DriverFramebufferImage.h"

#include <Data/Stream/LimitedMemoryStream.h>

#include <algorithm>
#include <cstring>

namespace lightinator::ui {
namespace {

class DriverFramebufferSurface : public Graphics::ImageSurface {
public:
    DriverFramebufferSurface(
        DriverFramebufferImage& image,
        ShellFramebuffer& framebuffer,
        const Graphics::Blend* blend,
        size_t bufferSize)
        : ImageSurface(
            image,
            Graphics::PixelFormat::RGB565,
            bufferSize ? bufferSize : 512U)
        , framebuffer_(framebuffer)
        , blend_(blend)
    {
    }

    Graphics::Surface::Type getType() const override
    {
        return Graphics::Surface::Type::Memory;
    }

protected:
    void read(uint32_t offset, void* buffer, size_t length) override
    {
        if (offset >= imageBytes) {
            return;
        }
        length = std::min(
            length,
            static_cast<size_t>(imageBytes - offset));
        memcpy(
            buffer,
            static_cast<const uint8_t*>(framebuffer_.data()) + offset,
            length);
    }

    void write(uint32_t offset, const void* data, size_t length) override
    {
        if (offset >= imageBytes) {
            return;
        }
        length = std::min(
            length,
            static_cast<size_t>(imageBytes - offset));
        auto target =
            static_cast<uint8_t*>(framebuffer_.data()) + offset;
        if (blend_ == nullptr) {
            memcpy(target, data, length);
        } else {
            blend_->transform(
                pixelFormat,
                static_cast<const uint8_t*>(data),
                target,
                length);
        }
    }

private:
    ShellFramebuffer& framebuffer_;
    const Graphics::Blend* blend_;
};

} // namespace

DriverFramebufferImage::DriverFramebufferImage(
    ShellFramebuffer& framebuffer)
    : RawImageObject(
        new LimitedMemoryStream(
            framebuffer.data(),
            framebuffer.byteCount(),
            framebuffer.byteCount(),
            false),
        Graphics::PixelFormat::RGB565,
        Graphics::Size(
            ShellFramebuffer::kWidth,
            ShellFramebuffer::kHeight))
    , framebuffer_(framebuffer)
{
}

Graphics::Surface* DriverFramebufferImage::createSurface(
    const Graphics::Blend* blend,
    size_t bufferSize)
{
    if (!framebuffer_.isBound()) {
        return nullptr;
    }
    return new DriverFramebufferSurface(
        *this,
        framebuffer_,
        blend,
        bufferSize);
}

} // namespace lightinator::ui
