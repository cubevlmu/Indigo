/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "indigo/runtime/Runtime.hpp"
#include "indigo/ir/Validator.hpp"
#include "indigo/runtime/detail/State.hpp"

namespace indigo {

    static Module checked(Module module)
    {
        const auto issues = Validator{}.validate(module);
        if (!issues.empty())
            throw RuntimeError("invalid IR module: " + issues.front().message);
        return module;
    }

    class ExecutionEntry final
    {
    public:
        explicit ExecutionEntry(bool& executing) : m_executing(executing)
        {
            if (executing)
                throw RuntimeError("recursive host entry into the same Runtime is not allowed");
            executing = true;
        }
        ~ExecutionEntry()
        {
            m_executing = false;
        }

    private:
        bool& m_executing;
    };

    static void initializeState(RuntimeState& state)
    {
        if (state.initialized)
            return;
        state.vm.resetBudget();
        TransactionCheckpoint checkpoint(state.database.transactions());
        for (const auto& function : state.module.functions)
            if (function.isInit && !function.isExtern)
                (void)state.vm.runFunction(function.id, {});
        checkpoint.complete();
        state.initialized = true;
    }

    static void requireClean(RuntimeState& state)
    {
        if (state.database.transactions().cleanupFailed())
            throw RuntimeError("transaction cleanup failed; reload the module");
    }

    static void requireIdle(RuntimeState& state)
    {
        requireClean(state);
        if (state.executing)
            throw RuntimeError("cannot change Runtime bindings or configuration during execution");
    }


    RuntimeState::RuntimeState(Module input)
        : module(checked(std::move(input))), types(module, heap), database(module, types, heap),
        vm(module, types, heap, database)
    {
    }

    Runtime Runtime::load(std::span<const u8> bytes)
    {
        auto decoded = deserialize(bytes);
        if (!decoded.ok()) {
            std::string message = "invalid .indi module";
            for (const auto& error : decoded.errors)
                message += "\n  byte " + std::to_string(error.offset) + ": " + error.message;
            throw RuntimeError(std::move(message));
        }
        return Runtime(std::move(decoded.module));
    }

    Runtime::Runtime(Module module)
        : m_state(std::make_unique<RuntimeState>(std::move(module)))
    {
    }
    Runtime::~Runtime() = default;
    Runtime::Runtime(Runtime&&) noexcept = default;
    Runtime& Runtime::operator=(Runtime&&) noexcept = default;

    RuntimeState& Runtime::state() const
    {
        if (!m_state)
            throw RuntimeError("Runtime has been moved from");
        return *m_state;
    }

    const Module& Runtime::module() const
    {
        return state().module;
    }
    Heap& Runtime::heap()
    {
        return state().heap;
    }
    CollectionStats Runtime::collectGarbage()
    {
        return state().heap.collect();
    }

    void Runtime::bindDatabase(std::string_view name, std::shared_ptr<DatabaseConnection> connection)
    {
        auto& s = state();
        requireIdle(s);
        s.database.bind(name, std::move(connection));
    }
    void Runtime::bindExtern(std::string_view name, ExternCallback callback)
    {
        auto& s = state();
        requireIdle(s);
        s.vm.bindExtern(name, std::move(callback));
    }
    void Runtime::applySchema(std::string_view name)
    {
        auto& s = state();
        requireIdle(s);
        s.database.applySchema(name);
    }
    void Runtime::setInstructionBudget(std::size_t limit)
    {
        auto& s = state();
        requireIdle(s);
        s.vm.setInstructionBudget(limit);
    }

    void Runtime::initialize()
    {
        auto& s = state();
        ExecutionEntry entry(s.executing);
        try {
            requireClean(s);
            initializeState(s);
            (void)s.heap.collect();
        }
        catch (...) {
            s.heap.collectNoThrow();
            requireClean(s);
            throw;
        }
    }

    Value Runtime::call(std::string_view name, std::span<const Value> arguments)
    {
        auto& s = state();
        ExecutionEntry entry(s.executing);
        const Function* target = nullptr;
        for (const auto& function : s.module.functions) {
            if (s.module.string(function.name) != name)
                continue;
            if (function.isInit)
                throw RuntimeError("init is not host-callable");
            if (target)
                throw RuntimeError("ambiguous host function name: " + std::string(name));
            target = &function;
        }
        if (!target)
            throw RuntimeError("Indigo function not found: " + std::string(name));
        return invoke(s, target->id, arguments, nullptr);
    }

    Value Runtime::call(FunctionId id, std::span<const Value> arguments,
        const ExecutionControl* control)
    {
        auto& s = state();
        ExecutionEntry entry(s.executing);
        if (!id.valid() || id.value >= s.module.functions.size())
            throw RuntimeError("invalid host function ID");
        const auto& target = s.module.functions[id.value];
        if (target.isInit || target.isExtern)
            throw RuntimeError("init or extern is not host-callable by ID");
        return invoke(s, id, arguments, control);
    }

    Value Runtime::invoke(RuntimeState& s, FunctionId id,
        std::span<const Value> arguments, const ExecutionControl* control)
    {
        requireClean(s);
        if (control) control->check();
        struct ResetControl
        {
            VirtualMachine& vm;
            ~ResetControl()
            {
                vm.setExecutionControl(nullptr);
            }
        } reset{ s.vm };
        s.vm.setExecutionControl(control);
        for (const auto& value : arguments)
            s.heap.adopt(value);
        try {
            initializeState(s);
            s.vm.resetBudget();
            TransactionCheckpoint checkpoint(s.database.transactions());
            auto result = s.vm.runFunction(id, arguments);
            checkpoint.complete();
            // The result stays a root during collection and is then owned by the host.
            s.heap.adopt(result);
            (void)s.heap.collect();
            return result;
        }
        catch (...) {
            s.heap.collectNoThrow();
            requireClean(s);
            throw;
        }
    }

} // namespace indigo
