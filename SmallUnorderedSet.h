#pragma once
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <type_traits>
#include <unordered_set>
#include <utility>

template <typename T, std::size_t N, typename Hash = std::hash<T>, typename KeyEqual = std::equal_to<T>>
class SmallUnorderedSet {
    union Storage {
        std::array<T, N> small;
        std::unordered_set<T, Hash, KeyEqual>* large;
    } storage;

    // smallSize <= N  -> small mode
    // smallSize == N+1 -> large mode
    std::size_t smallSize = 0;

    [[nodiscard]] bool isSmall() const noexcept {
        return smallSize <= N;
    }

    T* smallData() noexcept {
        return storage.small.data();
    }

    const T* smallData() const noexcept {
        return storage.small.data();
    }

    void constructSmall() {
        std::construct_at(&storage.small);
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

    [[nodiscard]] static bool equivalent(const T& lhs, const T& rhs) {
        if constexpr (std::is_integral_v<T> && std::is_same_v<KeyEqual, std::equal_to<T>>) {
            return lhs == rhs;
        } else {
            return KeyEqual{}(lhs, rhs);
        }
    }

    [[nodiscard]] std::size_t findSmall(const T& value) const {
        for (std::size_t i = 0; i < smallSize; ++i) {
            if (equivalent(storage.small[i], value)) {
                return i;
            }
        }
        return smallSize;
    }

    void ensureLarge() {
        if (isSmall()) {
            auto* newSet = new std::unordered_set<T, Hash, KeyEqual>();
            newSet->reserve(smallSize + 1);
            for (std::size_t i = 0; i < smallSize; ++i) {
                newSet->insert(std::move(storage.small[i]));
            }
            destroySmallElements();

            storage.large = newSet;
            smallSize = N + 1;
        }
    }

    void copyFrom(const SmallUnorderedSet& other) {
        if (other.isSmall()) {
            constructSmall();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                std::construct_at(smallData() + i, other.storage.small[i]);
            }
        } else {
            storage.large = new std::unordered_set<T, Hash, KeyEqual>(*other.storage.large);
            smallSize = N + 1;
        }
    }

    void moveFrom(SmallUnorderedSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (other.isSmall()) {
            constructSmall();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                std::construct_at(smallData() + i, std::move(other.storage.small[i]));
            }
            other.destroySmallElements();
            other.smallSize = 0;
        } else {
            storage.large = other.storage.large;
            smallSize = N + 1;
            other.constructSmall();
            other.smallSize = 0;
        }
    }

public:
    using key_type = T;
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = KeyEqual;
    using reference = const value_type&;
    using const_reference = const value_type&;
    using pointer = const value_type*;
    using const_pointer = const value_type*;
    using large_iterator = typename std::unordered_set<T, Hash, KeyEqual>::const_iterator;

    class const_iterator {
        const SmallUnorderedSet* owner = nullptr;
        size_type index = 0;
        large_iterator largeIt = large_iterator();

        const_iterator(const SmallUnorderedSet* set, size_type smallIndex) noexcept
            : owner(set), index(smallIndex) {
        }

        const_iterator(const SmallUnorderedSet* set, large_iterator it) noexcept
            : owner(set), largeIt(std::move(it)) {
        }

        [[nodiscard]] bool isSmall() const noexcept {
            return owner->isSmall();
        }

        friend class SmallUnorderedSet;

    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = const T*;
        using reference = const T&;

        const_iterator() = default;

        reference operator*() const noexcept {
            return isSmall() ? owner->storage.small[index] : *largeIt;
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

    SmallUnorderedSet() {
        constructSmall();
    }

    ~SmallUnorderedSet() noexcept {
        destroy();
    }

    SmallUnorderedSet(const SmallUnorderedSet& other) {
        copyFrom(other);
    }

    SmallUnorderedSet(SmallUnorderedSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        moveFrom(std::move(other));
    }

    SmallUnorderedSet& operator=(const SmallUnorderedSet& other) {
        if (this == &other) {
            return *this;
        }

        destroy();
        copyFrom(other);
        return *this;
    }

    SmallUnorderedSet& operator=(SmallUnorderedSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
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

    size_type erase(const T& value) {
        if (isSmall()) {
            const std::size_t index = findSmall(value);
            if (index == smallSize) {
                return 0;
            }
            storage.small[index] = std::move(storage.small[smallSize - 1]);
            std::destroy_at(smallData() + (smallSize - 1));
            --smallSize;
            return 1;
        } else {
            return storage.large->erase(value);
        }
    }

    void clear() {
        destroy();
        constructSmall();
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

    template <typename U>
    std::pair<iterator, bool> insertImpl(U&& value) {
        if (!isSmall()) {
            auto [it, inserted] = storage.large->insert(std::forward<U>(value));
            return {iterator(this, it), inserted};
        }

        const std::size_t index = findSmall(value);
        if (index != smallSize) {
            return {iterator(this, index), false};
        }

        if (smallSize < N) {
            storage.small[smallSize] = std::forward<U>(value);
            ++smallSize;
            return {iterator(this, smallSize - 1), true};
        }

        ensureLarge();
        auto [it, inserted] = storage.large->insert(std::forward<U>(value));
        return {iterator(this, it), inserted};
    }
};
