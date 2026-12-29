#pragma once
#include <windows.h>
#include <vector>

namespace notch_chinese {
struct ImportChange final { void** slot; void* original; void* replacement; };

// All pages become writable before any pointer is changed. Rollback therefore
// does not depend on obtaining write permission after a partial update.
template<class Protect>
bool ApplyImportSlots(const std::vector<ImportChange>& changes, bool& retainStorage, Protect protect) {
    retainStorage = false;
    std::vector<DWORD> protections(changes.size());
    std::size_t writable = 0;
    const auto restore = [&]() {
        bool success = true;
        while (writable) {
            const auto index = --writable;
            DWORD ignored{};
            if (!protect(changes[index].slot, sizeof(void*), protections[index], &ignored)) success = false;
        }
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        return success;
    };
    for (const auto& change : changes) {
        if (!change.slot || !change.original || !change.replacement || *change.slot != change.original ||
            !protect(change.slot, sizeof(void*), PAGE_READWRITE, &protections[writable])) {
            restore();
            return false;
        }
        ++writable;
    }
    std::size_t committed = 0;
    for (const auto& change : changes) {
        if (InterlockedCompareExchangePointer(change.slot, change.replacement, change.original) != change.original) {
            while (committed) {
                const auto& previous = changes[--committed];
                if (InterlockedCompareExchangePointer(previous.slot, previous.original, previous.replacement) != previous.replacement)
                    retainStorage = true;
            }
            restore();
            return false;
        }
        ++committed;
    }
    if (!restore()) {
        retainStorage = true; // Every installed pointer is valid, but setup must report the failure.
        return false;
    }
    return true;
}
}
