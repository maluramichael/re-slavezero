// Windows virtual key codes (VK_*), the numbers keys have in Input, Controls and the oracle's scenarios everywhere.
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include "re/vk.h"

constexpr int VK_LBUTTON = 0x01, VK_RBUTTON = 0x02, VK_MBUTTON = 0x04, VK_ADD = 0x6B, VK_SUBTRACT = 0x6D;
constexpr int VK_TAB = re::kVkTab, VK_RETURN = re::kVkReturn, VK_SHIFT = re::kVkShift, VK_CONTROL = re::kVkControl,
              VK_ESCAPE = re::kVkEscape, VK_SPACE = re::kVkSpace, VK_PRIOR = re::kVkPrior, VK_NEXT = re::kVkNext,
              VK_END = re::kVkEnd, VK_HOME = re::kVkHome, VK_LEFT = re::kVkLeft, VK_UP = re::kVkUp,
              VK_RIGHT = re::kVkRight, VK_DOWN = re::kVkDown, VK_INSERT = re::kVkInsert, VK_DELETE = re::kVkDelete,
              VK_F5 = re::kVkF5, VK_F9 = re::kVkF9, VK_OEM_PLUS = re::kVkOemPlus, VK_OEM_MINUS = re::kVkOemMinus;
#endif
