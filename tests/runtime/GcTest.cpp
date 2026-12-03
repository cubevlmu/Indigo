#include "indigo/runtime/Heap.hpp"
#include "TestSupport.hpp"

#include <gtest/gtest.h>

using namespace indigo;



TEST(GC, SelfCycle)
{
    Heap heap;
    std::weak_ptr<ArrayData> weak;
    {
        auto array = heap.makeArray();
        weak = array;
        array->elements.emplace_back(array);
    }
    check(heap.collect().collected == 1 && weak.expired(), "self cycle was not reclaimed");
}

TEST(GC, MixedCycle)
{
    Heap heap;
    std::weak_ptr<ArrayData> weak;
    {
        auto array = heap.makeArray();
        auto object = heap.makeObject();
        auto record = heap.makeRecord();
        weak = array;
        array->elements = {Value{object}, Value{object}};
        object->fields[0] = Value{record};
        record->fields["cycle"] = Value{array};
    }
    check(heap.collect().collected == 3 && weak.expired(),
          "mixed graph with duplicate edges leaked");
}

TEST(GC, HostRoot)
{
    Heap heap;
    auto first = heap.makeArray();
    auto second = heap.makeArray();
    first->elements.emplace_back(second);
    second->elements.emplace_back(first);
    std::weak_ptr<ArrayData> weak = first;
    Value host{first};
    first.reset();
    second.reset();
    check(heap.collect().collected == 0, "host handle did not keep graph alive");
    check(std::get<std::shared_ptr<ArrayData>>(host.data)->elements.size() == 1,
          "live graph was cleared");
    host = Value::null();
    check(heap.collect().collected == 2 && weak.expired(), "released host graph leaked");
}

TEST(GC, LiveDescendant)
{
    Heap heap;
    auto live = heap.makeArray();
    live->elements.push_back(Value::integer(7));
    {
        auto garbage = heap.makeArray();
        garbage->elements = {Value{garbage}, Value{live}};
    }
    check(heap.collect().collected == 1,
          "dead cycle pointing to a live object was retained");
    check(live->elements.size() == 1, "live descendant was cleared");
}

TEST(GC, AdoptNativeGraph)
{
    Heap heap;
    std::weak_ptr<ArrayData> weak;
    {
        auto array = std::make_shared<ArrayData>();
        auto record = std::make_shared<RecordData>();
        array->elements.emplace_back(record);
        record->fields["cycle"] = Value{array};
        weak = array;
        heap.adopt(Value{array});
    }
    check(heap.collect().collected == 2 && weak.expired(), "adopted native graph leaked");
}

TEST(GC, AutomaticThreshold)
{
    Heap heap;
    heap.setCollectionThreshold(1);
    auto array = heap.makeArray();
    array->elements.emplace_back(array);
    std::weak_ptr<ArrayData> weak = array;
    heap.collectIfNeeded();
    check(!weak.expired(), "allocation local must be a root");
    array.reset();
    auto other = heap.makeArray();
    heap.collectIfNeeded();
    check(weak.expired() && heap.liveObjects() == 1,
          "automatic collection did not reclaim a cycle");
    expectError([&] { heap.setCollectionThreshold(0); }, "positive");
}

TEST(GC, Destruction)
{
    Heap heap;
    std::weak_ptr<ArrayData> weak;
    {
        Heap temporary;
        auto array = temporary.makeArray();
        weak = array;
        array->elements.emplace_back(array);
    }
    check(weak.expired(), "heap destruction did not reclaim an abandoned cycle");
}

TEST(GC, DeepGraph)
{
    Heap heap;
    auto first = heap.makeArray();
    auto tail = first;
    for (int i = 0; i < 8000; ++i) {
        auto next = heap.makeArray();
        tail->elements.emplace_back(next);
        tail = std::move(next);
    }
    tail->elements.emplace_back(first);
    first.reset();
    tail.reset();
    check(heap.collect().collected == 8001, "deep graph collection must be iterative");
}
