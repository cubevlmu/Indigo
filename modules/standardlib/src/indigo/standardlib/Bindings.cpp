/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "Bindings.hpp"

#include <iostream>

namespace indigo {

    void Bindings::add(std::string_view name, Type result, std::initializer_list<Type> parameters,
        Runtime::ExternCallback callback)
    {
        const auto& module = m_runtime.module();
        const auto matches = [&](TypeId id, Type expected) {
            const auto& type = module.types.at(id.value);
            return type.kind == expected.kind &&
                (!expected.element || module.types.at(type.element.value).kind == *expected.element);
            };
        for (const auto& external : module.externs) {
            if (module.string(external.qualifiedName) != name)
                continue;
            bool valid = matches(external.returnType, result) &&
                external.parameterTypes.size() == parameters.size();
            auto expected = parameters.begin();
            if (valid)
                for (const auto type : external.parameterTypes)
                    if (!matches(type, *expected++)) {
                        valid = false;
                        break;
                    }
            if (!valid)
                throw RuntimeError("standard library signature mismatch: " + std::string(name));
            m_pending.emplace_back(name, std::move(callback));
            return;
        }
    }

    void Bindings::commit()
    {
        for (auto& [name, callback] : m_pending)
            m_runtime.bindExtern(name, std::move(callback));
        m_pending.clear();
    }

} // namespace indigo

namespace indigo {
    void bindStandardLibrary(Runtime& runtime, StandardLibraryOptions options)
    {
        Bindings bindings(runtime);
        bindMath(bindings);
        bindText(bindings);
        bindTemporal(bindings);
        bindCollections(bindings);
        bindConvert(bindings);
        bindConsole(bindings, options.output ? *options.output : std::cout);
        bindings.commit();
    }
} // namespace indigo
