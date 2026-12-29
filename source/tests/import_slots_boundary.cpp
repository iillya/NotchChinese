#include "../native/import_slots.h"
#include <cassert>
#include <iostream>

int main() {
    int oldA{}, oldB{}, newA{}, newB{}, foreign{};
    for (int scenario = 0; scenario < 4; ++scenario) {
        void* a = &oldA; void* b = &oldB;
        std::vector<notch_chinese::ImportChange> changes{{&a, &oldA, &newA}, {&b, &oldB, &newB}};
        unsigned calls = 0; bool retained = false;
        const auto protect = [&](void*, SIZE_T, DWORD, DWORD* previous) {
            ++calls; *previous = PAGE_READONLY;
            if (scenario == 1 && calls == 2) return FALSE;
            if (scenario == 2 && calls == 2) b = &foreign;
            if (scenario == 3 && calls >= 3) return FALSE;
            return TRUE;
        };
        const bool success = notch_chinese::ApplyImportSlots(changes, retained, protect);
        if (scenario == 0) assert(success && a == &newA && b == &newB && !retained);
        if (scenario == 1) assert(!success && a == &oldA && b == &oldB && !retained);
        if (scenario == 2) assert(!success && a == &oldA && b == &foreign && !retained);
        if (scenario == 3) assert(!success && a == &newA && b == &newB && retained);
    }
    std::cout << "PASS: import preflight, rollback, foreign-slot preservation and failure storage lifetime\n";
}
