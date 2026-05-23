/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <charconv>

namespace indigo {

    template<class T>
    static std::optional<T> parseInt(const Value& arg)
    {
        const auto& text = std::get<std::string>(arg.data);
        T number{};
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, number);
        if (result.ec != std::errc{} || result.ptr != end) return std::nullopt;
        return number;
    }


    void bindConvert(Bindings& bindings)
    {
        bindings.add("Convert.ParseInt32", Kind::kInt32, { Kind::kString }, [](auto args) {
            const auto value = parseInt<i32>(args[0]);
            if (!value) throw RuntimeError("invalid Int32 text");
            return Value::integer(*value);
            });
        bindings.add("Convert.ParseInt64", Kind::kInt64, { Kind::kString }, [](auto args) {
            const auto value = parseInt<i64>(args[0]);
            if (!value) throw RuntimeError("invalid Int64 text");
            return Value::integer(*value);
            });
        bindings.add("Convert.TryParseInt32", { Kind::kNullable, Kind::kInt32 }, { Kind::kString }, [](auto args) {
            const auto value = parseInt<i32>(args[0]);
            return value ? Value::integer(*value) : Value::null();
            });
    }
} // namespace indigo
