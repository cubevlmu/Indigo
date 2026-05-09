/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/detail/Vm.hpp>

namespace indigo {

    // Owned by Runtime through a unique_ptr: service references stay valid when a
    // Runtime is moved. Destruction releases VM/global/native roots before Heap.
    struct RuntimeState final
    {
        explicit RuntimeState(Module module);
        Module module;
        Heap heap;
        TypeSystem types;
        DatabaseExecutor database;
        VirtualMachine vm;
        bool initialized = false;
        bool executing = false;
    };

} // namespace indigo
