/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#pragma once

#include <indigo/runtime/Error.hpp>
#include <chrono>
#include <functional>
#include <optional>
#include <stop_token>

namespace indigo {

    enum class StopReason
    {
        kNone,
        kCancelled,
        kDeadline
    };

    class ExecutionStopped final : public RuntimeError
    {
    public:
        explicit ExecutionStopped(StopReason reason)
            : RuntimeError(reason == StopReason::kDeadline ? "execution deadline exceeded" : "execution cancelled"),
            reason(reason)
        {
        }
        StopReason reason;
    };

    struct ExecutionControl
    {
        using Clock = std::chrono::steady_clock;
        std::stop_token stop;
        std::optional<Clock::time_point> deadline;
        const std::function<bool()>* cancelProbe = nullptr;

        StopReason reason() const noexcept
        {
            if (stop.stop_requested()) return StopReason::kCancelled;
            if (cancelProbe && *cancelProbe) {
                try {
                    if ((*cancelProbe)()) return StopReason::kCancelled;
                }
                catch (...) {
                    return StopReason::kCancelled;
                }
            }
            return deadline && Clock::now() >= *deadline ? StopReason::kDeadline : StopReason::kNone;
        }
        void check() const
        {
            const auto result = reason();
            if (result != StopReason::kNone) throw ExecutionStopped(result);
        }
    };
} // namespace indigo
