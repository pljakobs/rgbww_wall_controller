#pragma once

#include <cstddef>

namespace lightinator::ui {

template <typename Pending, typename RenderPass>
bool finishRenderPasses(Pending pending, RenderPass renderPass, size_t maximumPasses)
{
    for (size_t pass = 0; pending(); ++pass) {
        if (pass >= maximumPasses) {
            return false;
        }
        renderPass();
    }
    return true;
}

} // namespace lightinator::ui
