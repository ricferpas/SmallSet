#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <array>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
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

struct MetricSummary {
    double mean;
    double ci95;
};

struct SummaryResult {
    MetricSummary insert;
    MetricSummary contains;
    MetricSummary iterate;
    MetricSummary erase;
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

struct NamedResult {
    std::string impl;
    SummaryResult result;
};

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

MetricSummary summarizeMetric(const std::vector<double>& samples) {
    const double sampleCount = static_cast<double>(samples.size());
    double sum = 0.0;
    for (double value : samples) {
        sum += value;
    }
    const double mean = sum / sampleCount;
    if (samples.size() < 2) {
        return {mean, 0.0};
    }

    double squaredDiffs = 0.0;
    for (double value : samples) {
        const double diff = value - mean;
        squaredDiffs += diff * diff;
    }

    const double variance = squaredDiffs / static_cast<double>(samples.size() - 1);
    const double standardError = std::sqrt(variance / sampleCount);
    constexpr double kTScore95ForFiveSamples = 2.776;
    return {mean, kTScore95ForFiveSamples * standardError};
}

template <typename Value, typename Set>
SummaryResult runWorkloadSamples(
    const Workload<Value>& workload,
    std::size_t iterations,
    std::size_t sampleCount
) {
    std::vector<double> insertSamples;
    std::vector<double> containsSamples;
    std::vector<double> iterateSamples;
    std::vector<double> eraseSamples;
    insertSamples.reserve(sampleCount);
    containsSamples.reserve(sampleCount);
    iterateSamples.reserve(sampleCount);
    eraseSamples.reserve(sampleCount);

    std::size_t checksum = 0;
    for (std::size_t sample = 0; sample < sampleCount; ++sample) {
        const Result result = runWorkload<Value, Set>(workload, iterations);
        insertSamples.push_back(result.insertNsPerOp);
        containsSamples.push_back(result.containsNsPerOp);
        iterateSamples.push_back(result.iterateNsPerOp);
        eraseSamples.push_back(result.eraseNsPerOp);
        checksum += result.checksum;
    }

    return {
        summarizeMetric(insertSamples),
        summarizeMetric(containsSamples),
        summarizeMetric(iterateSamples),
        summarizeMetric(eraseSamples),
        checksum
    };
}

bool overlapsBestCi(const MetricSummary& metric, const MetricSummary& bestMetric) {
    const double low = metric.mean - metric.ci95;
    const double high = metric.mean + metric.ci95;
    const double bestLow = bestMetric.mean - bestMetric.ci95;
    const double bestHigh = bestMetric.mean + bestMetric.ci95;
    return low <= bestHigh && high >= bestLow;
}

constexpr int kSlowdownWidth = 7;

std::string formatMetricCell(const MetricSummary& metric, const MetricSummary& bestMetric) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << metric.mean << "±" << metric.ci95;
    if (std::fabs(metric.mean - bestMetric.mean) < 0.0005) {
        out << '*';
    } else if (overlapsBestCi(metric, bestMetric)) {
        out << '~';
    } else {
        out << ' ';
    }

    const double slowdown = ((metric.mean / bestMetric.mean) - 1.0) * 100.0;
    if (slowdown > 0.05) {
        std::ostringstream slowdownOut;
        slowdownOut << '+' << std::fixed << std::setprecision(0) << slowdown << '%';
        out << ' ' << std::setw(kSlowdownWidth) << slowdownOut.str();
    } else {
        out << ' ' << std::setw(kSlowdownWidth) << "";
    }
    return out.str();
}

std::string colorizeCell(
    const std::string& text,
    const MetricSummary& metric,
    const MetricSummary& bestMetric,
    int width
) {
    const int padding = std::max(0, width - static_cast<int>(text.size()));
    const double slowdown = ((metric.mean / bestMetric.mean) - 1.0) * 100.0;

    int red = 0;
    int green = 0;
    if (std::fabs(metric.mean - bestMetric.mean) < 0.0005) {
        red = 0;
        green = 215;
    } else if (overlapsBestCi(metric, bestMetric)) {
        red = 90;
        green = 200;
    } else if (slowdown <= 5.0) {
        red = 140;
        green = 200;
    } else if (slowdown <= 15.0) {
        red = 190;
        green = 190;
    } else if (slowdown <= 35.0) {
        red = 220;
        green = 150;
    } else if (slowdown <= 75.0) {
        red = 235;
        green = 110;
    } else {
        red = 220;
        green = 70;
    }

    std::ostringstream out;
    out << std::string(padding, ' ')
        << "\033[38;2;" << red << ';' << green << ";0m"
        << text
        << "\033[0m";
    return out.str();
}

