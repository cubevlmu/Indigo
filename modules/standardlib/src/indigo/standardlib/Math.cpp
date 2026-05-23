/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace indigo {

    static double finite(double value)
    {
        if (!std::isfinite(value))
            throw RuntimeError("Math requires finite arguments and results");
        return value;
    }


    void bindMath(Bindings& bindings)
    {
        bindings.add("Math.AbsInt", Kind::kInt32, { Kind::kInt32 }, [](auto arguments) {
            const auto value = std::get<i64>(arguments[0].data);
            if (value == std::numeric_limits<i32>::min())
                throw RuntimeError("Math.AbsInt overflow");
            return Value::integer(value < 0 ? -value : value);
            });
        bindings.add("Math.ClampInt", Kind::kInt32, { Kind::kInt32, Kind::kInt32, Kind::kInt32 },
            [](auto a) {
                const auto value = std::get<i64>(a[0].data), lower = std::get<i64>(a[1].data),
                upper = std::get<i64>(a[2].data);
        if (lower > upper)
            throw RuntimeError("Math.ClampInt lower bound exceeds upper bound");
        return Value::integer(std::clamp(value, lower, upper));
            });
        bindings.add("Math.Abs", Kind::kFloat64, { Kind::kFloat64 }, [](auto a) {
            return Value::floating(std::fabs(finite(std::get<double>(a[0].data))));
            });
        bindings.add("Math.Sqrt", Kind::kFloat64, { Kind::kFloat64 }, [](auto a) {
            const auto value = finite(std::get<double>(a[0].data));
            if (value < 0)
                throw RuntimeError("Math.Sqrt requires a non-negative argument");
            return Value::floating(std::sqrt(value));
            });
        bindings.add("Math.Pow", Kind::kFloat64, { Kind::kFloat64, Kind::kFloat64 }, [](auto a) {
            return Value::floating(finite(
                std::pow(finite(std::get<double>(a[0].data)), finite(std::get<double>(a[1].data)))));
            });
        bindings.add("Math.Floor", Kind::kFloat64, { Kind::kFloat64 }, [](auto a) {
            return Value::floating(std::floor(finite(std::get<double>(a[0].data))));
            });
        bindings.add("Math.Ceil", Kind::kFloat64, { Kind::kFloat64 }, [](auto a) {
            return Value::floating(std::ceil(finite(std::get<double>(a[0].data))));
            });
    }
} // namespace indigo
