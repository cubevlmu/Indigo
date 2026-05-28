/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

#include <indigo/Version.hpp>
#include "Wire.hpp"
#include <indigo/contract/ContractProjection.hpp>
#include "Config.hpp"
#include "Console.hpp"
#include <indigo/FileIO.hpp>

#include <httplib.h>
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <map>
#include <locale>
#include <set>
#include <sstream>
#include <thread>

using namespace indigo;


constexpr auto loopback = "127.0.0.1";
static std::atomic<bool> stopping = false;
static_assert(decltype(stopping)::is_always_lock_free);

static void requestStop(int)
{
    stopping.store(true, std::memory_order_relaxed);
}

#ifdef _WIN32
static BOOL WINAPI handleConsoleSignal(DWORD event)
{
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    requestStop(0);
    return TRUE;
}
#endif

static bool tokenChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_';
}

static bool authorized(const httplib::Request& request, std::string_view expected)
{
    if (request.get_header_value_count("Authorization") != 1) return false;
    const auto actual = request.get_header_value("Authorization");
    if (actual.size() != expected.size()) return false;
    unsigned mismatch = 0;
    for (psize i = 0; i < expected.size(); ++i)
        mismatch |= static_cast<unsigned char>(actual[i]) ^ static_cast<unsigned char>(expected[i]);
    return mismatch == 0;
}

static void reply(httplib::Response& response, const Json& body, int status = 200)
{
    response.set_content(body.dump(), "application/json");
    response.status = status;
}
static void error(httplib::Response& response, const Json& id, int code, const char* message, int status = 200)
{
    reply(response, { { "jsonrpc", "2.0" },{ "id", id },{ "error",{ { "code", code },{ "message", message } } } }, status);
}

struct BadEnvelope
{
};
static Json parse(const std::string& input)
{
    std::vector<std::set<std::string>> keys;
    return Json::parse(input, [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > 16) throw BadEnvelope{};
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        else if (event == Json::parse_event_t::object_end) keys.pop_back();
        else if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second)
            throw BadEnvelope{};
        return true;
        });
}

static bool validId(const Json& id)
{
    constexpr i64 safe = 9007199254740991;
    if (id.is_string()) return id.get_ref<const std::string&>().size() <= 256;
    if (id.is_number_unsigned()) return id.get<u64>() <= static_cast<u64>(safe);
    if (!id.is_number_integer()) return false;
    const auto n = id.get<i64>();
    return n >= -safe && n <= safe;
}

static Json contract(const ServiceFunction& signature)
{
    std::ostringstream descriptor;
    descriptor.imbue(std::locale::classic());
    indigo::writeFunctionContract(descriptor, signature);
    return Json::parse(descriptor.str());
}

struct AllowedFunction
{
    ServiceFunction signature;
    Json descriptor;
};

// JSON's numeric equality accepts 1.0 == 1. Require the same representation
// category as well so this descriptor has a stable shape across clients.
static bool contractEquals(const Json& value, const Json& expected)
{
    if (expected.is_number_integer())
        return value.is_number_integer() && value == expected;
    if (value.type() != expected.type() || value.size() != expected.size()) return false;
    if (expected.is_array()) {
        for (psize i = 0; i < expected.size(); ++i)
            if (!contractEquals(value[i], expected[i])) return false;
        return true;
    }
    if (expected.is_object()) {
        for (auto i = expected.begin(); i != expected.end(); ++i) {
            const auto actual = value.find(i.key());
            if (actual == value.end() || !contractEquals(*actual, *i)) return false;
        }
        return true;
    }
    return value == expected;
}

