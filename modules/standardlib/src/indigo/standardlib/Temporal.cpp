/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */
#include "Bindings.hpp"

#include <chrono>
#include <cstdio>

namespace indigo {

    using namespace std::chrono;

    static int digits(std::string_view part)
    {
        int value = 0;
        for (const auto c : part) {
            if (c < '0' || c > '9') throw RuntimeError("invalid ISO date or time");
            value = value * 10 + c - '0';
        }
        return value;
    }

    static year_month_day date(std::string_view value)
    {
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            throw RuntimeError("expected date in YYYY-MM-DD form");
        const auto result = year(digits(value.substr(0, 4))) /
            month(static_cast<unsigned>(digits(value.substr(5, 2)))) /
            day(static_cast<unsigned>(digits(value.substr(8, 2))));
        if (!result.ok() || result.year() == year{ 0 }) throw RuntimeError("invalid calendar date");
        return result;
    }

    static void time(std::string_view value)
    {
        if (value.size() < 8 || value[2] != ':' || value[5] != ':' ||
            digits(value.substr(0, 2)) > 23 || digits(value.substr(3, 2)) > 59 ||
            digits(value.substr(6, 2)) > 59)
            throw RuntimeError("expected time in HH:MM:SS form");
        if (value.size() > 8) {
            if (value[8] != '.' || value.size() < 10 || value.size() > 18)
                throw RuntimeError("expected 1 to 9 fractional second digits");
            digits(value.substr(9));
        }
    }

    static void dateTime(std::string_view value)
    {
        if (value.size() < 19 || value[10] != 'T') throw RuntimeError("expected ISO date and time");
        date(value.substr(0, 10));
        const auto clock = value.substr(11);
        const auto end = clock.find_first_of("Z+-");
        time(clock.substr(0, end));
        if (end == std::string_view::npos) return;
        const auto zone = clock.substr(end);
        if (zone == "Z") return;
        if (zone.size() != 6 || zone[0] == 'Z' || zone[3] != ':' ||
            digits(zone.substr(1, 2)) > 23 || digits(zone.substr(4, 2)) > 59)
            throw RuntimeError("invalid UTC offset");
    }

    static Value shiftDate(std::span<const Value> args)
    {
        const auto current = sys_days{ date(std::get<std::string>(args[0].data)) };
        const auto delta = std::get<i64>(args[1].data);
        constexpr sys_days first = year{ 1 } / January / 1;
        constexpr sys_days latest = year{ 9999 } / December / 31;
        if (delta < (first - current).count() || delta >(latest - current).count())
            throw RuntimeError("date arithmetic exceeds the supported year range");
        const year_month_day result{ current + days{ static_cast<days::rep>(delta) } };
        char buffer[11];
        std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u", static_cast<int>(result.year()),
            static_cast<unsigned>(result.month()), static_cast<unsigned>(result.day()));
        return Value::string(buffer);
    }


    void bindTemporal(Bindings& bindings)
    {
        const auto dateText = [](auto args) {
            const auto& value = std::get<std::string>(args[0].data);
            date(value);
            return Value::string(value);
            };
        const auto timeText = [](auto args) {
            const auto& value = std::get<std::string>(args[0].data);
            time(value);
            return Value::string(value);
            };
        const auto dateTimeText = [](auto args) {
            const auto& value = std::get<std::string>(args[0].data);
            dateTime(value);
            return Value::string(value);
            };
        bindings.add("Temporal.ParseDate", Kind::kDate, { Kind::kString }, dateText);
        bindings.add("Temporal.FormatDate", Kind::kString, { Kind::kDate }, dateText);
        bindings.add("Temporal.AddDays", Kind::kDate, { Kind::kDate, Kind::kInt32 }, shiftDate);
        bindings.add("Temporal.ParseTime", Kind::kTime, { Kind::kString }, timeText);
        bindings.add("Temporal.FormatTime", Kind::kString, { Kind::kTime }, timeText);
        bindings.add("Temporal.ParseDateTime", Kind::kDateTime, { Kind::kString }, dateTimeText);
        bindings.add("Temporal.FormatDateTime", Kind::kString, { Kind::kDateTime }, dateTimeText);
    }
} // namespace indigo
