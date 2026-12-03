#include "Config.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace indigo {

static void checkKeys(const YAML::Node& node, std::initializer_list<std::string_view> allowed)
{
    if (!node.IsMap())
        throw std::invalid_argument("expected a YAML mapping");
    std::set<std::string> seen;
    for (const auto& field : node)
    {
        const auto key = field.first.as<std::string>();
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            throw std::invalid_argument("unknown YAML setting: " + key);
        if (!seen.insert(key).second)
            throw std::invalid_argument("duplicate YAML setting: " + key);
    }
}

template <typename T>
static void readSetting(const YAML::Node& node, const char* key, T& value)
{
    if (const auto setting = node[key]; setting.IsDefined())
        value = setting.as<T>();
}

static std::string environment(const std::string& name)
{
    if (name.empty() || name.find_first_of("=\0", 0, 2) != std::string::npos)
        throw std::invalid_argument("invalid database environment variable name");
    const auto* value = std::getenv(name.c_str());
    if (!value || !*value)
        throw std::invalid_argument("database environment variable is missing: " + name);
    return value;
}

static std::filesystem::path resolve(const std::filesystem::path& base, const std::string& path)
{
    if (path.empty() || path.find('\0') != std::string::npos)
        throw std::invalid_argument("invalid YAML path");
    return (base / path).lexically_normal();
}

static RpcConfig loadYaml(const std::filesystem::path& file)
{
    const auto root = YAML::LoadFile(file.string());
    checkKeys(root, {"module", "port", "stdlib", "console", "token_env", "allow", "databases", "limits"});
    const auto base = std::filesystem::absolute(file).parent_path();
    RpcConfig config;
    if (const auto module = root["module"]; module.IsDefined())
        config.module = resolve(base, module.as<std::string>());
    readSetting(root, "port", config.port);
    readSetting(root, "stdlib", config.standardLibrary);
    readSetting(root, "console", config.console);
    readSetting(root, "token_env", config.tokenEnv);
    if (const auto allowed = root["allow"]; allowed.IsDefined())
    {
        for (const auto& entry : allowed.as<std::vector<std::string>>())
            if (entry.empty() || !config.allowed.insert(entry).second)
                throw std::invalid_argument("allow entries must be unique and nonempty");
    }
    if (const auto databases = root["databases"]; databases.IsDefined())
    {
        if (!databases.IsMap())
            throw std::invalid_argument("databases must be a YAML mapping");
        std::set<std::string> names;
        for (const auto& item : databases)
        {
            RpcDatabase database;
            database.logicalName = item.first.as<std::string>();
            if (!names.insert(database.logicalName).second)
                throw std::invalid_argument("duplicate database name");
            const auto entry = item.second;
            checkKeys(entry, {"driver", "path", "env", "apply_schema"});
            database.driver = entry["driver"].as<std::string>();
            readSetting(entry, "apply_schema", database.applySchema);
            if (database.driver == "sqlite")
            {
                if (entry["env"].IsDefined())
                    throw std::invalid_argument("SQLite configuration requires path");
                const auto path = entry["path"].as<std::string>();
                database.location = path == ":memory:" ? path : resolve(base, path).string();
            }
            else if (database.driver == "mysql" || database.driver == "postgresql")
            {
                if (entry["path"].IsDefined())
                    throw std::invalid_argument("remote database configuration requires env");
                database.location = environment(entry["env"].as<std::string>());
            }
            else
            {
                throw std::invalid_argument("unknown database driver");
            }
            config.databases.push_back(std::move(database));
        }
    }
    if (const auto limits = root["limits"]; limits.IsDefined())
    {
        checkKeys(limits, {"request_bytes", "response_bytes", "arguments", "workers", "queue",
                           "io_timeout_seconds", "default_timeout_ms", "max_timeout_ms"});
        readSetting(limits, "request_bytes", config.limits.requestBytes);
        readSetting(limits, "response_bytes", config.limits.responseBytes);
        readSetting(limits, "arguments", config.limits.arguments);
        readSetting(limits, "workers", config.limits.workers);
        readSetting(limits, "queue", config.limits.queue);
        readSetting(limits, "io_timeout_seconds", config.limits.ioTimeoutSeconds);
        if (const auto timeout = limits["default_timeout_ms"]; timeout.IsDefined())
            config.limits.defaultTimeout = std::chrono::milliseconds(timeout.as<u32>());
        if (const auto timeout = limits["max_timeout_ms"]; timeout.IsDefined())
            config.limits.maxTimeout = std::chrono::milliseconds(timeout.as<u32>());
    }
    const auto& limits = config.limits;
    if (!limits.requestBytes || !limits.responseBytes || !limits.workers || !limits.queue ||
        !limits.ioTimeoutSeconds || limits.defaultTimeout.count() <= 0 ||
        limits.defaultTimeout > limits.maxTimeout)
        throw std::invalid_argument("invalid RPC limits");
    return config;
}

RpcConfig parseRpcConfig(int argc, char** argv)
{
    RpcConfig config;
    int first = 1;
    if (argc > 1 && std::string_view(argv[1]) == "--config")
    {
        if (argc < 3)
            throw std::invalid_argument("--config requires a YAML file");
        config = loadYaml(argv[2]);
        first = 3;
    }
    bool schema = false;
    for (int i = first; i < argc; ++i)
    {
        const std::string_view flag(argv[i]);
        if (flag == "--apply-schema" || flag == "--stdlib" || flag == "--console")
        {
            if (flag == "--apply-schema")
                schema = true;
            else if (flag == "--stdlib")
                config.standardLibrary = true;
            else
                config.console = true;
            continue;
        }
        if (i + 1 == argc)
            throw std::invalid_argument("missing option value");
        const std::string_view value(argv[++i]);
        if (flag == "--module")
            config.module = value;
        else if (flag == "--allow")
            config.allowed.emplace(value);
        else if (flag == "--port")
        {
            const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), config.port);
            if (ec != std::errc{} || end != value.data() + value.size())
                throw std::invalid_argument("invalid port");
        }
        else if (flag == "--db" || flag == "--mysql" || flag == "--postgresql")
        {
            const auto split = value.find('=');
            if (split == std::string_view::npos || split == 0 || split + 1 == value.size())
                throw std::invalid_argument("database flag expects NAME=PATH (SQLite) or NAME=ENV (remote)");
            auto location = std::string(value.substr(split + 1));
            if (flag != "--db")
                location = environment(location);
            const auto driver = flag == "--db" ? std::string_view("sqlite") : flag.substr(2);
            config.databases.push_back({std::string(value.substr(0, split)), std::string(driver),
                                        std::move(location), false});
        }
        else
        {
            throw std::invalid_argument("unknown command option");
        }
    }
    if (schema)
        for (auto& database : config.databases)
            database.applySchema = true;
    if (config.module.empty() || config.allowed.empty() || config.allowed.contains(""))
        throw std::invalid_argument("a module and at least one allowed function are required");
    if (config.tokenEnv.empty() || config.tokenEnv.find_first_of("=\0", 0, 2) != std::string::npos)
        throw std::invalid_argument("invalid token_env");
    return config;
}

} // namespace indigo
