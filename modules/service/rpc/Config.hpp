#pragma once

#include <indigo/Common.hpp>
#include <indigo/service/RpcDatabase.hpp>

#include <chrono>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace indigo {

struct RpcLimits
{
    psize requestBytes = 64 * 1024;
    psize responseBytes = 1024 * 1024;
    psize arguments = 64;
    u16 workers = 4;
    u16 queue = 16;
    u16 ioTimeoutSeconds = 5;
    std::chrono::milliseconds defaultTimeout{5000};
    std::chrono::milliseconds maxTimeout{30000};
};

struct RpcConfig
{
    std::filesystem::path module;
    u16 port = 8787;
    bool standardLibrary = false;
    bool console = false;
    std::string tokenEnv = "INDIGO_RPC_TOKEN";
    std::vector<RpcDatabase> databases;
    std::set<std::string, std::less<>> allowed;
    RpcLimits limits;
};

RpcConfig parseRpcConfig(int argc, char** argv);

} // namespace indigo
