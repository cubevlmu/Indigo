#pragma once

#include <atomic>
#include <stop_token>

namespace indigo {

void runRpcConsole(std::stop_token stop, std::atomic<bool>& stopping, int port);

} // namespace indigo
