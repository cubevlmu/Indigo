#include "Console.hpp"

#include <indigo/Common.hpp>

#include <chrono>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#else
#include <cerrno>
#include <poll.h>
#include <unistd.h>
#endif

namespace indigo {

static constexpr auto consolePoll = std::chrono::milliseconds(50);

static bool readConsole(std::string& input)
{
    char buffer[256];
#ifdef _WIN32
    const auto handle = GetStdHandle(STD_INPUT_HANDLE);
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE)
        return false;
    DWORD mode = 0;
    if (GetConsoleMode(handle, &mode))
    {
        if (_kbhit())
            input.push_back(static_cast<char>(_getche()));
        else
            std::this_thread::sleep_for(consolePoll);
        return true;
    }
    if (GetFileType(handle) == FILE_TYPE_PIPE)
    {
        DWORD available = 0;
        if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr))
            return false;
        if (!available)
        {
            std::this_thread::sleep_for(consolePoll);
            return true;
        }
    }
    else if (GetFileType(handle) != FILE_TYPE_DISK)
    {
        return false;
    }
    DWORD count = 0;
    if (!ReadFile(handle, buffer, sizeof(buffer), &count, nullptr) || !count)
        return false;
#else
    pollfd fd{STDIN_FILENO, POLLIN, 0};
    const auto ready = poll(&fd, 1, static_cast<int>(consolePoll.count()));
    if (ready < 0)
        return errno == EINTR;
    if (!ready)
        return true;
    const auto count = read(STDIN_FILENO, buffer, sizeof(buffer));
    if (count <= 0)
        return count < 0 && errno == EINTR;
#endif
    input.append(buffer, static_cast<psize>(count));
    return true;
}

static void executeConsoleCommand(std::string_view command, std::atomic<bool>& stopping, int port)
{
    const auto begin = command.find_first_not_of(" \t");
    if (begin == std::string_view::npos)
        return;
    command = command.substr(begin, command.find_last_not_of(" \t") - begin + 1);
    if (command == "help")
        std::cout << "Commands: help, status, stop\n" << std::flush;
    else if (command == "status")
        std::cout << "LISTENING " << port << '\n' << std::flush;
    else if (command == "stop")
        stopping.store(true, std::memory_order_relaxed);
    else
        std::cerr << "Unknown console command. Type help.\n";
}

void runRpcConsole(std::stop_token stop, std::atomic<bool>& stopping, int port)
{
    std::string pending;
    while (!stop.stop_requested() && !stopping.load(std::memory_order_relaxed))
    {
        if (!readConsole(pending))
        {
            executeConsoleCommand(pending, stopping, port);
            return;
        }
        for (auto end = pending.find_first_of("\r\n"); end != std::string::npos;
             end = pending.find_first_of("\r\n"))
        {
            executeConsoleCommand(std::string_view(pending).substr(0, end), stopping, port);
            pending.erase(0, end + 1);
            if (stopping.load(std::memory_order_relaxed))
                return;
        }
    }
}

} // namespace indigo
