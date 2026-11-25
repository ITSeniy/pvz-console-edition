#pragma once
// T23: D3D12 native render backend factory (Windows only).

#ifdef _WIN32
#include "seam_sink.h"
#include <memory>

namespace rex::ui {
class GraphicsProvider;
}

namespace pvz::render {

std::unique_ptr<ISeamSink> CreateD3D12Backend(rex::ui::GraphicsProvider* provider,
                                              bool inject_error);

}  // namespace pvz::render
#endif
