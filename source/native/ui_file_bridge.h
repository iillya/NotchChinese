#pragma once
#include "ui_package_overlay.h"
#include <windows.h>
#include <cstdio>

namespace notch_chinese::ui_file {
// MSVC x64 returns the vendor's non-trivial RefPtr<Buffer> through the first
// hidden output pointer. Forward that storage and return pointer unchanged.
using CopyBuffer = void* (*)(void* output, const void* data, size_t size);
inline CopyBuffer originalCopy{};
inline int (*displayCommand)(unsigned command, unsigned key){};
inline void* CopyHook(void* output, const void* data, size_t size) {
    const DWORD saved = GetLastError();
    unsigned command{}, key{};
    if (displayCommand && UiDisplayCommand(data, size, command, key)) {
        char response[5]{};
        std::snprintf(response, sizeof(response), "%04d", displayCommand(command, key));
        SetLastError(saved);
        return originalCopy(output, response, 4);
    }
    SetLastError(saved);
    return originalCopy(output, data, size);
}
}
