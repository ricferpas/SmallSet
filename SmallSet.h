#pragma once
#include <array>
#include <cstddef>
#include <new>
#include <set>
#include <type_traits>
#include <utility>

template <typename T, std::size_t N, typename Compare = std::less<T>>
class SmallSet {
    union Storage {
        std::array<T, N> small;
        std::set<T, Compare>* large;

        Storage() {}
        ~Storage() {}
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
            return;
        }

        delete storage.large;
    }

    void ensureLarge() {
        if (!isSmall()) {
            return;
        }

        auto* newSet = new std::set<T, Compare>();

        for (std::size_t i = 0; i < smallSize; ++i) {
            newSet->insert(std::move(storage.small[i]));
        }
        destroySmallElements();

        storage.large = newSet;
        smallSize = N + 1; // mark as large
    }

    void copyFrom(const SmallSet& other) {
        if (other.isSmall()) {
            constructSmall();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                std::construct_at(smallData() + i, other.storage.small[i]);
            }
            return;
        }

        storage.large = new std::set<T, Compare>(*other.storage.large);
        smallSize = N + 1;
    }

    void moveFrom(SmallSet&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (other.isSmall()) {
            constructSmall();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                std::construct_at(smallData() + i, std::move(other.storage.small[i]));
            }
            other.destroySmallElements();
            other.smallSize = 0;
            return;
        }

        storage.large = other.storage.large;
        smallSize = N + 1;
        other.constructSmall();
        other.smallSize = 0;
    }

public:
    using size_type = std::size_t;

    SmallSet() {
        constructSmall();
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
            for (std::size_t i = 0; i < smallSize; ++i) {
                if (storage.small[i] == value)
                    return true;
            }
            return false;
        }
        return storage.large->contains(value);
    }

    std::pair<bool, bool> insert(const T& value) {
        return insertImpl(value);
    }

    std::pair<bool, bool> insert(T&& value) {
        return insertImpl(std::move(value));
    }

    bool erase(const T& value) {
        if (isSmall()) {
            for (std::size_t i = 0; i < smallSize; ++i) {
                if (storage.small[i] == value) {
                    storage.small[i] = std::move(storage.small[smallSize - 1]);
                    std::destroy_at(smallData() + (smallSize - 1));
                    --smallSize;
                    return true;
                }
            }
            return false;
        }

        return storage.large->erase(value) > 0;
    }

    void clear() {
        destroy();
        constructSmall();
        smallSize = 0;
    }

private:
    template <typename U>
    std::pair<bool, bool> insertImpl(U&& value) {
        if (!isSmall()) {
            auto [it, inserted] = storage.large->insert(std::forward<U>(value));
            return {true, inserted};
        }

        for (std::size_t i = 0; i < smallSize; ++i) {
            if (storage.small[i] == value)
                return {false, false};
        }

        if (smallSize < N) {
            storage.small[smallSize++] = std::forward<U>(value);
            return {true, true};
        }

        ensureLarge();
        auto [it, inserted] = storage.large->insert(std::forward<U>(value));
        return {true, inserted};
    }
};
