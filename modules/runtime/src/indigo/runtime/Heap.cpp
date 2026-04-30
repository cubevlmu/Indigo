/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved.
 */

 #include "indigo/runtime/Heap.hpp"
#include "indigo/runtime/Error.hpp"

#include <algorithm>
#include <optional>
#include <type_traits>
#include <unordered_set>

namespace indigo {

    using Object = std::variant<std::shared_ptr<ArrayData>, std::shared_ptr<ObjectData>,
        std::shared_ptr<RecordData>>;

    static const void* identity(const Object& object)
    {
        return std::visit([](const auto& p) -> const void* { return p.get(); }, object);
    }

    static std::optional<Object> objectOf(const Value& value)
    {
        if (const auto* p = std::get_if<std::shared_ptr<ArrayData>>(&value.data); p && *p)
            return *p;
        if (const auto* p = std::get_if<std::shared_ptr<ObjectData>>(&value.data); p && *p)
            return *p;
        if (const auto* p = std::get_if<std::shared_ptr<RecordData>>(&value.data); p && *p)
            return *p;
        return std::nullopt;
    }

    template <typename Visitor> void children(const Object& object, Visitor&& visit)
    {
        std::visit(
            [&](const auto& p) {
                using T = typename std::decay_t<decltype(p)>::element_type;
                if constexpr (std::is_same_v<T, ArrayData>) {
                    for (const auto& value : p->elements)
                        visit(value);
                }
                else {
                    for (const auto& [key, value] : p->fields)
                        visit(value);
                }
            },
            object);
    }

    static void clearEdges(Object& object)
    {
        std::visit(
            [](auto& p) {
                using T = typename std::decay_t<decltype(p)>::element_type;
                if constexpr (std::is_same_v<T, ArrayData>)
                    p->elements.clear();
                else
                    p->fields.clear();
            },
            object);
    }


    Heap::~Heap()
    {
        collectNoThrow();
    }

    void Heap::remember(const Value& value)
    {
        auto object = objectOf(value);
        if (!object)
            return;
        const auto address = identity(*object);
        const auto found = m_objects.find(address);
        if (found != m_objects.end() &&
            !std::visit([](const auto& weak) { return weak.expired(); }, found->second))
            return;
        std::visit(
            [&](const auto& p) { m_objects.insert_or_assign(address, WeakObject{ std::weak_ptr(p) }); },
            *object);
        ++m_allocations;
    }

    std::shared_ptr<ArrayData> Heap::makeArray()
    {
        auto result = std::make_shared<ArrayData>();
        remember(Value{ result });
        return result;
    }

    std::shared_ptr<ObjectData> Heap::makeObject()
    {
        auto result = std::make_shared<ObjectData>();
        remember(Value{ result });
        return result;
    }

    std::shared_ptr<RecordData> Heap::makeRecord()
    {
        auto result = std::make_shared<RecordData>();
        remember(Value{ result });
        return result;
    }

    void Heap::adopt(const Value& value)
    {
        std::vector<Object> pending;
        if (auto object = objectOf(value))
            pending.push_back(std::move(*object));
        std::unordered_set<const void*> seen;
        while (!pending.empty()) {
            auto object = std::move(pending.back());
            pending.pop_back();
            if (!seen.insert(identity(object)).second)
                continue;
            std::visit([&](const auto& p) { remember(Value{ p }); }, object);
            children(object, [&](const Value& child) {
                if (auto reference = objectOf(child))
                    pending.push_back(std::move(*reference));
                });
        }
    }

    CollectionStats Heap::collect()
    {
        // Exactly one temporary strong reference per node. All other strong
        // references are either graph edges (counted below) or external roots.
        std::vector<Object> objects;
        for (auto it = m_objects.begin(); it != m_objects.end();) {
            auto locked = std::visit(
                [](const auto& weak) -> std::optional<Object> {
                    if (auto p = weak.lock())
                        return Object{ std::move(p) };
                    return std::nullopt;
                },
                it->second);
            if (locked) {
                objects.push_back(std::move(*locked));
                ++it;
            }
            else {
                it = m_objects.erase(it);
            }
        }

        std::unordered_map<const void*, std::size_t> indices;
        for (std::size_t i = 0; i < objects.size(); ++i)
            indices.emplace(identity(objects[i]), i);
        // Discover native-created children added to a still-live managed parent.
        for (std::size_t i = 0; i < objects.size(); ++i) {
            const auto current = objects[i]; // holds parent stable across vector growth
            children(current, [&](const Value& child) {
                auto reference = objectOf(child);
                if (!reference)
                    return;
                const auto address = identity(*reference);
                if (indices.emplace(address, objects.size()).second) {
                    remember(child);
                    objects.push_back(std::move(*reference));
                }
                });
        }

        std::vector<std::size_t> incoming(objects.size(), 0);
        auto visitIndex = [&](const Value& value, const auto& visit) {
            // Do not construct a shared_ptr here: refcounts determine root ownership.
            std::visit(
                [&](const auto& payload) {
                    using T = std::decay_t<decltype(payload)>;
                    if constexpr (std::is_same_v<T, std::shared_ptr<ArrayData>> ||
                        std::is_same_v<T, std::shared_ptr<ObjectData>> ||
                        std::is_same_v<T, std::shared_ptr<RecordData>>) {
                        if (payload)
                            visit(indices.at(payload.get()));
                    }
                },
                value.data);
            };
        for (const auto& object : objects)
            children(object, [&](const Value& value) {
            visitIndex(value, [&](auto index) { ++incoming[index]; });
                });

        std::vector<bool> marked(objects.size(), false);
        std::vector<std::size_t> pending;
        for (std::size_t i = 0; i < objects.size(); ++i) {
            const auto references = std::visit([](const auto& p) { return p.use_count(); }, objects[i]);
            if (static_cast<std::size_t>(references) > incoming[i] + 1) {
                marked[i] = true;
                pending.push_back(i);
            }
        }
        while (!pending.empty()) {
            const auto index = pending.back();
            pending.pop_back();
            children(objects[index], [&](const Value& value) {
                visitIndex(value, [&](auto child) {
                    if (!marked[child]) {
                        marked[child] = true;
                        pending.push_back(child);
                    }
                    });
                });
        }
        CollectionStats stats{ objects.size(), 0, 0 };
        for (std::size_t i = 0; i < objects.size(); ++i) {
            if (marked[i]) {
                ++stats.remaining;
                continue;
            }
            clearEdges(objects[i]);
            m_objects.erase(identity(objects[i]));
            ++stats.collected;
        }
        m_allocations = 0;
        return stats;
    }

    void Heap::collectIfNeeded()
    {
        if (m_allocations >= m_threshold)
            (void)collect();
    }

    void Heap::collectNoThrow() noexcept
    {
        try {
            (void)collect();
        }
        catch (...) { /* destructors preserve the original exception */
        }
    }

    void Heap::setCollectionThreshold(std::size_t allocations)
    {
        if (allocations == 0)
            throw RuntimeError("GC allocation threshold must be positive");
        m_threshold = allocations;
    }

    std::size_t Heap::liveObjects() const
    {
        return std::count_if(m_objects.begin(), m_objects.end(), [](const auto& entry) {
            return !std::visit([](const auto& weak) { return weak.expired(); }, entry.second);
            });
    }

} // namespace indigo
