#include "indigo/service/Service.hpp"
#include <indigo/contract/ContractProjection.hpp>
#include "RpcDatabase.hpp"
#include <indigo/runtime/database/Drivers.hpp>
#include "indigo/runtime/Error.hpp"
#include "indigo/runtime/Runtime.hpp"
#include "indigo/Standardlib.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <type_traits>
#include <utility>

namespace indigo {


static bool matches(const ServiceValue &value, const ServiceType &type)
{
    if (std::holds_alternative<std::monostate>(value))
        return type.nullable || type.scalar == Scalar::kUnit;
    switch (type.scalar) {
    case Scalar::kUnit: return false;
    case Scalar::kBool: return std::holds_alternative<bool>(value);
    case Scalar::kChar:
        if (const auto *n = std::get_if<u64>(&value))
            return *n <= 0x10ffff && (*n < 0xd800 || *n > 0xdfff);
        return false;
    case Scalar::kInt32:
        if (const auto *n = std::get_if<i64>(&value))
            return *n >= std::numeric_limits<i32>::min() &&
                   *n <= std::numeric_limits<i32>::max();
        return false;
    case Scalar::kInt64: return std::holds_alternative<i64>(value);
    case Scalar::kUInt32:
        if (const auto *n = std::get_if<u64>(&value))
            return *n <= std::numeric_limits<u32>::max();
        return false;
    case Scalar::kUInt64: return std::holds_alternative<u64>(value);
    case Scalar::kFloat32:
        if (const auto *n = std::get_if<double>(&value))
            return std::isfinite(*n) && std::abs(*n) <= std::numeric_limits<float>::max();
        return false;
    case Scalar::kFloat64:
        if (const auto *n = std::get_if<double>(&value))
            return std::isfinite(*n);
        return false;
    case Scalar::kDecimal:
    case Scalar::kString:
    case Scalar::kDate:
    case Scalar::kTime:
    case Scalar::kDateTime: return std::holds_alternative<std::string>(value);
    case Scalar::kBytes: return std::holds_alternative<Bytes>(value);
    case Scalar::kArray: {
        const auto *array = std::get_if<std::shared_ptr<const Array>>(&value);
        return array && *array && std::all_of((*array)->items.begin(), (*array)->items.end(),
            [&](const auto &item) { return matches(item, *type.aggregate->element); });
    }
    case Scalar::kRecord: {
        const auto *record = std::get_if<std::shared_ptr<const Record>>(&value);
        if (!record || !*record || (*record)->fields.size() != type.aggregate->fields.size()) return false;
        for (psize i = 0; i < (*record)->fields.size(); ++i)
            if (!matches((*record)->fields[i], type.aggregate->fields[i].type)) return false;
        return true;
    }
    }
    return false;
}

static Value toRuntime(const ServiceValue &value, const ServiceType &type)
{
    if (const auto *array = std::get_if<std::shared_ptr<const Array>>(&value)) {
        auto result = std::make_shared<ArrayData>();
        result->elements.reserve((*array)->items.size());
        for (const auto &item : (*array)->items)
            result->elements.push_back(toRuntime(item, *type.aggregate->element));
        return Value(std::move(result));
    }
    if (const auto *record = std::get_if<std::shared_ptr<const Record>>(&value)) {
        auto result = std::make_shared<RecordData>();
        for (psize i = 0; i < (*record)->fields.size(); ++i) {
            const auto &field = type.aggregate->fields[i];
            result->fields.emplace(field.name, toRuntime((*record)->fields[i], field.type));
        }
        return Value(std::move(result));
    }
    return std::visit([](const auto &item) -> Value {
        if constexpr (std::is_constructible_v<Value::Payload, decltype(item)>)
            return Value(item);
        else
            throw Error(ErrorCode::kInvalidArgument, "invalid aggregate argument");
    }, value);
}

static ServiceValue fromRuntime(Value value, const ServiceType &type)
{
    if (value.isNull()) return std::monostate{};
    if (type.scalar == Scalar::kArray) {
        const auto *array = std::get_if<std::shared_ptr<ArrayData>>(&value.data);
        if (!array || !*array) throw Error(ErrorCode::kExecutionFailed, "expected an array result");
        auto result = std::make_shared<Array>();
        result->items.reserve((*array)->elements.size());
        for (const auto &item : (*array)->elements)
            result->items.push_back(fromRuntime(item, *type.aggregate->element));
        return result;
    }
    if (type.scalar == Scalar::kRecord) {
        const auto *record = std::get_if<std::shared_ptr<RecordData>>(&value.data);
        if (!record || !*record || (*record)->fields.size() != type.aggregate->fields.size())
            throw Error(ErrorCode::kExecutionFailed, "expected a record result");
        auto result = std::make_shared<Record>();
        for (const auto &field : type.aggregate->fields) {
            const auto it = (*record)->fields.find(field.name);
            if (it == (*record)->fields.end())
                throw Error(ErrorCode::kExecutionFailed, "record result is missing a field");
            result->fields.push_back(fromRuntime(it->second, field.type));
        }
        return result;
    }
    return std::visit([](auto &&payload) -> ServiceValue {
        if constexpr (std::is_constructible_v<ServiceValue, decltype(payload)>)
            return ServiceValue(std::forward<decltype(payload)>(payload));
        else
            throw Error(ErrorCode::kExecutionFailed, "result is not a public scalar");
    }, std::move(value.data));
}

static Runtime loadRuntime(std::span<const u8> bytes)
{
    try {
        return Runtime::load(bytes);
    } catch (const RuntimeError &error) {
        throw Error(ErrorCode::kInvalidModule, error.what());
    }
}


struct Service::State
{
    struct Entry
    {
        ServiceFunction signature;
        FunctionId id;
    };
    explicit State(Runtime vm) : runtime(std::move(vm))
    {
    }

