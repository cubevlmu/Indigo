/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include "indigo/runtime/Value.hpp"

#include <iomanip>
#include <sstream>
#include <type_traits>
#include <unordered_set>

namespace indigo {

    static std::string render(const Value& v, unsigned depth, std::unordered_set<const void*>& seen)
    {
        if (depth > 16)
            return "<max-depth>";
        if (std::holds_alternative<std::monostate>(v.data))
            return "null";
        if (auto p = std::get_if<bool>(&v.data))
            return *p ? "true" : "false";
        if (auto p = std::get_if<i64>(&v.data))
            return std::to_string(*p);
        if (auto p = std::get_if<u64>(&v.data))
            return std::to_string(*p);
        if (auto p = std::get_if<double>(&v.data)) {
            std::ostringstream ss;
            ss << std::setprecision(17) << *p;
            return ss.str();
        }
        if (auto p = std::get_if<std::string>(&v.data)) {
            std::string result = "\"";
            for (const auto c : *p) {
                if (c == '\\' || c == '"')
                    result.push_back('\\');
                if (c == '\n')
                    result += "\\n";
                else if (c == '\r')
                    result += "\\r";
                else if (c == '\t')
                    result += "\\t";
                else if (c == '\0')
                    result += "\\0";
                else
                    result.push_back(c);
            }
            return result + "\"";
        }
        if (auto p = std::get_if<Value::Bytes>(&v.data))
            return "<bytes:" + std::to_string(p->size()) + ">";
        auto join = [&](const void* identity, const auto& items, bool array) {
            if (!identity)
                return std::string("null");
            if (!seen.insert(identity).second)
                return std::string("<cycle>");
            std::string out = array ? "[" : "{";
            bool first = true;
            for (const auto& item : items) {
                if (!first)
                    out += ", ";
                first = false;
                if constexpr (std::is_same_v<std::remove_cvref_t<decltype(item)>, Value>) {
                    out += render(item, depth + 1, seen);
                }
                else {
                    out += std::to_string(item.first) + ": " + render(item.second, depth + 1, seen);
                }
            }
            seen.erase(identity);
            return out + (array ? "]" : "}");
            };
        if (auto p = std::get_if<std::shared_ptr<ArrayData>>(&v.data))
            return *p ? join(p->get(), (*p)->elements, true) : "null";
        if (auto p = std::get_if<std::shared_ptr<ObjectData>>(&v.data))
            return *p ? join(p->get(), (*p)->fields, false) : "null";
        if (auto p = std::get_if<std::shared_ptr<RecordData>>(&v.data)) {
            if (!*p)
                return "null";
            if (!seen.insert(p->get()).second)
                return "<cycle>";
            std::string out = "{";
            bool first = true;
            for (const auto& [name, value] : (*p)->fields) {
                if (!first)
                    out += ", ";
                first = false;
                out += name + ": " + render(value, depth + 1, seen);
            }
            seen.erase(p->get());
            return out + "}";
        }
        return "<unknown>";
    }

    std::string formatValue(const Value& value)
    {
        std::unordered_set<const void*> seen;
        return render(value, 0, seen);
    }
} // namespace indigo
