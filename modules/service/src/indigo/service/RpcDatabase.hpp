#pragma once

#include <string>

namespace indigo {

struct RpcDatabase
{
    std::string logicalName;
    std::string driver;
    std::string location;
    bool applySchema = false;
};

} // namespace indigo
