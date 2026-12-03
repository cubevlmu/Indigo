#pragma once
#include <indigo/runtime/Error.hpp>
#include <stdexcept>
#include <string>
#include <string_view>

namespace indigo {
inline void check(bool ok, std::string_view message)
{
    if (!ok)
        throw std::runtime_error(std::string(message));
}
template <typename Action> void expectError(Action action, std::string_view fragment)
{
    try {
        action();
    } catch (const RuntimeError &error) {
        check(std::string_view(error.what()).find(fragment) != std::string_view::npos,
              error.what());
        return;
    }
    throw std::runtime_error("expected RuntimeError: " + std::string(fragment));
}
} // namespace indigo
