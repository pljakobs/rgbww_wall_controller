#pragma once

#include <Graphics/ImageSurface.h>
#include <Graphics/Object.h>

#include "ShellFramebuffer.h"

namespace lightinator::ui {

class DriverFramebufferImage : public Graphics::RawImageObject,
                               public Graphics::RenderTarget {
public:
    explicit DriverFramebufferImage(ShellFramebuffer& framebuffer);

    Graphics::Surface* createSurface(
        const Graphics::Blend* blend,
        size_t bufferSize = 0);

    Graphics::Size getSize() const override
    {
        return imageSize;
    }

    Graphics::PixelFormat getPixelFormat() const override
    {
        return RawImageObject::getPixelFormat();
    }

    Graphics::Surface* createSurface(size_t bufferSize = 0) override
    {
        return createSurface(nullptr, bufferSize);
    }

private:
    ShellFramebuffer& framebuffer_;
};

} // namespace lightinator::ui
