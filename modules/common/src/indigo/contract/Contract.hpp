#pragma once

#include <indigo/Common.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace indigo {

    enum class Scalar
    {
        kUnit = 0,
        kBool = 1,
        kChar = 2,
        kInt32 = 3,
        kInt64 = 4,
        kUInt32 = 5,
        kUInt64 = 6,
        kFloat32 = 7,
        kFloat64 = 8,
        kDecimal = 9,
        kString = 10,
        kBytes = 11,
        kDate = 12,
        kTime = 13,
        kDateTime = 14,
        kArray = 15,
        kRecord = 16
    };
    struct Aggregate;
    struct ServiceType
    {
        Scalar scalar;
        bool nullable;
        std::shared_ptr<const Aggregate> aggregate = {};
    };
    struct ServiceParameter
    {
        std::string name;
        ServiceType type;
    };
    struct Aggregate
    {
        std::optional<ServiceType> element;
        std::string name;
        std::vector<ServiceParameter> fields;
    };
    struct ServiceVersion
    {
        u16 major, minor, patch;
    };
    struct ServiceFunction
    {
        std::string id;
        std::string module;
        ServiceVersion version;
        std::vector<ServiceParameter> parameters;
        ServiceType result;

        bool hasAggregates() const noexcept
        {
            if (result.aggregate) return true;
            for (const auto& p : parameters)
                if (p.type.aggregate) return true;
            return false;
        }
    };

} // namespace indigo
