/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#pragma once

#include <indigo/runtime/Runtime.hpp>

#include <iosfwd>

namespace indigo {

    struct StandardLibraryOptions final
    {
        // The stream must outlive the bindings. nullptr uses std::cout.
        std::ostream* output = nullptr;
    };

    // Opt-in native capabilities: only declarations present in the module are
    // bound. Signatures are checked before any callback is installed/executed.
    void bindStandardLibrary(Runtime& runtime, StandardLibraryOptions options = {});

} // namespace indigo
