#pragma once
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <set>
#include <type_traits>
#include <utility>

template <typename T, std::size_t N, typename Compare = std::less<T>>
class SmallSet {
  struct SmallStorage {
    alignas(T) unsigned char bytes[sizeof(T) * N];
  };

  union Storage {
    SmallStorage small;
    std::set<T, Compare>* large;

    Storage() {
    }

    ~Storage() {
    }
  } storage;

  // smallSize <= N  -> small mode
  // smallSize == N+1 -> large mode
  std::size_t smallSize = 0;

  [[nodiscard]] bool isSmall() const noexcept {
    return smallSize <= N;
  }

  T* smallData() noexcept {
    return reinterpret_cast<T*>(storage.small.bytes);
  }

  const T* smallData() const noexcept {
    return reinterpret_cast<const T*>(storage.small.bytes);
  }

  void destroySmallElements() noexcept {
    if (isSmall()) {
      for (std::size_t i = 0; i < smallSize; ++i) {
        std::destroy_at(smallData() + i);
      }
    }
  }

  void destroy() noexcept {
    if (isSmall()) {
      destroySmallElements();
    } else {
      delete storage.large;
    }
  }

  void ensureLarge() {
    if (isSmall()) {
      auto* newSet = new std::set<T, Compare>();          
      for (std::size_t i = 0; i < smallSize; ++i) {
        newSet->insert(std::move(smallData()[i]));
      }
      destroySmallElements();

      storage.large = newSet;
      smallSize = N + 1; // mark as large
    }
  }

  void copyFrom(const SmallSet& other) {
    if (other.isSmall()) {
      smallSize = other.smallSize;
      for (std::size_t i = 0; i < smallSize; ++i) {
        std::construct_at(smallData() + i, other.smallData()[i]);
      }
    } else {
      storage.large = new std::set<T, Compare>(*other.storage.large);
      smallSize = N + 1;
    }
  }

  void moveFrom(SmallSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
    if (other.isSmall()) {
      smallSize = other.smallSize;
      for (std::size_t i = 0; i < smallSize; ++i) {
        std::construct_at(smallData() + i, std::move(other.smallData()[i]));
      }
      other.destroySmallElements();
      other.smallSize = 0;
    } else {
      storage.large = other.storage.large;
      smallSize = N + 1;
      other.smallSize = 0;
    }
  }

public:
  using key_type = T;
  using value_type = T;
  using size_type = std::size_t;
  using difference_type = std::ptrdiff_t;
  using key_compare = Compare;
  using value_compare = Compare;
  using reference = const value_type&;
  using const_reference = const value_type&;
  using pointer = const value_type*;
  using const_pointer = const value_type*;
  using large_iterator = typename std::set<T, Compare>::const_iterator;

  class const_iterator {
    const SmallSet* owner = nullptr;
    size_type index = 0;
    large_iterator largeIt = large_iterator();

    const_iterator(const SmallSet* set, size_type smallIndex) noexcept
      : owner(set), index(smallIndex) {
    }

    const_iterator(const SmallSet* set, large_iterator it) noexcept
      : owner(set), largeIt(std::move(it)) {
    }

    [[nodiscard]] bool isSmall() const noexcept {
      return owner->isSmall();
    }

    friend class SmallSet;

  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;
    using pointer = const T*;
    using reference = const T&;

    const_iterator() = default;

    reference operator*() const noexcept {
      return isSmall() ? owner->smallData()[index] : *largeIt;
    }

    pointer operator->() const noexcept {
      return std::addressof(operator*());
    }

    const_iterator& operator++() noexcept {
      if (isSmall()) {
        ++index;
      } else {
        ++largeIt;
      }
      return *this;
    }

    const_iterator operator++(int) noexcept {
      const_iterator copy = *this;
      ++(*this);
      return copy;
    }

    [[nodiscard]] bool operator==(const const_iterator& other) const noexcept {
      if (owner != other.owner) {
        return false;
      }
      if (owner == nullptr) {
        return true;
      }
      if (isSmall()) {
        return index == other.index;
      }
      return largeIt == other.largeIt;
    }
  };

  using iterator = const_iterator;

  SmallSet() {
  }

  ~SmallSet() noexcept {
    destroy();
  }

  SmallSet(const SmallSet& other) {
    copyFrom(other);
  }

  SmallSet(SmallSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
    moveFrom(std::move(other));
  }

  SmallSet& operator=(const SmallSet& other) {
    if (this == &other) {
      return *this;
    }

    destroy();
    copyFrom(other);
    return *this;
  }

  SmallSet& operator=(SmallSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
    if (this == &other) {
      return *this;
    }

    destroy();
    moveFrom(std::move(other));
    return *this;
  }

  [[nodiscard]] bool empty() const noexcept {
    return size() == 0;
  }

  [[nodiscard]] size_type size() const noexcept {
    return isSmall() ? smallSize : storage.large->size();
  }