void printDivider() {
    std::cout << std::string(132, '-') << '\n';
}

void printResultTable(const Workload<uint16_t>&) = delete;

template <typename Value>
void printResultTable(const Workload<Value>& workload, const std::vector<NamedResult>& results) {
    std::array<MetricSummary, 4> best = {
        results.front().result.insert,
        results.front().result.contains,
        results.front().result.iterate,
        results.front().result.erase
    };

    for (const NamedResult& named : results) {
        if (named.result.insert.mean < best[0].mean) {
            best[0] = named.result.insert;
        }
        if (named.result.contains.mean < best[1].mean) {
            best[1] = named.result.contains;
        }
        if (named.result.iterate.mean < best[2].mean) {
            best[2] = named.result.iterate;
        }
        if (named.result.erase.mean < best[3].mean) {
            best[3] = named.result.erase;
        }
    }

    std::cout << std::left << std::setw(14) << workload.name
              << std::setw(14) << results.front().impl
              << colorizeCell(formatMetricCell(results.front().result.insert, best[0]), results.front().result.insert, best[0], 26)
              << colorizeCell(formatMetricCell(results.front().result.contains, best[1]), results.front().result.contains, best[1], 26)
              << colorizeCell(formatMetricCell(results.front().result.iterate, best[2]), results.front().result.iterate, best[2], 26)
              << colorizeCell(formatMetricCell(results.front().result.erase, best[3]), results.front().result.erase, best[3], 26)
              << '\n';

    for (std::size_t i = 1; i < results.size(); ++i) {
        const NamedResult& named = results[i];
        std::cout << std::left << std::setw(14) << ""
                  << std::setw(14) << named.impl
                  << colorizeCell(formatMetricCell(named.result.insert, best[0]), named.result.insert, best[0], 26)
                  << colorizeCell(formatMetricCell(named.result.contains, best[1]), named.result.contains, best[1], 26)
                  << colorizeCell(formatMetricCell(named.result.iterate, best[2]), named.result.iterate, best[2], 26)
                  << colorizeCell(formatMetricCell(named.result.erase, best[3]), named.result.erase, best[3], 26)
                  << '\n';
    }
    printDivider();
}

template <typename Value>
bool runBenchmarksForType(const char* valueName) {
    constexpr std::size_t kIterations = 50000000;
    constexpr std::size_t kSamples = 5;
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
    std::cout << "Iterations per workload: " << kIterations << " / setSize"
              << "   samples: " << kSamples
              << "   (* = best mean, ~ = CI overlaps best, colors by % slower)\n\n";
    std::cout << std::left << std::setw(14) << "workload"
              << std::setw(14) << "implementation"
              << std::right << std::setw(26) << "insert ns/op"
              << std::setw(26) << "contains ns/op"
              << std::setw(26) << "iterate ns/op"
              << std::setw(26) << "erase ns/op"
              << '\n';
    printDivider();

    for (const Workload<Value>& workload : workloads) {
        const auto small = runWorkloadSamples<Value, SmallType>(workload, kIterations / workload.setSize, kSamples);
        const auto stdset = runWorkloadSamples<Value, StdType>(workload, kIterations / workload.setSize, kSamples);
        const auto smallUnordered = runWorkloadSamples<Value, SmallUnorderedType>(workload, kIterations / workload.setSize, kSamples);
        const auto stdunordered = runWorkloadSamples<Value, StdUnorderedType>(workload, kIterations / workload.setSize, kSamples);

        const std::vector<NamedResult> results = {
            {"SmallSet", small},
            {"std::set", stdset},
            {"SmallUnord", smallUnordered},
            {"std::unord", stdunordered}
        };
        printResultTable(workload, results);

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
    if (!runBenchmarksForType<uint8_t>("uint8_t")) {
        return 1;
    }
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