    Runtime runtime;
    std::map<std::string, Entry, std::less<>> exports;
    std::timed_mutex mutex;
};

Service::Service(std::span<const u8> bytes, std::span<const RpcDatabase> databases,
    const std::set<std::string, std::less<>>& allowed, bool standardLibrary)
    : m_state(std::make_unique<State>(loadRuntime(bytes)))
{
    auto& runtime = m_state->runtime;
    const auto& module = runtime.module();
    for (const auto& entry : module.exports)
    {
        if (!allowed.contains(module.string(entry.qualifiedName)))
            continue;
        auto metadata = signature(module, entry);
        auto id = metadata.id;
        m_state->exports.emplace(std::move(id), State::Entry{std::move(metadata), entry.function});
    }

    if (m_state->exports.size() != allowed.size())
        throw Error(ErrorCode::kConfiguration, "allowlist contains an unknown public function");

    std::set<std::string_view> names;
    for (const auto &database : databases) {
        if (database.location.empty() || database.location.find('\0') != std::string_view::npos)
            throw Error(ErrorCode::kConfiguration, "invalid database location");
        if (!names.insert(database.logicalName).second ||
            std::none_of(module.databases.begin(), module.databases.end(), [&](const auto &db) {
                return module.string(db.name) == database.logicalName;
            }))
            throw Error(ErrorCode::kConfiguration, "unknown or duplicate logical database");
    }
    if (names.size() != module.databases.size())
        throw Error(ErrorCode::kConfiguration, "every logical database requires a binding");

    try {
        if (standardLibrary)
            bindStandardLibrary(runtime, {&std::clog});
        for (const auto& database : databases)
        {
            const auto open = factory(database.driver);
            if (!open)
                throw Error(ErrorCode::kConfiguration, database.driver + " backend was not built");
            runtime.bindDatabase(database.logicalName, open(database.location));
        }
        for (const auto &database : databases)
            if (database.applySchema)
                runtime.applySchema(database.logicalName);
        runtime.initialize();
    } catch (const RuntimeError &error) {
        throw Error(ErrorCode::kConfiguration, error.what());
    }
}

Service::~Service() = default;

std::vector<ServiceFunction> Service::functions() const
{
    std::vector<ServiceFunction> result;
    result.reserve(m_state->exports.size());
    for (const auto& [id, entry] : m_state->exports)
        result.push_back(entry.signature);
    return result;
}

ServiceValue Service::invoke(std::string_view id, std::span<const ServiceValue> arguments,
                      const InvocationOptions &options)
{
    const ExecutionControl control{options.stop, options.deadline, &options.cancelProbe};
    const bool controlled = options.stop.stop_possible() || options.deadline || options.cancelProbe;
    const auto check = [&] {
        const auto reason = control.reason();
        if (reason == StopReason::kCancelled)
            throw Error(ErrorCode::kCancelled, "Indigo function execution cancelled");
        if (reason == StopReason::kDeadline)
            throw Error(ErrorCode::kDeadlineExceeded, "Indigo function deadline exceeded");
    };
    if (controlled) check();
    const auto found = m_state->exports.find(id);
    if (found == m_state->exports.end())
        throw Error(ErrorCode::kNotFound, "public function not found");
    const auto &entry = found->second;
    const auto &parameters = entry.signature.parameters;
    if (arguments.size() != parameters.size())
        throw Error(ErrorCode::kInvalidArgument, "incorrect public argument count");
    std::vector<Value> values;
    values.reserve(arguments.size());
    for (psize i = 0; i < arguments.size(); ++i) {
        if (!matches(arguments[i], parameters[i].type))
            throw Error(ErrorCode::kInvalidArgument, "invalid public argument: " + parameters[i].name);
        values.push_back(toRuntime(arguments[i], parameters[i].type));
    }
    // Export metadata is immutable. Only execution and copying VM-owned results
    // need exclusive access to the runtime.
    std::unique_lock lock(m_state->mutex, std::defer_lock);
    if (controlled) {
        using namespace std::chrono_literals;
        for (;;) {
            check();
            const auto pollAt = ExecutionControl::Clock::now() + 5ms;
            const auto wakeAt = options.deadline ? std::min(pollAt, *options.deadline) : pollAt;
            if (lock.try_lock_until(wakeAt)) break;
        }
        check();
    } else {
        lock.lock();
    }
    try {
        auto result = fromRuntime(m_state->runtime.call(entry.id, values, controlled ? &control : nullptr),
                                  entry.signature.result);
        lock.unlock();
        if (!matches(result, entry.signature.result))
            throw Error(ErrorCode::kExecutionFailed, "result does not match public signature");
        return result;
    } catch (const ExecutionStopped &e) {
        if (e.reason == StopReason::kDeadline)
            throw Error(ErrorCode::kDeadlineExceeded, "Indigo function deadline exceeded");
        throw Error(ErrorCode::kCancelled, "Indigo function execution cancelled");
    } catch (const RuntimeError &) {
        // Runtime diagnostics may contain SQL, filesystem paths, or thrown values.
        throw Error(ErrorCode::kExecutionFailed, "Indigo function execution failed");
    }
}
} // namespace indigo
