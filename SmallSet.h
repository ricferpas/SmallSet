#pragma once
#include <array>
#include <set>
#include <utility>
#include <cstddef>
#include <new>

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

    bool isSmall() const {
        return smallSize <= N;
    }

    void destroy() {
        if (isSmall()) {
            for (std::size_t i = 0; i < smallSize; ++i) {
                storage.small[i].~T();
            }
        } else {
            delete storage.large;
        }
    }

    void ensureLarge() {
        if (!isSmall()) return;

        auto* newSet = new std::set<T, Compare>();

        for (std::size_t i = 0; i < smallSize; ++i) {
            newSet->insert(std::move(storage.small[i]));
            storage.small[i].~T();
        }

        storage.large = newSet;
        smallSize = N + 1; // mark as large
    }

public:
    using size_type = std::size_t;

    SmallSet() {
        new (&storage.small) std::array<T, N>();
    }

    ~SmallSet() {
        destroy();
    }

    SmallSet(const SmallSet& other) {
        if (other.isSmall()) {
            new (&storage.small) std::array<T, N>();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                storage.small[i] = other.storage.small[i];
            }
        } else {
            storage.large = new std::set<T, Compare>(*other.storage.large);
            smallSize = N + 1;
        }
    }

    SmallSet& operator=(const SmallSet& other) {
        if (this == &other) return *this;
        destroy();

        if (other.isSmall()) {
            new (&storage.small) std::array<T, N>();
            smallSize = other.smallSize;
            for (std::size_t i = 0; i < smallSize; ++i) {
                storage.small[i] = other.storage.small[i];
            }
        } else {
            storage.large = new std::set<T, Compare>(*other.storage.large);
            smallSize = N + 1;
        }
        return *this;
    }

    bool empty() const {
        return size() == 0;
    }

    size_type size() const {
        return isSmall() ? smallSize : storage.large->size();
    }

    bool contains(const T& value) const {
        if (isSmall()) {
            for (std::size_t i = 0; i < smallSize; ++i) {
                if (storage.small[i] == value)
                    return true;
            }
            return false;
        }
        return storage.large->find(value) != storage.large->end();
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
                    storage.small[smallSize - 1].~T();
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
        new (&storage.small) std::array<T, N>();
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
