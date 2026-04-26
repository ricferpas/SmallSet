#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "git_describe.h"
#include "SmallSet.h"
#include "SmallUnorderedSet.h"

namespace {

using Clock = std::chrono::steady_clock;

template <typename Value>
struct Workload {
    std::string name;
    std::size_t setSize;
    std::vector<Value> inserts;
    std::vector<Value> queries;
    std::vector<Value> erases;
};

struct Result {
    double insertNsPerOp;
    double containsNsPerOp;
    double iterateNsPerOp;
    double eraseNsPerOp;
    std::size_t checksum;
};

template <typename Value, typename Set>
Result runWorkload(const Workload<Value>& workload, std::size_t iterations) {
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

    const auto iterateStart = Clock::now();
    for (std::size_t iter = 0; iter < iterations; ++iter) {
        for (const Value value : querySet) {
            checksum += value;
        }
    }
    const auto iterateEnd = Clock::now();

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
    const double iterateOps = static_cast<double>(iterations) * workload.inserts.size();
    const double eraseOps = static_cast<double>(iterations) * workload.erases.size();

    return {
        std::chrono::duration<double, std::nano>(insertEnd - insertStart).count() / insertOps,
        std::chrono::duration<double, std::nano>(containsEnd - containsStart).count() / containsOps,
        std::chrono::duration<double, std::nano>(iterateEnd - iterateStart).count() / iterateOps,
        std::chrono::duration<double, std::nano>(eraseEnd - eraseStart).count() / eraseOps,
        checksum
    };
}

template <typename Value>
Workload<Value> makeShuffledRangeWorkload(
    std::string name,
    std::size_t setSize,
    std::size_t queryCount,
    std::size_t eraseCount,
    std::mt19937& rng
) {
    Workload<Value> workload;
    workload.name = std::move(name);
    workload.setSize = setSize;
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

void printResultRow(
    const std::string& name,
    const std::string& impl,
    double insertNs,
    double containsNs,
    double iterateNs,
    double eraseNs
) {
    std::cout << std::left << std::setw(18) << name
              << std::setw(14) << impl
              << std::right << std::setw(14) << std::fixed << std::setprecision(1) << insertNs
              << std::setw(16) << containsNs
              << std::setw(15) << iterateNs
              << std::setw(14) << eraseNs
              << '\n';
}

template <typename Value>
bool runBenchmarksForType(const char* valueName) {
    constexpr std::size_t kIterations = 50000000;
    constexpr std::size_t kInlineCapacity = (32 - sizeof(size_t)) / sizeof(Value);

    std::mt19937 rng(123456789u);
    const std::vector<Workload<Value>> workloads = {
        makeShuffledRangeWorkload<Value>("tiny(3)", 3, 8, 2, rng),
        makeShuffledRangeWorkload<Value>("tiny(4)", 4, 8, 2, rng),
        makeShuffledRangeWorkload<Value>("inline(8)", 8, 16, 4, rng),
        makeShuffledRangeWorkload<Value>("spill(16)", 16, 32, 8, rng),
        makeShuffledRangeWorkload<Value>("spill(32)", 32, 64, 16, rng),
        //makeShuffledRangeWorkload<Value>("larger(64)", 64, 128, 32, rng)
    };

    using SmallType = SmallSet<Value, kInlineCapacity>;
    using SmallUnorderedType = SmallUnorderedSet<Value, kInlineCapacity>;
    using StdType = std::set<Value>;
    using StdUnorderedType = std::unordered_set<Value>;

    std::cout << "Benchmark: small-buffer set variants<" << valueName << ", " << kInlineCapacity << ">  ";
    std::cout << git_describe << "\n";
    std::cout << "sizeof(SmallSet)=" << sizeof(SmallType)
              << " sizeof(std::set)=" << sizeof(StdType)
              << " sizeof(SmallUnorderedSet)=" << sizeof(SmallUnorderedType)
              << " sizeof(std::unordered_set)=" << sizeof(StdUnorderedType) << "\n";
    std::cout << "Iterations per workload: " << kIterations << " / setSize\n\n";
    std::cout << std::left << std::setw(18) << "workload"
              << std::setw(14) << "implementation"
              << std::right << std::setw(14) << "insert ns/op"
              << std::setw(16) << "contains ns/op"
              << std::setw(15) << "iterate ns/op"
              << std::setw(14) << "erase ns/op"
              << '\n';
    std::cout << std::string(77, '-') << '\n';

    for (const Workload<Value>& workload : workloads) {
        const auto small = runWorkload<Value, SmallType>(workload, kIterations / workload.setSize);
        const auto stdset = runWorkload<Value, StdType>(workload, kIterations / workload.setSize);
        const auto smallUnordered = runWorkload<Value, SmallUnorderedType>(workload, kIterations / workload.setSize);
        const auto stdunordered = runWorkload<Value, StdUnorderedType>(workload, kIterations / workload.setSize);

        printResultRow(workload.name, "SmallSet", small.insertNsPerOp, small.containsNsPerOp, small.iterateNsPerOp, small.eraseNsPerOp);
        printResultRow(workload.name, "std::set", stdset.insertNsPerOp, stdset.containsNsPerOp, stdset.iterateNsPerOp, stdset.eraseNsPerOp);
        printResultRow(workload.name, "SmallUnord", smallUnordered.insertNsPerOp, smallUnordered.containsNsPerOp, smallUnordered.iterateNsPerOp, smallUnordered.eraseNsPerOp);
        printResultRow(workload.name, "std::unord", stdunordered.insertNsPerOp, stdunordered.containsNsPerOp, stdunordered.iterateNsPerOp, stdunordered.eraseNsPerOp);

        if (small.checksum != stdset.checksum ||
            small.checksum != smallUnordered.checksum ||
            small.checksum != stdunordered.checksum) {
            std::cerr << "checksum mismatch for workload " << workload.name << '\n';
            return false;
        }
    }

    std::cout << '\n';
    return true;
}

}  // namespace

int main() {
    if (!runBenchmarksForType<uint16_t>("uint16_t")) {
        return 1;
    }
    if (!runBenchmarksForType<uint32_t>("uint32_t")) {
        return 1;
    }
    if (!runBenchmarksForType<uint64_t>("uint64_t")) {
        return 1;
    }
    return 0;
}
