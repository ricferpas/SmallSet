
#include <iostream>
#include <cassert>
#include <cstdint>
#include <vector>
#include <cstdlib>
#include <algorithm>

#include <unordered_set>
#include "SmallUnorderedSet.h"

class ArchRegister {
private: 
  using RegIndex = uint8_t;
  RegIndex idx;  // The gems4proc internal register identifier

public: 
  static constexpr size_t max_num_registers = std::numeric_limits<RegIndex>::max();

  explicit ArchRegister(RegIndex reg_id_in_trace) {
    idx = reg_id_in_trace;
  }

  bool operator<(const ArchRegister& other) const { // for set<ArchRegister>
    return idx < other.idx;
  }

  bool operator==(const ArchRegister& other) const = default;

  friend std::ostream& operator<<(std::ostream& os, const ArchRegister& reg);
  friend struct std::hash<ArchRegister>;
}; 

inline std::ostream& operator<<(std::ostream& os, const ArchRegister& reg) {
  return os << reg.idx;
}

namespace std {
  template <>
  struct hash<ArchRegister> {
    std::size_t operator()(const ArchRegister& a) const {
      return std::hash<ArchRegister::RegIndex>()(a.idx);
    }
  };
}



template <typename Set>
std::vector<typename Set::value_type> collect(const Set& set) {
  auto values = std::vector<typename Set::value_type>(set.begin(), set.end());
  std::sort(values.begin(), values.end());
  return values;
}