static void dispatch(Service& service, const std::map<std::string, AllowedFunction, std::less<>>& allowed,
    const httplib::Request& http, httplib::Response& response,
    std::chrono::steady_clock::time_point started, const RpcLimits& limits)
{
    Json request;
    try {
        request = parse(http.body);
    }
    catch (const BadEnvelope&) {
        return error(response, nullptr, -32600, "Invalid Request");
    }
    catch (const Json::exception&) {
        return error(response, nullptr, -32700, "Parse error");
    }
    if (!request.is_object() || !request.contains("id") || !validId(request["id"]) ||
        !request.contains("jsonrpc") || request["jsonrpc"] != "2.0" ||
        !request.contains("method") || !request["method"].is_string() ||
        request.size() != 3 + static_cast<psize>(request.contains("params")))
        return error(response, nullptr, -32600, "Invalid Request");
    const auto& id = request["id"];
    if (request["method"] != "indigo.invoke")
        return error(response, id, -32601, "Method not found");
    if (!request.contains("params")) return error(response, id, -32602, "Invalid params");
    const auto& params = request["params"];
    if (!params.is_object() || params.size() != 2 + static_cast<psize>(params.contains("timeoutMs")) +
        static_cast<psize>(params.contains("contract")) ||
        !params.contains("function") ||
        !params["function"].is_string() || !params.contains("args") ||
        !params["args"].is_array() || params["args"].size() > limits.arguments)
        return error(response, id, -32602, "Invalid params");
    auto timeout = limits.defaultTimeout;
    if (params.contains("timeoutMs")) {
        const auto& ms = params["timeoutMs"];
        // Positive JSON integers parse as unsigned; signed values are negative or -0.
        if (!ms.is_number_unsigned() || ms.get<u64>() == 0 ||
            ms.get<u64>() > static_cast<u64>(limits.maxTimeout.count()))
            return error(response, id, -32602, "Invalid params");
        timeout = std::chrono::milliseconds(ms.get<u64>());
    }
    const auto& name = params["function"].get_ref<const std::string&>();
    const auto target = allowed.find(name);
    if (target == allowed.end()) return error(response, id, -32601, "Method not found");
    const auto& [signature, descriptor] = target->second;
    if ((!params.contains("contract") && signature.hasAggregates()) ||
        (params.contains("contract") && !contractEquals(params["contract"], descriptor)))
        return error(response, id, -32004, "Contract mismatch");
    const auto& args = params["args"];
    if (args.size() != signature.parameters.size())
        return error(response, id, -32602, "Invalid params");

    std::vector<ServiceValue> arguments;
    arguments.reserve(args.size());
    try {
        for (psize i = 0; i < args.size(); ++i)
            arguments.push_back(decode(args[i], signature.parameters[i].type));
    }
    catch (const std::invalid_argument&) {
        return error(response, id, -32602, "Invalid params");
    }
    try {
        InvocationOptions options;
        options.deadline = started + timeout;
        options.cancelProbe = [&, next = started, closed = false]() mutable {
            const auto now = std::chrono::steady_clock::now();
            if (!closed && now >= next) {
                next = now + std::chrono::milliseconds(10);
                closed = http.is_connection_closed();
            }
            return closed;
            };
        auto value = service.invoke(name, arguments, options);
        auto body = Json{ { "jsonrpc", "2.0" },{ "id", id },{ "result", encode(value, signature.result) } }.dump();
        if (body.size() > limits.responseBytes)
            return error(response, id, -32005, "Response too large");
        response.set_content(std::move(body), "application/json");
    }
    catch (const Error& e) {
        if (e.code() == ErrorCode::kInvalidArgument) return error(response, id, -32602, "Invalid params");
        if (e.code() == ErrorCode::kNotFound) return error(response, id, -32601, "Method not found");
        if (e.code() == ErrorCode::kCancelled) return error(response, id, -32002, "Cancelled");
        if (e.code() == ErrorCode::kDeadlineExceeded) return error(response, id, -32003, "Deadline exceeded");
        return error(response, id, -32000, "Execution failed");
    }
    catch (const std::exception&) {
        return error(response, id, -32603, "Internal error");
    }
}


int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "indigod " INDIGO_PRODUCT_VERSION << '\n';
        return 0;
    }
    try {
        const auto config = parseRpcConfig(argc, argv);
        const auto* env = std::getenv(config.tokenEnv.c_str());
        const std::string token(env ? env : "");
        if (token.size() < 32 || token.size() > 256 || !std::all_of(token.begin(), token.end(), tokenChar))
            throw std::invalid_argument(config.tokenEnv + " must contain 32–256 URL-safe token characters");
        const std::string authorization = "Bearer " + token;
        Bytes bytes;
        if (!readFileBytes(config.module, bytes))
            throw std::runtime_error("cannot read module file");
        Service service(bytes, config.databases, config.allowed, config.standardLibrary);
        std::map<std::string, AllowedFunction, std::less<>> allowed;
        for (auto& function : service.functions())
        {
            auto id = function.id;
            auto descriptor = contract(function);
            allowed.emplace(std::move(id), AllowedFunction{std::move(function), std::move(descriptor)});
        }

        httplib::Server server;
        server.set_payload_max_length(config.limits.requestBytes);
        server.set_read_timeout(config.limits.ioTimeoutSeconds, 0);
        server.set_write_timeout(config.limits.ioTimeoutSeconds, 0);
        server.set_keep_alive_max_count(1);
        server.new_task_queue = [&config] { return new httplib::ThreadPool(config.limits.workers, config.limits.queue); };
        server.Get("/readyz", [](const auto&, auto& response) {
            response.status = stopping.load(std::memory_order_relaxed) ? 503 : 204;
            });
        server.Post("/rpc", [&](const auto& request, auto& response) {
            const auto started = std::chrono::steady_clock::now();
            if (!authorized(request, authorization)) {
                response.set_header("WWW-Authenticate", "Bearer");
                return error(response, nullptr, -32001, "Unauthorized", 401);
            }
            if (request.get_header_value_count("Content-Type") != 1 ||
                request.get_header_value("Content-Type") != "application/json")
                return error(response, nullptr, -32600, "Expected application/json", 415);
            dispatch(service, allowed, request, response, started, config.limits);
            });
        const bool fixed = config.port != 0;
        const int port = fixed ? (server.bind_to_port(loopback, config.port) ? config.port : -1)
            : server.bind_to_any_port(loopback);
        if (port <= 0) throw std::runtime_error("cannot bind loopback port");
#ifdef _WIN32
        if (!SetConsoleCtrlHandler(handleConsoleSignal, TRUE))
            throw std::runtime_error("cannot install console shutdown handler");
#else
        if (std::signal(SIGINT, requestStop) == SIG_ERR || std::signal(SIGTERM, requestStop) == SIG_ERR)
            throw std::runtime_error("cannot install shutdown handler");
#endif
        std::jthread stopListener([&server](std::stop_token stop) {
            while (!stop.stop_requested()) {
                if (stopping.load(std::memory_order_relaxed) && server.is_running()) {
                    server.stop();
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            });
        std::cout << "READY " << port << std::endl;
        std::jthread console;
        if (config.console)
            console = std::jthread(runRpcConsole, std::ref(stopping), port);
        if (!server.listen_after_bind()) throw std::runtime_error("HTTP listen failed");
        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << "indigod: " << error.what() << '\n';
        return 1;
    }
}
