
#include <iostream>
#include <cassert>
#include <cstdint>
#include <vector>
#include <cstdlib>
#include <algorithm>
#include <limits>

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

ArchRegister reg(uint8_t idx) {
  return ArchRegister(idx);
}

std::vector<ArchRegister> regs(std::initializer_list<uint8_t> values) {
  std::vector<ArchRegister> result;
  result.reserve(values.size());
  for (uint16_t value : values) {
    result.push_back(reg(value));
  }
  return result;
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

  // --- Transition to large mode ---
  {
    auto [it, inserted] = s.insert(ArchRegister(42));
    assert(inserted);
    assert(*it == ArchRegister(42));
  }

  assert(s.size() == 6);
  assert(s.contains(ArchRegister(42)));
  assert((collect(s) == regs({0, 1, 2, 3, 4, 42})));

  // --- Erase ---
  assert(s.erase(ArchRegister(42)) == 1);
  assert(!s.contains(ArchRegister(42)));
  assert(s.size() == 5);
  assert((collect(s) == regs({0, 1, 2, 3, 4})));

  // Erase non-existent
  assert(s.erase(reg(99)) == 0);

  assert(*s.find(reg(3)) == reg(3));
  assert(s.find(reg(42)) == s.end());
  assert(s.count(reg(3)) == 1);
  assert(s.count(reg(42)) == 0);

  // --- More inserts (large mode stability) ---
  for (uint16_t i = 100; i < 110; ++i) {
    s.insert(reg(i));
  }

  for (uint16_t i = 100; i < 110; ++i) {
    assert(s.contains(reg(i)));
  }
  assert((collect(s) == regs({0, 1, 2, 3, 4, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109})));

  // --- Copy constructor ---
  Set s2 = s;
  assert(s2.size() == s.size());
  assert(collect(s2) == collect(s));

  for (uint16_t i = 0; i < 110; ++i) {
    if (s.contains(reg(i))) {
      assert(s2.contains(reg(i)));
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
    if (s3.contains(reg(i))) {
      assert(moved.contains(reg(i)));
    }
  }

  Set movedAssigned;
  movedAssigned = std::move(s3);
  assert(movedAssigned.size() == moved.size());
  assert(collect(movedAssigned) == collect(moved));
  for (uint16_t i = 0; i < 110; ++i) {
    if (moved.contains(reg(i))) {
      assert(movedAssigned.contains(reg(i)));
    }
  }

  // --- Clear ---
  s.clear();
  assert(s.empty());

  // Ensure reuse after clear
  s.insert(reg(7));
  assert(s.contains(reg(7)));
  assert(s.size() == 1);
  assert((collect(s) == regs({7})));

  // --- Boundary test (exact N elements) ---
  Set boundary;
  boundary.insert(reg(4));
  boundary.insert(reg(0));
  boundary.insert(reg(3));
  boundary.insert(reg(1));
  boundary.insert(reg(2));
  assert(boundary.size() == 5);
  assert((collect(boundary) == regs({0, 1, 2, 3, 4})));

  // Trigger transition exactly at N+1
  boundary.insert(reg(99));
  assert(boundary.contains(reg(99)));
  assert(boundary.size() == 6);
  assert((collect(boundary) == regs({0, 1, 2, 3, 4, 99})));

  // --- Insert overloads ---
  Set inserted;
  auto hinted = inserted.insert(inserted.begin(), reg(2));
  assert(*hinted == reg(2));
  hinted = inserted.insert(inserted.begin(), reg(1));
  assert(*hinted == reg(1));
  hinted = inserted.insert(inserted.end(), reg(3));
  assert(*hinted == reg(3));
  hinted = inserted.insert(inserted.begin(), reg(2));
  assert(*hinted == reg(2));
  assert((collect(inserted) == regs({1, 2, 3})));

  const auto range = regs({5, 4, 6, 4});
  inserted.insert(range.begin(), range.end());
  assert((collect(inserted) == regs({1, 2, 3, 4, 5, 6})));

  inserted.insert({reg(9), reg(7), reg(8), reg(9)});
  assert((collect(inserted) == regs({1, 2, 3, 4, 5, 6, 7, 8, 9})));

  // --- Empty iteration ---
  Set empty;
  assert(empty.begin() == empty.end());
  assert(empty.cbegin() == empty.cend());

  std::cout << "All " << typeid(Set).name() << " tests passed.\n";
  return 0;
}

int main() {
  tests<std::unordered_set<ArchRegister>>();
  tests<SmallUnorderedSet<ArchRegister,24>>();
}
