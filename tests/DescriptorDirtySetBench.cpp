#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

#include "DescriptorDirtySetAdapters.h"

using OpenEra::Graphics::Testing::CreateDirtySetAdapter;

namespace
{
using Clock = std::chrono::steady_clock;

enum class OperationKind : uint8_t
{
    Mark,
    Remove,
    All,
    Part,
    Take,
};

struct Operation
{
    OperationKind Kind = OperationKind::Mark;
    uint32_t Slot = 0;
    uint64_t Mask = ~uint64_t{0};
    uint32_t Parts = 1;
    uint32_t Part = 0;
};

using OperationList = std::vector<Operation>;

struct Options
{
    std::string_view Candidate = "atomic";
    std::string_view Workload = "sparse";
    uint32_t Seed = 0x51A7E123;
    uint32_t Slots = 8192;
    uint32_t Operations = 50000;
};

struct Measurement
{
    bool Correct = false;
    uint32_t FailedCases = 0;
    uint64_t OperationCount = 0;
    uint64_t ElapsedNs = 0;
    uint64_t TakeLatencyNs = 0;
    uint64_t DrainedItems = 0;
};

uint32_t NextDeterministic(uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

template <typename T>
bool ParseInteger(std::string_view value, T& result) noexcept
{
    const char* const first = value.data();
#pragma warning(suppress : 26481) // from_chars requires a pointer range.
    const char* const last = first + value.size();
    const auto [end, error] = std::from_chars(first, last, result);
    return error == std::errc{} && end == last;
}

template <typename T>
bool AppendJsonNumber(std::string& output, T value)
{
    std::array<char, 64> buffer{};
    char* const first = buffer.data();
#pragma warning(suppress : 26481) // to_chars requires a pointer range.
    char* const last = first + buffer.size();
    const auto [end, error] = std::to_chars(first, last, value);
    if (error != std::errc{})
    {
        return false;
    }

    output.append(first, static_cast<std::size_t>(std::distance(first, end)));
    return true;
}

bool IsSupportedWorkload(std::string_view workload) noexcept
{
    if (workload == "sparse" || workload == "dense" || workload == "repeated-mark")
    {
        return true;
    }
    if (workload == "remove-heavy" || workload == "multi-writer-drainer")
    {
        return true;
    }
    return workload == "controlled-half-full-take";
}

std::vector<Operation> BuildOperations(const Options& options)
{
    constexpr std::array<uint32_t, 7> kParts = {1, 2, 4, 8, 16, 32, 64};
    uint32_t state = options.Seed == 0 ? 0xA341316CU : options.Seed;
    uint32_t domain = options.Slots;

    if (options.Workload == "sparse")
    {
        domain = std::max(64U, options.Slots / 32U);
    }
    else if (options.Workload == "repeated-mark")
    {
        domain = std::min(64U, options.Slots);
    }

    std::vector<Operation> operations;
    operations.reserve(options.Operations);

    for (uint32_t index = 0; index < options.Operations; ++index)
    {
        const uint32_t choice = NextDeterministic(state) % 100U;
        Operation operation;
        operation.Slot = NextDeterministic(state) % domain;

        if (options.Workload == "sparse")
        {
            if (choice < 55)
            {
                operation.Kind = OperationKind::Mark;
            }
            else if (choice < 65)
            {
                operation.Kind = OperationKind::Remove;
            }
            else if (choice < 85)
            {
                operation.Kind = OperationKind::All;
            }
            else if (choice < 95)
            {
                operation.Kind = OperationKind::Part;
            }
            else
            {
                operation.Kind = OperationKind::Take;
            }
        }
        else if (options.Workload == "dense")
        {
            if (choice < 55)
            {
                operation.Kind = OperationKind::Mark;
            }
            else if (choice < 68)
            {
                operation.Kind = OperationKind::Remove;
            }
            else if (choice < 85)
            {
                operation.Kind = OperationKind::All;
            }
            else if (choice < 95)
            {
                operation.Kind = OperationKind::Part;
            }
            else
            {
                operation.Kind = OperationKind::Take;
            }
        }
        else if (options.Workload == "repeated-mark")
        {
            if (choice < 70)
            {
                operation.Kind = OperationKind::Mark;
            }
            else if (choice < 76)
            {
                operation.Kind = OperationKind::Remove;
            }
            else if (choice < 91)
            {
                operation.Kind = OperationKind::All;
            }
            else if (choice < 96)
            {
                operation.Kind = OperationKind::Part;
            }
            else
            {
                operation.Kind = OperationKind::Take;
            }
        }
        else if (choice < 20)
        {
            operation.Kind = OperationKind::Mark;
        }
        else if (choice < 75)
        {
            operation.Kind = OperationKind::Remove;
        }
        else if (choice < 90)
        {
            operation.Kind = OperationKind::All;
        }
        else if (choice < 95)
        {
            operation.Kind = OperationKind::Part;
        }
        else
        {
            operation.Kind = OperationKind::Take;
        }

        if (operation.Kind == OperationKind::All)
        {
            const uint64_t high = static_cast<uint64_t>(NextDeterministic(state)) << 32;
            const uint64_t low = NextDeterministic(state);
            operation.Mask = high | low;
        }
        else if (operation.Kind == OperationKind::Part)
        {
            operation.Parts = kParts.at(NextDeterministic(state) % kParts.size());
            operation.Part = NextDeterministic(state) % operation.Parts;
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
    auto actual = CreateDirtySetAdapter(candidate, options.Slots);
    std::set<uint32_t> expected;
    uint32_t failures = 0;

    for (const Operation& operation : operations)
    {
        switch (operation.Kind)
        {
        case OperationKind::Mark:
        {
            const bool expectedResult = operation.Slot < options.Slots;
            if (actual->Mark(operation.Slot) != expectedResult)
            {
                ++failures;
            }
            if (expectedResult)
            {
                expected.insert(operation.Slot);
            }
            break;
        }
        case OperationKind::Remove:
        {
            const bool expectedResult = expected.erase(operation.Slot) != 0;
            if (actual->Remove(operation.Slot) != expectedResult)
            {
                ++failures;
            }
            break;
        }
        case OperationKind::All:
            if (actual->All(operation.Mask) != SelectExpected(expected, operation.Mask))
            {
                ++failures;
            }
            break;
        case OperationKind::Part:
            if (actual->Part(operation.Parts, operation.Part) !=
                SelectExpectedPart(expected, operation.Parts, operation.Part))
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

Measurement MeasureControlledDrain(const Options& options)
{
    Measurement result;
    result.OperationCount = 1;
    const uint32_t expectedCount = options.Slots / 2U;
    std::vector<uint32_t> expected;
    expected.reserve(expectedCount);
    for (uint32_t slot = 0; slot < expectedCount; ++slot)
    {
        expected.push_back(slot);
    }

    auto preflight = CreateDirtySetAdapter(options.Candidate, options.Slots);
    for (uint32_t slot = 0; slot < expectedCount; ++slot)
    {
        if (!preflight->Mark(slot))
        {
            ++result.FailedCases;
        }
    }
    if (preflight->Take() != expected || !preflight->Take().empty())
    {
        ++result.FailedCases;
    }

    auto actual = CreateDirtySetAdapter(options.Candidate, options.Slots);
    for (uint32_t slot = 0; slot < expectedCount; ++slot)
    {
        if (!actual->Mark(slot))
        {
            ++result.FailedCases;
        }
    }

    const auto begin = Clock::now();
    const auto drained = actual->Take();
    const auto end = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    result.ElapsedNs = std::max<uint64_t>(1, static_cast<uint64_t>(elapsed));
    result.TakeLatencyNs = result.ElapsedNs;
    result.DrainedItems = drained.size();
    if (drained != expected || !actual->Take().empty())
    {
        ++result.FailedCases;
    }

    result.Correct = result.FailedCases == 0;
    return result;
}

Measurement MeasureSequential(const Options& options, const std::vector<Operation>& operations)
{
    Measurement result;
    result.OperationCount = operations.size();
    result.FailedCases = VerifySequential(options.Candidate, options, operations);

    auto actual = CreateDirtySetAdapter(options.Candidate, options.Slots);
    uint64_t drainedItems = 0;
    const auto begin = Clock::now();
    for (const Operation& operation : operations)
    {
        switch (operation.Kind)
        {
        case OperationKind::Mark:
            std::ignore = actual->Mark(operation.Slot);
            break;
        case OperationKind::Remove:
            std::ignore = actual->Remove(operation.Slot);
            break;
        case OperationKind::All:
            (void)actual->All(operation.Mask);
            break;
        case OperationKind::Part:
            (void)actual->Part(operation.Parts, operation.Part);
            break;
        case OperationKind::Take:
            drainedItems += actual->Take().size();
            break;
        }
    }
    const auto end = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    result.ElapsedNs = std::max<uint64_t>(1, static_cast<uint64_t>(elapsed));
    result.DrainedItems = drainedItems;

    result.Correct = result.FailedCases == 0;
    return result;
}

Measurement MeasureConcurrent(const Options& options)
{
    constexpr uint32_t kWorkers = 4;
    constexpr uint32_t kDrainers = 2;
    Measurement result;
    result.OperationCount = options.Slots;

    const auto run = [&](bool measured, uint32_t& failures, uint64_t& elapsedNs, uint64_t& drainedItems)
    {
        auto actual = CreateDirtySetAdapter(options.Candidate, options.Slots);
        std::atomic<uint32_t> activeWorkers{kWorkers};
        std::atomic<bool> invalidMark{false};
        std::array<std::vector<uint32_t>, kDrainers> drained;
        for (auto& batch : drained)
        {
            batch.reserve(static_cast<std::size_t>(options.Slots / kDrainers) + 64U);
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
                    for (uint32_t slot = worker; slot < options.Slots; slot += kWorkers)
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
        combined.reserve(options.Slots);
        for (const auto& batch : drained)
        {
            combined.insert(combined.end(), batch.begin(), batch.end());
        }
        std::ranges::sort(combined);
        if (combined.size() != options.Slots)
        {
            ++failures;
        }
        else
        {
            for (uint32_t slot = 0; slot < options.Slots; ++slot)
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

    run(true, result.FailedCases, result.ElapsedNs, result.DrainedItems);
    result.FailedCases += preflightFailures;
    result.Correct = result.FailedCases == 0;
    return result;
}

void PrintUsage() noexcept
{
    std::fputs("Usage: DescriptorDirtySetBench --candidate atomic|mutex\n", stderr);
    std::fputs("  --workload sparse|dense|repeated-mark|remove-heavy\n", stderr);
    std::fputs("  --workload multi-writer-drainer|controlled-half-full-take\n", stderr);
    std::fputs("  [--seed N] [--slots N] [--operations N]\n", stderr);
}

} // namespace

// clang-format off
#ifdef _MSC_VER
#pragma warning(suppress : 26461) // The standard C++ entry-point signature requires char**.
#endif
// clang-format on
int main(int argc, char** argv)
{
    if (argc < 0 || argv == nullptr)
    {
        PrintUsage();
        return 2;
    }

    const std::span<char*> arguments{argv, static_cast<std::size_t>(argc)};
    try
    {
        Options options;
        auto nextArgument = arguments.begin();
        ++nextArgument; // argv[0] is the executable name.
        while (nextArgument != arguments.end())
        {
            if (*nextArgument == nullptr)
            {
                PrintUsage();
                return 2;
            }

            const std::string_view argument(*nextArgument);
            ++nextArgument;
            if (nextArgument == arguments.end() || *nextArgument == nullptr)
            {
                PrintUsage();
                return 2;
            }

            const std::string_view value(*nextArgument);
            ++nextArgument;
            if (argument == "--candidate")
            {
                options.Candidate = value;
            }
            else if (argument == "--workload")
            {
                options.Workload = value;
            }
            else if (argument == "--seed")
            {
                if (!ParseInteger(value, options.Seed))
                {
                    PrintUsage();
                    return 2;
                }
            }
            else if (argument == "--slots")
            {
                if (!ParseInteger(value, options.Slots))
                {
                    PrintUsage();
                    return 2;
                }
            }
            else if (argument == "--operations")
            {
                if (!ParseInteger(value, options.Operations))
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

        if (options.Candidate != "atomic" && options.Candidate != "mutex")
        {
            PrintUsage();
            return 2;
        }
        if (!IsSupportedWorkload(options.Workload) || options.Slots < 256)
        {
            PrintUsage();
            return 2;
        }
        if (options.Workload == "controlled-half-full-take" && options.Slots % 2U != 0)
        {
            PrintUsage();
            return 2;
        }
        if (options.Workload != "multi-writer-drainer" && options.Workload != "controlled-half-full-take" &&
            options.Operations == 0)
        {
            PrintUsage();
            return 2;
        }

        Measurement result;
        if (options.Workload == "multi-writer-drainer")
        {
            result = MeasureConcurrent(options);
        }
        else if (options.Workload == "controlled-half-full-take")
        {
            result = MeasureControlledDrain(options);
        }
        else
        {
            result = MeasureSequential(options, BuildOperations(options));
        }

        const double seconds = static_cast<double>(result.ElapsedNs) / 1'000'000'000.0;
        const double operationsPerSecond = static_cast<double>(result.OperationCount) / seconds;
        const double elapsedNsPerOperation =
            static_cast<double>(result.ElapsedNs) / static_cast<double>(result.OperationCount);

        std::string output = R"({"candidate":")";
        output.append(options.Candidate.data(), options.Candidate.size());
        output.append(R"(","workload":")");
        output.append(options.Workload.data(), options.Workload.size());
        output.append(R"(","correct":)");
        output.append(result.Correct ? "true" : "false");
        output.append(R"(,"failed_cases":)");
        if (!AppendJsonNumber(output, result.FailedCases))
        {
            return 2;
        }
        output.append(R"(,"operation_count":)");
        if (!AppendJsonNumber(output, result.OperationCount))
        {
            return 2;
        }
        output.append(R"(,"elapsed_ns":)");
        if (!AppendJsonNumber(output, result.ElapsedNs))
        {
            return 2;
        }
        output.append(R"(,"operations_per_second":)");
        if (!AppendJsonNumber(output, operationsPerSecond))
        {
            return 2;
        }
        output.append(R"(,"elapsed_ns_per_operation":)");
        if (!AppendJsonNumber(output, elapsedNsPerOperation))
        {
            return 2;
        }
        output.append(R"(,"take_latency_ns":)");
        if (!AppendJsonNumber(output, result.TakeLatencyNs))
        {
            return 2;
        }
        output.append(R"(,"drained_items":)");
        if (!AppendJsonNumber(output, result.DrainedItems))
        {
            return 2;
        }
        output.push_back('}');
        output.push_back('\n');
        if (std::fwrite(output.data(), 1, output.size(), stdout) != output.size())
        {
            return 2;
        }

        return 0;
    }
    catch (const std::exception& error)
    {
        std::fputs("DescriptorDirtySetBench: ", stderr);
        std::fputs(error.what(), stderr);
        std::fputc('\n', stderr);
        return 2;
    }
}
