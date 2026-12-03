/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <array>
#include <charconv>
#include <limits>

namespace indigo {

    const std::string& text(const Value& value)
    {
        return std::get<std::string>(value.data);
    }

    static std::vector<std::size_t> scalarOffsets(std::string_view value)
    {
        std::vector<std::size_t> offsets;
        for (std::size_t i = 0; i < value.size();) {
            offsets.push_back(i);
            const auto first = static_cast<unsigned char>(value[i++]);
            if (first < 0x80)
                continue;
            unsigned count = 0;
            u32 scalar = 0, minimum = 0;
            if (first >= 0xc2 && first <= 0xdf) {
                count = 1;
                scalar = first & 0x1f;
                minimum = 0x80;
            }
            else if (first >= 0xe0 && first <= 0xef) {
                count = 2;
                scalar = first & 0x0f;
                minimum = 0x800;
            }
            else if (first >= 0xf0 && first <= 0xf4) {
                count = 3;
                scalar = first & 0x07;
                minimum = 0x10000;
            }
            else
                throw RuntimeError("Text requires valid UTF-8");
            for (unsigned n = 0; n < count; ++n) {
                if (i == value.size())
                    throw RuntimeError("Text requires valid UTF-8");
                const auto byte = static_cast<unsigned char>(value[i++]);
                if ((byte & 0xc0) != 0x80)
                    throw RuntimeError("Text requires valid UTF-8");
                scalar = (scalar << 6) | (byte & 0x3f);
            }
            if (scalar < minimum || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff))
                throw RuntimeError("Text requires valid UTF-8");
        }
        offsets.push_back(value.size());
        return offsets;
    }

    static Value length(std::size_t count)
    {
        if (count > static_cast<std::size_t>(std::numeric_limits<i32>::max()))
            throw RuntimeError("Text length exceeds int range");
        return Value::integer(static_cast<i64>(count));
    }


    void bindText(Bindings& bindings)
    {
        bindings.add("Text.Length", Kind::kInt32, { Kind::kString },
            [](auto a) { return length(scalarOffsets(text(a[0])).size() - 1); });
        bindings.add("Text.ByteLength", Kind::kInt32, { Kind::kString },
            [](auto a) { return length(text(a[0]).size()); });
        bindings.add(
            "Text.Slice", Kind::kString, { Kind::kString, Kind::kInt32, Kind::kInt32 }, [](auto a) {
                const auto& value = text(a[0]);
                const auto start = std::get<i64>(a[1].data), count = std::get<i64>(a[2].data);
                const auto offsets = scalarOffsets(value);
                if (start < 0 || count < 0 || static_cast<u64>(start) >= offsets.size() ||
                    static_cast<u64>(count) > offsets.size() - 1 - static_cast<std::size_t>(start))
                    throw RuntimeError("Text.Slice range is out of bounds");
                const auto begin = offsets[static_cast<std::size_t>(start)];
                return Value::string(
                    value.substr(begin, offsets[static_cast<std::size_t>(start + count)] - begin));
            });
        bindings.add("Text.Contains", Kind::kBool, { Kind::kString, Kind::kString }, [](auto a) {
            return Value::boolean(text(a[0]).find(text(a[1])) != std::string::npos);
            });
        bindings.add("Text.StartsWith", Kind::kBool, { Kind::kString, Kind::kString },
            [](auto a) { return Value::boolean(text(a[0]).starts_with(text(a[1]))); });
        bindings.add("Text.EndsWith", Kind::kBool, { Kind::kString, Kind::kString },
            [](auto a) { return Value::boolean(text(a[0]).ends_with(text(a[1]))); });
        bindings.add("Text.TrimAscii", Kind::kString, { Kind::kString }, [](auto a) {
            constexpr std::string_view whitespace = " \t\n\r\f\v";
            const auto& value = text(a[0]);
            scalarOffsets(value);
            const auto begin = value.find_first_not_of(whitespace);
            if (begin == std::string::npos) return Value::string({});
            return Value::string(value.substr(begin, value.find_last_not_of(whitespace) - begin + 1));
            });
        constexpr Bindings::Type strings{ Kind::kArray, Kind::kString };
        bindings.add("Text.Split", strings, { Kind::kString, Kind::kString }, [](auto a) {
            const auto& value = text(a[0]);
            const auto& separator = text(a[1]);
            if (separator.empty()) throw RuntimeError("Text.Split requires a nonempty separator");
            scalarOffsets(value);
            scalarOffsets(separator);
            auto result = std::make_shared<ArrayData>();
            std::size_t begin = 0;
            for (auto end = value.find(separator, begin); end != std::string::npos;
                end = value.find(separator, begin)) {
                result->elements.push_back(Value::string(value.substr(begin, end - begin)));
                begin = end + separator.size();
            }
            result->elements.push_back(Value::string(value.substr(begin)));
            return Value{ std::move(result) };
            });
        bindings.add("Text.JoinWith", Kind::kString, { strings, Kind::kString }, [](auto a) {
            const auto& items = std::get<std::shared_ptr<ArrayData>>(a[0].data)->elements;
            const auto& separator = text(a[1]);
            scalarOffsets(separator);
            std::string result;
            for (std::size_t i = 0; i < items.size(); ++i) {
                const auto& item = text(items[i]);
                scalarOffsets(item);
                if (i != 0) result += separator;
                result += item;
            }
            return Value::string(std::move(result));
            });
        bindings.add("Text.ToUpperAscii", Kind::kString, { Kind::kString }, [](auto a) {
            auto result = text(a[0]);
            for (char& c : result)
                if (c >= 'a' && c <= 'z')
                    c = static_cast<char>(c - 'a' + 'A');
            return Value::string(std::move(result));
            });
        bindings.add("Text.ToLowerAscii", Kind::kString, { Kind::kString }, [](auto a) {
            auto result = text(a[0]);
            for (char& c : result)
                if (c >= 'A' && c <= 'Z')
                    c = static_cast<char>(c - 'A' + 'a');
            return Value::string(std::move(result));
            });
        bindings.add("Text.FromInt", Kind::kString, { Kind::kInt64 },
            [](auto a) { return Value::string(std::to_string(std::get<i64>(a[0].data))); });
        bindings.add("Text.FromFloat", Kind::kString, { Kind::kFloat64 }, [](auto a) {
            std::array<char, 128> buffer;
            const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
                std::get<double>(a[0].data));
            if (result.ec != std::errc{})
                throw RuntimeError("Text.FromFloat conversion failed");
            return Value::string(std::string(buffer.data(), result.ptr));
            });
    }
} // namespace indigo
