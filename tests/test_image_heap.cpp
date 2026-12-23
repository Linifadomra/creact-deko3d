#include <doctest/doctest.h>

#include "image_heap.h"

using creact::DescriptorSlots;
using creact::ImageHeap;

TEST_CASE("deko image heap: released memory is reused") {
    ImageHeap heap(1024);
    const auto a = heap.allocate(512, 256);
    const auto b = heap.allocate(512, 256);
    REQUIRE(a);
    REQUIRE(b);
    CHECK_FALSE(heap.allocate(256, 256));

    heap.release(*a, 512);
    const auto c = heap.allocate(512, 256);
    REQUIRE(c);
    CHECK(*c == *a);
}

TEST_CASE("deko image heap: neighbouring free blocks merge") {
    ImageHeap heap(1024);
    const auto a = heap.allocate(256, 1);
    const auto b = heap.allocate(256, 1);
    heap.allocate(512, 1);
    heap.release(*a, 256);
    heap.release(*b, 256);

    const auto merged = heap.allocate(512, 1);
    REQUIRE(merged);
    CHECK(*merged == *a);
}

TEST_CASE("deko image heap: allocations honour alignment") {
    ImageHeap heap(4096);
    heap.allocate(10, 1);
    const auto aligned = heap.allocate(100, 512);
    REQUIRE(aligned);
    CHECK(*aligned % 512 == 0);
}

TEST_CASE("deko descriptor slots: a released slot is handed out again") {
    DescriptorSlots slots(1, 3);
    const auto a = slots.acquire();
    const auto b = slots.acquire();
    REQUIRE(a);
    REQUIRE(b);
    CHECK_FALSE(slots.acquire());

    slots.release(*a);
    CHECK(slots.acquire() == a);
}
