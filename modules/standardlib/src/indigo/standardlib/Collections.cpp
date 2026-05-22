/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <algorithm>
#include <unordered_set>

namespace indigo {

    static const auto& items(const Value& arg)
    {
        const auto& array = std::get<std::shared_ptr<ArrayData>>(arg.data);
        if (!array) throw RuntimeError("expected an integer array");
        return array->elements;
    }


    void bindCollections(Bindings& bindings)
    {
        constexpr Bindings::Type integers{ Kind::kArray, Kind::kInt32 };
        bindings.add("Collections.DistinctInt", integers, { integers }, [](auto args) {
            auto result = std::make_shared<ArrayData>();
            std::unordered_set<i64> seen;
            for (const auto& item : items(args[0]))
                if (seen.insert(std::get<i64>(item.data)).second)
                    result->elements.push_back(item);
            return Value(std::move(result));
            });
        bindings.add("Collections.TakeInt", integers, { integers, Kind::kInt32 }, [](auto args) {
            const auto& input = items(args[0]);
            const auto count = std::get<i64>(args[1].data);
            if (count < 0) throw RuntimeError("Collections.TakeInt requires a nonnegative count");
            const auto size = std::min(input.size(), static_cast<std::size_t>(count));
            auto result = std::make_shared<ArrayData>();
            result->elements.assign(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(size));
            return Value(std::move(result));
            });
    }
} // namespace indigo
