#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "SmallSet.h"

namespace {

using Clock = std::chrono::steady_clock;
using Value = uint32_t;

struct Workload {
    std::string name;
    std::vector<Value> inserts;
    std::vector<Value> queries;
    std::vector<Value> erases;
};

template <typename Set>
struct Result {
    double insertNsPerOp;
    double containsNsPerOp;
    double eraseNsPerOp;
    std::size_t checksum;
};

template <typename Set>
Result<Set> runWorkload(const Workload& workload, std::size_t iterations) {
    std::size_t checksum = 0;

    const auto insertStart = Clock::now();
    for (std::size_t iter = 0; iter < iterations; ++iter) {
        Set set;
        for (Value value : workload.inserts) {
            checksum += static_cast<std::size_t>(set.insert(value).second);
        }
    }
    const auto insertEnd = Clock::now();

    Set querySet;
    for (Value value : workload.inserts) {
        querySet.insert(value);
    }

    const auto containsStart = Clock::now();
    for (std::size_t iter = 0; iter < iterations; ++iter) {
        for (Value value : workload.queries) {
            checksum += static_cast<std::size_t>(querySet.contains(value));
        }
    }
    const auto containsEnd = Clock::now();

    const auto eraseStart = Clock::now();
    for (std::size_t iter = 0; iter < iterations; ++iter) {
        Set set;
        for (Value value : workload.inserts) {
            set.insert(value);
        }
        for (Value value : workload.erases) {
            checksum += static_cast<std::size_t>(set.erase(value));
        }
    }
    const auto eraseEnd = Clock::now();

    const double insertOps = static_cast<double>(iterations) * workload.inserts.size();
    const double containsOps = static_cast<double>(iterations) * workload.queries.size();
    const double eraseOps = static_cast<double>(iterations) * workload.erases.size();

    return {
        std::chrono::duration<double, std::nano>(insertEnd - insertStart).count() / insertOps,
        std::chrono::duration<double, std::nano>(containsEnd - containsStart).count() / containsOps,
        std::chrono::duration<double, std::nano>(eraseEnd - eraseStart).count() / eraseOps,
        checksum
    };
}

template <typename T>
class StdSetAdapter {
public:
    std::pair<bool, bool> insert(const T& value) {
        auto [it, inserted] = set_.insert(value);
        return {true, inserted};
    }

    bool contains(const T& value) const {
        return set_.find(value) != set_.end();
    }

    bool erase(const T& value) {
        return set_.erase(value) > 0;
    }

private:
    std::set<T> set_;
};

Workload makeShuffledRangeWorkload(
    std::string name,
    std::size_t setSize,
    std::size_t queryCount,
    std::size_t eraseCount,
    std::mt19937& rng
) {
    Workload workload;
    workload.name = std::move(name);

    workload.inserts.resize(setSize);
    for (std::size_t i = 0; i < setSize; ++i) {
        workload.inserts[i] = static_cast<Value>(i);
    }
    std::shuffle(workload.inserts.begin(), workload.inserts.end(), rng);

    std::uniform_int_distribution<Value> queryDist(0, static_cast<Value>(setSize * 2));
    workload.queries.reserve(queryCount);
    for (std::size_t i = 0; i < queryCount; ++i) {
        workload.queries.push_back(queryDist(rng));
    }

    workload.erases.assign(workload.inserts.begin(), workload.inserts.begin() + eraseCount);
    return workload;
}

void printResultRow(const std::string& name, const std::string& impl, double insertNs, double containsNs, double eraseNs) {
    std::cout << std::left << std::setw(18) << name
              << std::setw(14) << impl
              << std::right << std::setw(14) << std::fixed << std::setprecision(1) << insertNs
              << std::setw(16) << containsNs
              << std::setw(14) << eraseNs
              << '\n';
}

}  // namespace

int main() {
    constexpr std::size_t kIterations = 200000;
    constexpr std::size_t kInlineCapacity = 8;

    std::mt19937 rng(123456789u);
    const std::vector<Workload> workloads = {
        makeShuffledRangeWorkload("tiny(4)", 4, 8, 2, rng),
        makeShuffledRangeWorkload("inline(8)", 8, 16, 4, rng),
        makeShuffledRangeWorkload("spill(16)", 16, 32, 8, rng),
        makeShuffledRangeWorkload("larger(64)", 64, 128, 32, rng)
    };

    std::cout << "Benchmark: SmallSet<uint32_t, " << kInlineCapacity << "> vs std::set<uint32_t>\n";
    std::cout << "Iterations per workload: " << kIterations << "\n\n";
    std::cout << std::left << std::setw(18) << "workload"
              << std::setw(14) << "implementation"
              << std::right << std::setw(14) << "insert ns/op"
              << std::setw(16) << "contains ns/op"
              << std::setw(14) << "erase ns/op"
              << '\n';
    std::cout << std::string(62, '-') << '\n';

    for (const Workload& workload : workloads) {
        const auto small = runWorkload<SmallSet<Value, kInlineCapacity>>(workload, kIterations);
        const auto stdset = runWorkload<StdSetAdapter<Value>>(workload, kIterations);

        printResultRow(workload.name, "SmallSet", small.insertNsPerOp, small.containsNsPerOp, small.eraseNsPerOp);
        printResultRow(workload.name, "std::set", stdset.insertNsPerOp, stdset.containsNsPerOp, stdset.eraseNsPerOp);

        if (small.checksum != stdset.checksum) {
            std::cerr << "checksum mismatch for workload " << workload.name << '\n';
            return 1;
        }
    }

    return 0;
}