  [[nodiscard]] bool contains(const T& value) const {
    if (isSmall()) {
      return findSmall(value) != smallSize;
    } else {
      return storage.large->contains(value);
    }
  }

  [[nodiscard]] iterator find(const T& value) noexcept {
    return findImpl(value);
  }

  [[nodiscard]] const_iterator find(const T& value) const noexcept {
    return findImpl(value);
  }

  [[nodiscard]] size_type count(const T& value) const noexcept {
    return contains(value) ? 1 : 0;
  }

  std::pair<iterator, bool> insert(const T& value) {
    return insertImpl(value);
  }

  std::pair<iterator, bool> insert(T&& value) {
    return insertImpl(std::move(value));
  }

  iterator insert(const_iterator, const T& value) {
    return insert(value).first;
  }

  iterator insert(const_iterator, T&& value) {
    return insert(std::move(value)).first;
  }

  template <typename InputIt>
  void insert(InputIt first, InputIt last) {
    for (; first != last; ++first) {
      insert(*first);
    }
  }

  void insert(std::initializer_list<T> values) {
    insert(values.begin(), values.end());
  }

  size_type erase(const T& value) {
    if (isSmall()) {
      const std::size_t index = findSmall(value);
      if (index == smallSize) {
        return 0;
      } else {
        for (std::size_t i = index + 1; i < smallSize; ++i) {
          smallData()[i - 1] = std::move(smallData()[i]);
        }
        std::destroy_at(smallData() + (smallSize - 1));
        --smallSize;
        return 1;
      }
    } else {
      return storage.large->erase(value);
    }
  }

  void clear() {
    destroy();
    smallSize = 0;
  }

  [[nodiscard]] iterator begin() noexcept {
    return isSmall() ? iterator(this, 0) : iterator(this, storage.large->begin());
  }

  [[nodiscard]] const_iterator begin() const noexcept {
    return cbegin();
  }

  [[nodiscard]] const_iterator cbegin() const noexcept {
    return isSmall() ? const_iterator(this, 0) : const_iterator(this, storage.large->begin());
  }

  [[nodiscard]] iterator end() noexcept {
    return isSmall() ? iterator(this, smallSize) : iterator(this, storage.large->end());
  }

  [[nodiscard]] const_iterator end() const noexcept {
    return cend();
  }

  [[nodiscard]] const_iterator cend() const noexcept {
    return isSmall() ? const_iterator(this, smallSize) : const_iterator(this, storage.large->end());
  }

private:
  template <typename U>
  [[nodiscard]] auto findImpl(U&& value) const noexcept {
    if (isSmall()) {
      const std::size_t index = findSmall(value);
      return index == smallSize ? const_iterator(this, smallSize) : const_iterator(this, index);
    }
    return const_iterator(this, storage.large->find(value));
  }

  [[nodiscard]] static bool equivalent(const T& lhs, const T& rhs) {
    if constexpr (std::is_integral_v<T> && std::is_same_v<Compare, std::less<T>>) {
      return lhs == rhs;
    } else {
      Compare compare;
      return !compare(lhs, rhs) && !compare(rhs, lhs);
    }
  }

  [[nodiscard]] static bool lessThan(const T& lhs, const T& rhs) {
    return Compare{}(lhs, rhs);
  }

  [[nodiscard]] std::size_t lowerBoundSmall(const T& value) const {
    std::size_t first = 0;
    std::size_t count = smallSize;

    while (count > 0) {
      const std::size_t step = count / 2;
      const std::size_t current = first + step;
      if (lessThan(smallData()[current], value)) {
        first = current + 1;
        count -= step + 1;
      } else {
        count = step;
      }
    }

    return first;
  }

  [[nodiscard]] std::size_t findSmall(const T& value) const {
    const std::size_t index = lowerBoundSmall(value);
    if (index < smallSize && equivalent(smallData()[index], value)) {
      return index;
    }
    return smallSize;
  }

  template <typename U>
  std::pair<iterator, bool> insertImpl(U&& value) {
    if (!isSmall()) {
      auto [it, inserted] = storage.large->insert(std::forward<U>(value));
      return {iterator(this, it), inserted};
    }

    const std::size_t index = lowerBoundSmall(value);
    if (index < smallSize && equivalent(smallData()[index], value)) {
      return {iterator(this, index), false};
    }

    if (smallSize < N) {
      for (std::size_t i = smallSize; i > index; --i) {
        if (i < smallSize) {
          smallData()[i] = std::move(smallData()[i - 1]);
        } else {
          std::construct_at(smallData() + i, std::move(smallData()[i - 1]));
        }
      }
      if (index < smallSize) {
        smallData()[index] = std::forward<U>(value);
      } else {
        std::construct_at(smallData() + index, std::forward<U>(value));
      }
      ++smallSize;
      return {iterator(this, index), true};
    }

    ensureLarge();
    auto [it, inserted] = storage.large->insert(std::forward<U>(value));
    return {iterator(this, it), inserted};
  }
};
