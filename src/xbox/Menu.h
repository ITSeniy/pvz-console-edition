// Xbox 360 584109FF / 0.0.1.4. Evidence: docs/native-port/data/xbox-layouts.csv.
// Named guest offsets of the menu widget, its parser and two widget animators.
#pragma once
#include "Types.h"

namespace pvz::xbox {
// Sexy::MenuWidget.
inline constexpr uint32_t kMenuChildrenProxy = 0x4;  // checked std::list proxy
inline constexpr uint32_t kMenuChildrenHead = 0x18;  // std::list sentinel
inline constexpr uint32_t kMenuParent = 0x20;        // pointer
inline constexpr uint32_t kMenuWidth = 0x48;         // int
inline constexpr uint32_t kMenuHeight = 0x4C;        // int
inline constexpr uint32_t kMenuFont = 0x64;          // pointer
inline constexpr uint32_t kMenuAnimatorSlot = 0xC4;  // smart-pointer slot
inline constexpr uint32_t kMenuShowAnimator = 0xC8;  // pointer
inline constexpr uint32_t kMenuHideAnimator = 0xCC;  // pointer
inline constexpr uint32_t kMenuIdleAnimator = 0xD0;  // pointer
inline constexpr uint32_t kMenuShown = 0xD8;         // byte
inline constexpr uint32_t kMenuReady = 0xD9;         // byte
inline constexpr uint32_t kMenuParser = 0xDC;        // pointer
inline constexpr uint32_t kMenuText = 0xE0;          // wide string
inline constexpr uint32_t kMenuTextSize = 0xF4;      // uint32
inline constexpr uint32_t kMenuFontId = 0xFC;        // int
inline constexpr uint32_t kMenuImage = 0x100;        // pointer
inline constexpr uint32_t kLawnMenuParticle = 0x104; // id
inline constexpr uint32_t kLawnMenuOriginX = 0x108;  // float
inline constexpr uint32_t kLawnMenuOriginY = 0x10C;  // float

// Sexy::MenuParser, parsed commands and the widget collection it fills.
inline constexpr uint32_t kParserMap = 0x68;          // std::map proxy
inline constexpr uint32_t kParserMapEnd = 0x80;       // pointer
inline constexpr uint32_t kParserWidget = 0x90;       // pointer
inline constexpr uint32_t kParserCurrent = 0x94;      // pointer
inline constexpr uint32_t kParserColours = 0x98;      // std::vector, 0x14-byte items
inline constexpr uint32_t kLawnParserOwner = 0xB0;    // pointer
inline constexpr uint32_t kCommandArguments = 0x8;    // std::vector inside the command
inline constexpr uint32_t kCurrentWidget = 0x8;       // pointer
inline constexpr uint32_t kCurrentButton = 0xC;       // pointer
inline constexpr uint32_t kCurrentImage = 0x10;       // pointer
inline constexpr uint32_t kCurrentText = 0x14;        // pointer
inline constexpr uint32_t kCurrentLawnEffects = 0x1C; // pointer
inline constexpr uint32_t kCurrentLawnImage = 0x20;   // pointer
inline constexpr uint32_t kCurrentLawnText = 0x24;    // pointer

// Widget animators: common head, then class-specific tail.
inline constexpr uint32_t kAnimatorWidget = 0xC;   // pointer
inline constexpr uint32_t kAnimatorTicks = 0x10;   // int
inline constexpr uint32_t kAnimatorForward = 0x14; // byte
inline constexpr uint32_t kSlideEdge = 0x18;       // int
inline constexpr uint32_t kSlideDelay = 0x1C;      // int
inline constexpr uint32_t kSlideFromX = 0x20;      // float
inline constexpr uint32_t kSlideFromY = 0x24;      // float
inline constexpr uint32_t kSlideToX = 0x28;        // float
inline constexpr uint32_t kSlideToY = 0x2C;        // float
inline constexpr uint32_t kCurveBlendTicks = 0x8;  // int
inline constexpr uint32_t kCurveKind = 0x18;       // int
inline constexpr uint32_t kCurveDuration = 0x1C;   // int
inline constexpr uint32_t kCurveStarted = 0x20;    // byte
inline constexpr uint32_t kCurveOriginX = 0x24;    // float
inline constexpr uint32_t kCurveOriginY = 0x28;    // float
inline constexpr uint32_t kCurveFromX = 0x2C;      // float
inline constexpr uint32_t kCurveFromY = 0x30;      // float
inline constexpr uint32_t kCurveToX = 0x34;        // float
inline constexpr uint32_t kCurveToY = 0x38;        // float
inline constexpr uint32_t kWidgetX = 0x40;         // int
inline constexpr uint32_t kWidgetY = 0x44;         // int
inline constexpr uint32_t kWidgetSizeW = 0x48;     // int
inline constexpr uint32_t kWidgetSizeH = 0x4C;     // int
} // namespace pvz::xbox
