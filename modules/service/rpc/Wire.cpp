/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "Wire.hpp"

#include <charconv>
#include <cmath>
#include <limits>

namespace indigo {

    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    [[noreturn]] void invalid()
    {
        throw std::invalid_argument("invalid wire value");
    }

    template<class T> T decimalInteger(const Json& value)
    {
        if (!value.is_string()) invalid();
        const auto& s = value.get_ref<const std::string&>();
        T n{};
        const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
        if (ec != std::errc{} || end != s.data() + s.size() || std::to_string(n) != s) invalid();
        return n;
    }

    static u64 positive(const Json& value, u64 max)
    {
        if (!value.is_number_integer() ||
            (!value.is_number_unsigned() && value.get<i64>() < 0)) invalid();
        const auto n = value.get<u64>();
        if (n > max) invalid();
        return n;
    }

    static i64 int32(const Json& value)
    {
        if (!value.is_number_integer()) invalid();
        if (value.is_number_unsigned())
            return static_cast<i64>(positive(value, std::numeric_limits<i32>::max()));
        const auto n = value.get<i64>();
        if (n < std::numeric_limits<i32>::min() || n > std::numeric_limits<i32>::max())
            invalid();
        return n;
    }

    static Bytes unbase64(std::string_view text)
    {
        if (text.size() % 4 != 0) invalid();
        Bytes bytes;
        bytes.reserve(text.size() / 4 * 3);
        const auto digit = [](char c) {
            const auto i = alphabet.find(c);
            if (i == std::string_view::npos) invalid();
            return static_cast<unsigned>(i);
            };
        for (psize i = 0; i < text.size(); i += 4) {
            const auto a = digit(text[i]), b = digit(text[i + 1]);
            const bool pad2 = text[i + 2] == '=', pad3 = text[i + 3] == '=';
            if ((pad2 && !pad3) || (pad3 && i + 4 != text.size())) invalid();
            const auto c = pad2 ? 0 : digit(text[i + 2]);
            const auto d = pad3 ? 0 : digit(text[i + 3]);
            if ((pad2 && (b & 15)) || (!pad2 && pad3 && (c & 3))) invalid();
            bytes.push_back(static_cast<u8>((a << 2) | (b >> 4)));
            if (!pad2) bytes.push_back(static_cast<u8>((b << 4) | (c >> 2)));
            if (!pad3) bytes.push_back(static_cast<u8>((c << 6) | d));
        }
        return bytes;
    }

    static std::string base64(const Bytes& bytes)
    {
        std::string text;
        for (psize i = 0; i < bytes.size(); i += 3) {
            const unsigned a = bytes[i];
            const bool hasB = i + 1 < bytes.size(), hasC = i + 2 < bytes.size();
            const unsigned b = hasB ? bytes[i + 1] : 0, c = hasC ? bytes[i + 2] : 0;
            text += alphabet[a >> 2];
            text += alphabet[((a & 3) << 4) | (b >> 4)];
            text += hasB ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
            text += hasC ? alphabet[c & 63] : '=';
        }
        return text;
    }


    ServiceValue decode(const Json& value, ServiceType type)
    {
        if (value.is_null() && type.nullable) return std::monostate{};
        switch (type.scalar) {
        case Scalar::kUnit: invalid();
        case Scalar::kBool:
            if (!value.is_boolean()) invalid();
            return value.get<bool>();
        case Scalar::kChar: {
            const auto n = positive(value, 0x10ffff);
            if (n >= 0xd800 && n <= 0xdfff) invalid();
            return n;
        }
        case Scalar::kInt32: return int32(value);
        case Scalar::kInt64: return decimalInteger<i64>(value);
        case Scalar::kUInt32: return positive(value, std::numeric_limits<u32>::max());
        case Scalar::kUInt64: return decimalInteger<u64>(value);
        case Scalar::kFloat32:
        case Scalar::kFloat64: {
            if (!value.is_number()) invalid();
            const auto n = value.get<double>();
            if (!std::isfinite(n)) invalid();
            return n;
        }
        case Scalar::kBytes:
            if (!value.is_string()) invalid();
            return unbase64(value.get_ref<const std::string&>());
        case Scalar::kDecimal:
        case Scalar::kString:
        case Scalar::kDate:
        case Scalar::kTime:
        case Scalar::kDateTime:
            if (!value.is_string()) invalid();
            return value.get<std::string>();
        case Scalar::kArray: {
            if (!value.is_array()) invalid();
            auto result = std::make_shared<Array>();
            result->items.reserve(value.size());
            for (const auto& item : value)
                result->items.push_back(decode(item, *type.aggregate->element));
            return result;
        }
        case Scalar::kRecord: {
            if (!value.is_object() || value.size() != type.aggregate->fields.size()) invalid();
            auto result = std::make_shared<Record>();
            result->fields.reserve(value.size());
            for (const auto& field : type.aggregate->fields) {
                const auto item = value.find(field.name);
                if (item == value.end()) invalid();
                result->fields.push_back(decode(*item, field.type));
            }
            return result;
        }
        }
        invalid();
    }

    Json encode(const ServiceValue& value, ServiceType type)
    {
        if (std::holds_alternative<std::monostate>(value)) return nullptr;
        switch (type.scalar) {
        case Scalar::kInt64: return std::to_string(std::get<i64>(value));
        case Scalar::kUInt64: return std::to_string(std::get<u64>(value));
        case Scalar::kBytes: return base64(std::get<Bytes>(value));
        case Scalar::kArray: {
            auto result = Json::array();
            for (const auto& item : std::get<std::shared_ptr<const Array>>(value)->items)
                result.push_back(encode(item, *type.aggregate->element));
            return result;
        }
        case Scalar::kRecord: {
            auto result = Json::object();
            const auto& record = *std::get<std::shared_ptr<const Record>>(value);
            for (psize i = 0; i < record.fields.size(); ++i) {
                const auto& field = type.aggregate->fields[i];
                result[field.name] = encode(record.fields[i], field.type);
            }
            return result;
        }
        default:
            return std::visit([](const auto& v) -> Json {
                using T = std::decay_t<decltype(v)>;
                if constexpr (std::is_same_v<T, std::monostate> || std::is_same_v<T, Bytes> ||
                    std::is_same_v<T, std::shared_ptr<const Array>> ||
                    std::is_same_v<T, std::shared_ptr<const Record>>) invalid();
                else return v;
                }, value);
        }
    }
} // namespace indigo
