/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/contract/Contract.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace indigo {
    struct RpcDatabase;

    using Bytes = std::vector<u8>;
    struct Array;
    struct Record;
    // monostate is Null (or a Unit result). Decimal and temporal values use text.
    using ServiceValue = std::variant<std::monostate, bool, i64, u64, double,
        std::string, Bytes, std::shared_ptr<const Array>, std::shared_ptr<const Record>>;
    struct Array
    {
        std::vector<ServiceValue> items;
    };
    // Field values are stored in public declaration order.
    struct Record
    {
        std::vector<ServiceValue> fields;
    };

    enum class ErrorCode
    {
        kInvalidModule,
        kConfiguration,
        kNotFound,
        kInvalidArgument,
        kExecutionFailed,
        kCancelled,
        kDeadlineExceeded
    };

    struct InvocationOptions
    {
        std::stop_token stop;
        std::optional<std::chrono::steady_clock::time_point> deadline;
        // Optional transport probe, called synchronously. Must be nonblocking and
        // must not reenter this Service. An exception from the probe cancels the call.
        std::function<bool()> cancelProbe;
    };
    class Error final : public std::runtime_error
    {
    public:
        Error(ErrorCode code, const std::string& message) : std::runtime_error(message), m_code(code)
        {
        }
        ErrorCode code() const noexcept
        {
            return m_code;
        }
    private:
        ErrorCode m_code;
    };

    // Operations on a live instance are safe to call concurrently. Its owner must
    // keep the instance alive until all operations have finished.
    class Service final
    {
    public:
        Service(std::span<const u8> bytes, std::span<const RpcDatabase> databases,
            const std::set<std::string, std::less<>>& allowed, bool standardLibrary);
        ~Service();
        Service(const Service&) = delete;
        Service& operator=(const Service&) = delete;

        std::vector<ServiceFunction> functions() const;
        ServiceValue invoke(std::string_view publicId, std::span<const ServiceValue> arguments = {},
            const InvocationOptions& options = {});
    private:
        struct State;
        std::unique_ptr<State> m_state;
    };
} // namespace indigo
