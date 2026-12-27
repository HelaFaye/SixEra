#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <set>
#include <string_view>
#include <thread>
#include <vector>

#include "DescriptorDirtySetAdapters.h"

using OpenEra::Graphics::Testing::CreateDirtySetAdapter;

namespace
{
using Clock = std::chrono::steady_clock;

enum class OperationKind
{
    Mark,
    Remove,
    All,
    Part,
    Take,
};

struct Operation
{
    OperationKind kind = OperationKind::Mark;
    uint32_t slot = 0;
    uint64_t mask = ~uint64_t{0};
    uint32_t parts = 1;
    uint32_t part = 0;
};

using OperationList = std::vector<Operation>;

struct Options
{
    std::string_view candidate = "atomic";
    std::string_view workload = "sparse";
    uint32_t seed = 0x51A7E123;
    uint32_t slots = 8192;
    uint32_t operations = 50000;
};

struct Measurement
{
    bool correct = false;
    uint32_t failedCases = 0;
    uint64_t operationCount = 0;
    uint64_t elapsedNs = 0;
    uint64_t takeLatencyNs = 0;
    uint64_t drainedItems = 0;
};

uint32_t NextDeterministic(uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

template <typename T>
bool ParseInteger(std::string_view value, T& result)
{
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    return error == std::errc{} && end == value.data() + value.size();
}

bool IsSupportedWorkload(std::string_view workload)
{
    if (workload == "sparse" || workload == "dense" || workload == "repeated-mark")
    {
        return true;
    }
    return workload == "remove-heavy" || workload == "multi-writer-drainer";
}

std::vector<Operation> BuildOperations(const Options& options)
{
    constexpr std::array<uint32_t, 7> kParts = {1, 2, 4, 8, 16, 32, 64};
    uint32_t state = options.seed == 0 ? 0xA341316CU : options.seed;
    uint32_t domain = options.slots;

    if (options.workload == "sparse")
    {
        domain = std::max(64U, options.slots / 32U);
    }
    else if (options.workload == "repeated-mark")
    {
        domain = std::min(64U, options.slots);
    }

    std::vector<Operation> operations;
    operations.reserve(options.operations);

    for (uint32_t index = 0; index < options.operations; ++index)
    {
        const uint32_t choice = NextDeterministic(state) % 100U;
        Operation operation;
        operation.slot = NextDeterministic(state) % domain;

        if (options.workload == "sparse")
        {
            if (choice < 55)
            {
                operation.kind = OperationKind::Mark;
            }
            else if (choice < 65)
            {
                operation.kind = OperationKind::Remove;
            }
            else if (choice < 85)
            {
                operation.kind = OperationKind::All;
            }
            else if (choice < 95)
            {
                operation.kind = OperationKind::Part;
            }
            else
            {
                operation.kind = OperationKind::Take;
            }
        }
        else if (options.workload == "dense")
        {
            if (choice < 55)
            {
                operation.kind = OperationKind::Mark;
            }
            else if (choice < 68)
            {
                operation.kind = OperationKind::Remove;
            }
            else if (choice < 85)
            {
                operation.kind = OperationKind::All;
            }
            else if (choice < 95)
            {
                operation.kind = OperationKind::Part;
            }
            else
            {
                operation.kind = OperationKind::Take;
            }
        }
        else if (options.workload == "repeated-mark")
        {
            if (choice < 70)
            {
                operation.kind = OperationKind::Mark;
            }
            else if (choice < 76)
            {
                operation.kind = OperationKind::Remove;
            }
            else if (choice < 91)
            {
                operation.kind = OperationKind::All;
            }
            else if (choice < 96)
            {
                operation.kind = OperationKind::Part;
            }
            else
            {
                operation.kind = OperationKind::Take;
            }
        }
        else if (choice < 20)
        {
            operation.kind = OperationKind::Mark;
        }
        else if (choice < 75)
        {
            operation.kind = OperationKind::Remove;
        }
        else if (choice < 90)
        {
            operation.kind = OperationKind::All;
        }
        else if (choice < 95)
        {
            operation.kind = OperationKind::Part;
        }
        else
        {
            operation.kind = OperationKind::Take;
        }

        if (operation.kind == OperationKind::All)
        {
            const uint64_t high = static_cast<uint64_t>(NextDeterministic(state)) << 32;
            const uint64_t low = NextDeterministic(state);
            operation.mask = high | low;
        }
        else if (operation.kind == OperationKind::Part)
        {
            operation.parts = kParts.at(NextDeterministic(state) % kParts.size());
            operation.part = NextDeterministic(state) % operation.parts;
        }

        operations.push_back(operation);
    }

    return operations;
}

std::vector<uint32_t> SelectExpected(const std::set<uint32_t>& expected, uint64_t mask)
{
    std::vector<uint32_t> result;
    for (const uint32_t slot : expected)
    {
        if ((mask & (uint64_t{1} << (slot % 64U))) != 0)
        {
            result.push_back(slot);
        }
    }
    return result;
}

std::vector<uint32_t> SelectExpectedPart(const std::set<uint32_t>& expected, uint32_t parts, uint32_t part)
{
    std::vector<uint32_t> result;
    if (parts == 0 || part >= parts || 64 % parts != 0)
    {
        return result;
    }

    for (const uint32_t slot : expected)
    {
        if (((slot % 64U) % parts) == part)
        {
            result.push_back(slot);
        }
    }
    return result;
}

uint32_t VerifySequential(std::string_view candidate, const Options& options, const OperationList& operations)
{
    auto actual = CreateDirtySetAdapter(candidate, options.slots);
    std::set<uint32_t> expected;
    uint32_t failures = 0;

    for (const Operation& operation : operations)
    {
        switch (operation.kind)
        {
        case OperationKind::Mark:
        {
            const bool expectedResult = operation.slot < options.slots;
            if (actual->Mark(operation.slot) != expectedResult)
            {
                ++failures;
            }
            if (expectedResult)
            {
                expected.insert(operation.slot);
            }
            break;
        }
        case OperationKind::Remove:
        {
            const bool expectedResult = expected.erase(operation.slot) != 0;
            if (actual->Remove(operation.slot) != expectedResult)
            {
                ++failures;
            }
            break;
        }
        case OperationKind::All:
            if (actual->All(operation.mask) != SelectExpected(expected, operation.mask))
            {
                ++failures;
            }
            break;
        case OperationKind::Part:
            if (actual->Part(operation.parts, operation.part) !=
                SelectExpectedPart(expected, operation.parts, operation.part))
            {
                ++failures;
            }
            break;
        case OperationKind::Take:
        {
            const std::vector<uint32_t> reference(expected.begin(), expected.end());
            if (actual->Take() != reference)
            {
                ++failures;
            }
            expected.clear();
            break;
        }
        }
    }

    const std::vector<uint32_t> finalExpected(expected.begin(), expected.end());
    if (actual->Take() != finalExpected)
    {
        ++failures;
    }
    return failures;
}

uint64_t MeasureDrainLatency(std::string_view candidate, uint32_t slots, uint32_t& failures)
{
    auto actual = CreateDirtySetAdapter(candidate, slots);
    const uint32_t expectedCount = slots / 2U;
    for (uint32_t slot = 0; slot < expectedCount; ++slot)
    {
        if (!actual->Mark(slot))
        {
            ++failures;
        }
    }

    const auto begin = Clock::now();
    const auto drained = actual->Take();
    const auto end = Clock::now();
    if (drained.size() != expectedCount)
    {
        ++failures;
    }
    else
    {
        for (uint32_t slot = 0; slot < expectedCount; ++slot)
        {
            if (drained.at(slot) != slot)
            {
                ++failures;
                break;
            }
        }
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    return std::max<uint64_t>(1, static_cast<uint64_t>(elapsed));
}

Measurement MeasureSequential(const Options& options, const std::vector<Operation>& operations)
{
    Measurement result;
    result.operationCount = operations.size();
    result.failedCases = VerifySequential(options.candidate, options, operations);

    auto actual = CreateDirtySetAdapter(options.candidate, options.slots);
    uint64_t drainedItems = 0;
    const auto begin = Clock::now();
    for (const Operation& operation : operations)
    {
        switch (operation.kind)
        {
        case OperationKind::Mark:
            (void)actual->Mark(operation.slot);
            break;
        case OperationKind::Remove:
            (void)actual->Remove(operation.slot);
            break;
        case OperationKind::All:
            (void)actual->All(operation.mask);
            break;
        case OperationKind::Part:
            (void)actual->Part(operation.parts, operation.part);
            break;
        case OperationKind::Take:
            drainedItems += actual->Take().size();
            break;
        }
    }
    const auto end = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    result.elapsedNs = std::max<uint64_t>(1, static_cast<uint64_t>(elapsed));
    result.drainedItems = drainedItems;

    result.takeLatencyNs = MeasureDrainLatency(options.candidate, options.slots, result.failedCases);
    result.correct = result.failedCases == 0;
    return result;
}

Measurement MeasureConcurrent(const Options& options)
{
    constexpr uint32_t kWorkers = 4;
    constexpr uint32_t kDrainers = 2;
    Measurement result;
    result.operationCount = options.slots;

    const auto run = [&](bool measured, uint32_t& failures, uint64_t& elapsedNs, uint64_t& drainedItems)
    {
        auto actual = CreateDirtySetAdapter(options.candidate, options.slots);
        std::atomic<uint32_t> activeWorkers{kWorkers};
        std::atomic<bool> invalidMark{false};
        std::array<std::vector<uint32_t>, kDrainers> drained;
        for (auto& batch : drained)
        {
            batch.reserve((options.slots / kDrainers) + 64U);
        }

        std::vector<std::thread> workers;
        std::vector<std::thread> drainers;
        workers.reserve(kWorkers);
        drainers.reserve(kDrainers);

        const auto begin = measured ? Clock::now() : Clock::time_point{};
        for (uint32_t drainer = 0; drainer < kDrainers; ++drainer)
        {
            drainers.emplace_back(
                [drainer, &activeWorkers, &actual, &drained]
                {
                    while (activeWorkers.load(std::memory_order_acquire) != 0)
                    {
                        const auto batch = actual->Take();
                        auto& output = drained.at(drainer);
                        output.insert(output.end(), batch.begin(), batch.end());
                        std::this_thread::yield();
                    }
                    const auto finalBatch = actual->Take();
                    auto& output = drained.at(drainer);
                    output.insert(output.end(), finalBatch.begin(), finalBatch.end());
                });
        }

        for (uint32_t worker = 0; worker < kWorkers; ++worker)
        {
            workers.emplace_back(
                [worker, options, &actual, &invalidMark, &activeWorkers]
                {
                    for (uint32_t slot = worker; slot < options.slots; slot += kWorkers)
                    {
                        if (!actual->Mark(slot))
                        {
                            invalidMark.store(true, std::memory_order_relaxed);
                            break;
                        }
                    }
                    activeWorkers.fetch_sub(1, std::memory_order_acq_rel);
                });
        }

        for (auto& worker : workers)
        {
            worker.join();
        }
        for (auto& drainer : drainers)
        {
            drainer.join();
        }
        const auto end = measured ? Clock::now() : Clock::time_point{};

        if (measured)
        {
            const auto durationNs = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
            elapsedNs = std::max<uint64_t>(1, static_cast<uint64_t>(durationNs));
        }
        if (invalidMark.load(std::memory_order_relaxed))
        {
            ++failures;
        }

        std::vector<uint32_t> combined;
        combined.reserve(options.slots);
        for (const auto& batch : drained)
        {
            combined.insert(combined.end(), batch.begin(), batch.end());
        }
        std::sort(combined.begin(), combined.end());
        if (combined.size() != options.slots)
        {
            ++failures;
        }
        else
        {
            for (uint32_t slot = 0; slot < options.slots; ++slot)
            {
                if (combined.at(slot) != slot)
                {
                    ++failures;
                    break;
                }
            }
        }
        drainedItems = combined.size();
        if (!actual->Take().empty())
        {
            ++failures;
        }
    };

    uint32_t preflightFailures = 0;
    uint64_t ignoredElapsed = 0;
    uint64_t ignoredDrained = 0;
    run(false, preflightFailures, ignoredElapsed, ignoredDrained);

    run(true, result.failedCases, result.elapsedNs, result.drainedItems);
    result.failedCases += preflightFailures;
    result.takeLatencyNs = MeasureDrainLatency(options.candidate, options.slots, result.failedCases);
    result.correct = result.failedCases == 0;
    return result;
}

void PrintUsage()
{
    std::cerr << "Usage: DescriptorDirtySetBench --candidate atomic|mutex --workload "
                 "sparse|dense|repeated-mark|remove-heavy|multi-writer-drainer "
                 "[--seed N] [--slots N] [--operations N]\n";
}

} // namespace

int main(int argc, char** argv)
{
    Options options;
    for (int index = 1; index < argc; ++index)
    {
        const std::string_view argument(argv[index]);
        if (index + 1 >= argc)
        {
            PrintUsage();
            return 2;
        }

        const std::string_view value(argv[++index]);
        if (argument == "--candidate")
        {
            options.candidate = value;
        }
        else if (argument == "--workload")
        {
            options.workload = value;
        }
        else if (argument == "--seed")
        {
            if (!ParseInteger(value, options.seed))
            {
                PrintUsage();
                return 2;
            }
        }
        else if (argument == "--slots")
        {
            if (!ParseInteger(value, options.slots))
            {
                PrintUsage();
                return 2;
            }
        }
        else if (argument == "--operations")
        {
            if (!ParseInteger(value, options.operations))
            {
                PrintUsage();
                return 2;
            }
        }
        else
        {
            PrintUsage();
            return 2;
        }
    }

    if (options.candidate != "atomic" && options.candidate != "mutex")
    {
        PrintUsage();
        return 2;
    }
    if (!IsSupportedWorkload(options.workload) || options.slots < 256)
    {
        PrintUsage();
        return 2;
    }
    if (options.workload != "multi-writer-drainer" && options.operations == 0)
    {
        PrintUsage();
        return 2;
    }

    Measurement result;
    if (options.workload == "multi-writer-drainer")
    {
        result = MeasureConcurrent(options);
    }
    else
    {
        result = MeasureSequential(options, BuildOperations(options));
    }

    const double seconds = static_cast<double>(result.elapsedNs) / 1'000'000'000.0;
    const double operationsPerSecond = static_cast<double>(result.operationCount) / seconds;
    const double elapsedNsPerOperation =
        static_cast<double>(result.elapsedNs) / static_cast<double>(result.operationCount);

    std::cout << "{\"candidate\":\"" << options.candidate << "\","
              << "\"workload\":\"" << options.workload << "\","
              << "\"correct\":" << (result.correct ? "true" : "false") << ","
              << "\"failed_cases\":" << result.failedCases << ","
              << "\"operation_count\":" << result.operationCount << ","
              << "\"elapsed_ns\":" << result.elapsedNs << ","
              << "\"operations_per_second\":" << operationsPerSecond << ","
              << "\"elapsed_ns_per_operation\":" << elapsedNsPerOperation << ","
              << "\"take_latency_ns\":" << result.takeLatencyNs << ","
              << "\"drained_items\":" << result.drainedItems << "}\n";

    return 0;
}
