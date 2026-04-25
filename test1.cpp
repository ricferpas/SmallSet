#include <iostream>
#include <cassert>
#include <cstdint>

#include "SmallSet.h"

int main() {
    using Set = SmallSet<uint16_t, 5>;

    Set s;

    // --- Basic insert / contains ---
    for (uint16_t i = 0; i < 5; ++i) {
        auto [ok, inserted] = s.insert(i);
        assert(ok && inserted);
    }

    assert(s.size() == 5);

    for (uint16_t i = 0; i < 5; ++i) {
        assert(s.contains(i));
    }

    // Duplicate insert
    {
        auto [ok, inserted] = s.insert(3);
        assert(!inserted);
    }

    // --- Transition to large mode ---
    {
        auto [ok, inserted] = s.insert(42);
        assert(inserted);
    }

    assert(s.size() == 6);
    assert(s.contains(42));

    // --- Erase ---
    assert(s.erase(42));
    assert(!s.contains(42));
    assert(s.size() == 5);

    // Erase non-existent
    assert(!s.erase(999));

    // --- More inserts (large mode stability) ---
    for (uint16_t i = 100; i < 110; ++i) {
        s.insert(i);
    }

    for (uint16_t i = 100; i < 110; ++i) {
        assert(s.contains(i));
    }

    // --- Copy constructor ---
    Set s2 = s;
    assert(s2.size() == s.size());

    for (uint16_t i = 0; i < 110; ++i) {
        if (s.contains(i)) {
            assert(s2.contains(i));
        }
    }

    // --- Assignment ---
    Set s3;
    s3 = s;
    assert(s3.size() == s.size());

    // --- Move constructor / assignment ---
    Set moved = std::move(s2);
    assert(moved.size() == s3.size());
    for (uint16_t i = 0; i < 110; ++i) {
        if (s3.contains(i)) {
            assert(moved.contains(i));
        }
    }

    Set movedAssigned;
    movedAssigned = std::move(s3);
    assert(movedAssigned.size() == moved.size());
    for (uint16_t i = 0; i < 110; ++i) {
        if (moved.contains(i)) {
            assert(movedAssigned.contains(i));
        }
    }

    // --- Clear ---
    s.clear();
    assert(s.empty());

    // Ensure reuse after clear
    s.insert(7);
    assert(s.contains(7));
    assert(s.size() == 1);

    // --- Small-mode erase behavior ---
    Set s4;
    s4.insert(1);
    s4.insert(2);
    s4.insert(3);

    assert(s4.erase(2));
    assert(!s4.contains(2));
    assert(s4.size() == 2);

    // --- Boundary test (exact N elements) ---
    Set s5;
    for (uint16_t i = 0; i < 5; ++i) {
        s5.insert(i);
    }
    assert(s5.size() == 5);

    // Trigger transition exactly at N+1
    s5.insert(99);
    assert(s5.contains(99));
    assert(s5.size() == 6);

    std::cout << "All SmallSet tests passed.\n";
    return 0;
}
