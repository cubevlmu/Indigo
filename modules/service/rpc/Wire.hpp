/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#pragma once

#include <indigo/service/Service.hpp>
#include <nlohmann/json.hpp>

namespace indigo {

    using Json = nlohmann::json;

    ServiceValue decode(const Json& value, ServiceType type);
    Json encode(const ServiceValue& value, ServiceType type);

} // namespace indigo