template <typename Set>
int tests() {
  Set s;

  // --- Basic insert / contains ---
  for (uint16_t i = 0; i < 5; ++i) {
    auto [it, inserted] = s.insert(ArchRegister(i));
    assert(inserted);
    assert(*it == ArchRegister(i));
  }

  assert(s.size() == 5);

  for (uint16_t i = 0; i < 5; ++i) {
    assert(s.contains(ArchRegister(i)));
  }
  assert((collect(s) == std::vector<ArchRegister>{ArchRegister(0), ArchRegister(1), ArchRegister(2), ArchRegister(3), ArchRegister(4)}));

  // Duplicate insert
  {
    auto [it, inserted] = s.insert(ArchRegister(3));
    assert(!inserted);
    assert(*it == ArchRegister(3));
  }
/*
  // --- Transition to large mode ---
  {
    auto [it, inserted] = s.insert(ArchRegister(42));
    assert(inserted);
    assert(*it == ArchRegister(42));
  }

  assert(s.size() == 6);
  assert(s.contains(ArchRegister(42)));
  assert((collect(s) == std::vector<uint16_t>{0, 1, 2, 3, 4, 42}));

  // --- Erase ---
  assert(s.erase(42) == 1);
  assert(!s.contains(42));
  assert(s.size() == 5);
  assert((collect(s) == std::vector<uint16_t>{0, 1, 2, 3, 4}));

  // Erase non-existent
  assert(s.erase(999) == 0);

  assert(*s.find(3) == 3);
  assert(s.find(42) == s.end());
  assert(s.count(3) == 1);
  assert(s.count(42) == 0);

  // --- More inserts (large mode stability) ---
  for (uint16_t i = 100; i < 110; ++i) {
    s.insert(i);
  }

  for (uint16_t i = 100; i < 110; ++i) {
    assert(s.contains(i));
  }
  assert((collect(s) == std::vector<uint16_t>{0, 1, 2, 3, 4, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109}));

  // --- Copy constructor ---
  Set s2 = s;
  assert(s2.size() == s.size());
  assert(collect(s2) == collect(s));

  for (uint16_t i = 0; i < 110; ++i) {
    if (s.contains(i)) {
      assert(s2.contains(i));
    }
  }

  // --- Assignment ---
  Set s3;
  s3 = s;
  assert(s3.size() == s.size());
  assert(collect(s3) == collect(s));

  // --- Move constructor / assignment ---
  Set moved = std::move(s2);
  assert(moved.size() == s3.size());
  assert(collect(moved) == collect(s3));
  for (uint16_t i = 0; i < 110; ++i) {
    if (s3.contains(i)) {
      assert(moved.contains(i));
    }
  }

  Set movedAssigned;
  movedAssigned = std::move(s3);
  assert(movedAssigned.size() == moved.size());
  assert(collect(movedAssigned) == collect(moved));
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
  assert((collect(s) == std::vector<uint16_t>{7}));

  // --- Small-mode ordered behavior ---
  Set s4;
  s4.insert(3);
  s4.insert(1);
  s4.insert(2);

  assert((collect(s4) == std::vector<uint16_t>{1, 2, 3}));

  assert(s4.erase(2) == 1);
  assert(!s4.contains(2));
  assert(s4.size() == 2);
  assert((collect(s4) == std::vector<uint16_t>{1, 3}));

  // --- Boundary test (exact N elements) ---
  Set s5;
  s5.insert(4);
  s5.insert(0);
  s5.insert(3);
  s5.insert(1);
  s5.insert(2);
  assert(s5.size() == 5);
  assert((collect(s5) == std::vector<uint16_t>{0, 1, 2, 3, 4}));

  // Trigger transition exactly at N+1
  s5.insert(99);
  assert(s5.contains(99));
  assert(s5.size() == 6);
  assert((collect(s5) == std::vector<uint16_t>{0, 1, 2, 3, 4, 99}));

  // --- Insert overloads ---
  Set s6;
  auto hinted = s6.insert(s6.begin(), 2);
  assert(*hinted == 2);
  hinted = s6.insert(s6.begin(), 1);
  assert(*hinted == 1);
  hinted = s6.insert(s6.end(), 3);
  assert(*hinted == 3);
  hinted = s6.insert(s6.begin(), 2);
  assert(*hinted == 2);
  assert((collect(s6) == std::vector<uint16_t>{1, 2, 3}));

  const std::vector<uint16_t> orderedRange{5, 4, 6, 4};
  s6.insert(orderedRange.begin(), orderedRange.end());
  assert((collect(s6) == std::vector<uint16_t>{1, 2, 3, 4, 5, 6}));

  s6.insert({9, 7, 8, 9});
  assert((collect(s6) == std::vector<uint16_t>{1, 2, 3, 4, 5, 6, 7, 8, 9}));

  // --- Empty iteration ---
  Set empty;
  assert(empty.begin() == empty.end());
  assert(empty.cbegin() == empty.cend());

  // --- Comparator equivalence uses Compare, not == ---
  struct AbsLess {
    bool operator()(int lhs, int rhs) const {
      return std::abs(lhs) < std::abs(rhs);
    }
  };

  using AbsSet = SmallSet<int, 4, AbsLess>;
  AbsSet absSet;
  absSet.insert(3);
  auto [absIt, absInserted] = absSet.insert(-3);
  assert(!absInserted);
  assert(*absIt == 3);
  assert(absSet.contains(-3));
  assert(*absSet.find(-3) == 3);
  assert(absSet.count(-3) == 1);
  assert(absSet.erase(-3) == 1);
  assert(absSet.empty());

  absSet.insert(-4);
  absSet.insert(1);
  absSet.insert(-2);
  assert((collect(absSet) == std::vector<int>{1, -2, -4}));

  using UnorderedSet = SmallUnorderedSet<uint16_t, 5>;

  UnorderedSet us;
  assert(us.begin() == us.end());

  for (uint16_t value : {4, 1, 3, 0, 2}) {
    auto [it, inserted] = us.insert(value);
    assert(inserted);
    assert(*it == value);
  }
  assert(us.size() == 5);
  for (uint16_t i = 0; i < 5; ++i) {
    assert(us.contains(i));
  }

  {
    auto [it, inserted] = us.insert(3);
    assert(!inserted);
    assert(*it == 3);
  }

  const auto usSmallValues = collect(us);
  assert((usSmallValues == std::vector<uint16_t>{4, 1, 3, 0, 2}));

  assert(*us.find(3) == 3);
  assert(us.count(3) == 1);
  assert(us.erase(3) == 1);
  assert(!us.contains(3));
  assert(us.size() == 4);
  assert(us.find(3) == us.end());
  assert(us.count(3) == 0);

  us.insert(7);
  const auto usAfterErase = collect(us);
  assert(usAfterErase.size() == us.size());
  for (uint16_t value : usAfterErase) {
    assert(us.contains(value));
  }

  {
    auto [it, inserted] = us.insert(42);
    assert(inserted);
    assert(*it == 42);
  }
  assert(us.size() == 6);
  assert(us.contains(42));

  const auto usLargeValues = collect(us);
  assert(usLargeValues.size() == us.size());
  for (uint16_t value : usLargeValues) {
    assert(us.contains(value));
  }
  assert(std::find(usLargeValues.begin(), usLargeValues.end(), static_cast<uint16_t>(42)) != usLargeValues.end());

  UnorderedSet usCopy = us;
  assert(usCopy.size() == us.size());
  for (uint16_t value : usLargeValues) {
    assert(usCopy.contains(value));
  }

  UnorderedSet usAssigned;
  usAssigned = us;
  assert(usAssigned.size() == us.size());
  for (uint16_t value : usLargeValues) {
    assert(usAssigned.contains(value));
  }

  UnorderedSet usMoved = std::move(usCopy);
  assert(usMoved.size() == us.size());
  for (uint16_t value : usLargeValues) {
    assert(usMoved.contains(value));
  }

  UnorderedSet usMoveAssigned;
  usMoveAssigned = std::move(usAssigned);
  assert(usMoveAssigned.size() == us.size());
  for (uint16_t value : usLargeValues) {
    assert(usMoveAssigned.contains(value));
  }

  us.clear();
  assert(us.empty());
  us.insert(9);
  assert(us.contains(9));
  assert(collect(us) == std::vector<uint16_t>{9});

  UnorderedSet usInsert;
  auto usHinted = usInsert.insert(usInsert.begin(), 4);
  assert(*usHinted == 4);
  usHinted = usInsert.insert(usInsert.end(), 1);
  assert(*usHinted == 1);
  usHinted = usInsert.insert(usInsert.begin(), 4);
  assert(*usHinted == 4);
  assert(usInsert.size() == 2);
  assert(usInsert.contains(1));
  assert(usInsert.contains(4));

  const std::vector<uint16_t> unorderedRange{3, 2, 5, 2, 6};
  usInsert.insert(unorderedRange.begin(), unorderedRange.end());
  assert(usInsert.size() == 6);
  for (uint16_t value : std::vector<uint16_t>{1, 2, 3, 4, 5, 6}) {
    assert(usInsert.contains(value));
  }

  usInsert.insert({7, 8, 7, 9});
  assert(usInsert.size() == 9);
  for (uint16_t value : std::vector<uint16_t>{1, 2, 3, 4, 5, 6, 7, 8, 9}) {
    assert(usInsert.contains(value));
  }

  struct ModEq {
    bool operator()(int lhs, int rhs) const {
      return (lhs % 10) == (rhs % 10);
    }
  };

  struct ModHash {
    std::size_t operator()(int value) const {
      return static_cast<std::size_t>(value % 10);
    }
  };

  using ModSet = SmallUnorderedSet<int, 4, ModHash, ModEq>;
  ModSet modSet;
  modSet.insert(11);
  auto [modIt, modInserted] = modSet.insert(21);
  assert(!modInserted);
  assert(*modIt == 11);
  assert(modSet.contains(31));
  assert(*modSet.find(31) == 11);
  assert(modSet.count(31) == 1);
  assert(modSet.erase(41) == 1);
  assert(modSet.empty());
*/
  std::cout << "All SmallSet tests passed.\n";
  return 0;
}

int main() {
  tests<std::unordered_set<ArchRegister>>();
  tests<SmallUnorderedSet<ArchRegister,24>>();
}
