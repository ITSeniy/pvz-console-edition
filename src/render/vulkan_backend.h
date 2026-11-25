#pragma once
// T23: Vulkan native render backend factory (Linux / non-Windows).

#ifndef _WIN32
#include "seam_sink.h"
#include <memory>

namespace rex::ui {
class GraphicsProvider;
}

namespace pvz::render {

std::unique_ptr<ISeamSink> CreateVulkanBackend(rex::ui::GraphicsProvider* provider,
                                               bool inject_error);

}  // namespace pvz::render
#endif
