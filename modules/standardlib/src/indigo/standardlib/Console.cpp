/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <ostream>

namespace indigo {
    void bindConsole(Bindings& bindings, std::ostream& output)
    {
        bindings.add("Console.Print", Kind::kUnit, { Kind::kString }, [&output](auto a) {
            const auto& value = std::get<std::string>(a[0].data);
            output.write(value.data(), static_cast<std::streamsize>(value.size()));
            if (!output)
                throw RuntimeError("Console output failed");
            return Value::null();
            });
        bindings.add("Console.PrintLine", Kind::kUnit, { Kind::kString }, [&output](auto a) {
            const auto& value = std::get<std::string>(a[0].data);
            output.write(value.data(), static_cast<std::streamsize>(value.size()));
            output.put('\n');
            if (!output)
                throw RuntimeError("Console output failed");
            return Value::null();
            });
        bindings.add("Assert.That", Kind::kUnit, { Kind::kBool, Kind::kString }, [](auto a) {
            if (!std::get<bool>(a[0].data))
                throw RuntimeError("assertion failed: " + std::get<std::string>(a[1].data));
            return Value::null();
            });
    }
} // namespace indigo
