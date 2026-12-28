#include "RunReport.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <format>
#include <fstream>
#include <mutex>
#include <stop_token>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <Windows.h>

#include "Kernel/AccessStats.h"
#include "Kernel/StubRegistry.h"

namespace OpenEra::App
{
namespace
{
using namespace std::chrono_literals;

constexpr auto kInterval = 1s;
constexpr std::string_view kSummaryFile = "summary.txt";
// What a report still says if OpenEra never finished it.
constexpr std::string_view kRunning =
    "running (if OpenEra has stopped, it crashed or was killed; this is the last state)";

struct Report
{
    std::mutex Mutex; // Guards the fields below.
    std::condition_variable_any Wake;
    std::filesystem::path Folder;
    Kernel::StubRegistry* Stubs = nullptr;
    std::string Header;
    bool Running = false;
    bool CollectAccessStats = false;
    std::vector<std::string> WrittenLines;
    std::string WrittenStatus;
};

Report& State() noexcept
{
    static Report report;
    return report;
}

std::atomic<bool>& NextRunAccessStats() noexcept
{
    static std::atomic<bool> enabled{false};
    return enabled;
}

// Serializes starting and finishing, which may come from a console control thread.
std::mutex& Control() noexcept
{
    static std::mutex control;
    return control;
}

std::jthread& Worker() noexcept
{
    static std::jthread worker;
    return worker;
}

std::string Now()
{
    return std::format("{:%Y-%m-%d %H:%M:%S} UTC",
                       std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
}

// Writes access counters separately so paths and range details stay out of the headline summary.
void WriteAccessLocked(const Report& report) noexcept
{
    if (!report.CollectAccessStats)
    {
        return;
    }
    try
    {
        const auto writeAtomic = [](const std::filesystem::path& final, const std::string& contents)
        {
            auto temporary = final;
            temporary += ".tmp";
            {
                std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
                out << contents;
                if (!out.flush())
                {
                    return false;
                }
            }
            constexpr DWORD kReplaceFlags = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;
            if (MoveFileExW(temporary.c_str(), final.c_str(), kReplaceFlags) == FALSE)
            {
                std::error_code error;
                std::filesystem::remove(temporary, error);
                return false;
            }
            return true;
        };
        const auto& stats = Kernel::AccessStats::Instance();
        std::ignore = writeAtomic(report.Folder / "access.txt", stats.FormatReport());
        std::ignore = writeAtomic(report.Folder / "access.json", stats.FormatJsonReport());
    }
    catch (...) // NOLINT(bugprone-empty-catch): diagnostics must never affect the title.
    {
    }
}
// Rewrites summary.txt if the summary or status changed. Called with the state locked.
void WriteLocked(Report& report, std::string_view status) noexcept
{
    WriteAccessLocked(report);
    try
    {
        auto lines = report.Stubs->SummaryLines();
        if (lines == report.WrittenLines && status == report.WrittenStatus)
        {
            return;
        }
        const auto final = report.Folder / kSummaryFile;
        auto temporary = final;
        temporary += ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out << report.Header << "Status: " << status << "\r\nUpdated: " << Now() << "\r\n\r\n";
            for (const auto& line : lines)
            {
                out << line << "\r\n";
            }
            if (!out.flush())
            {
                return;
            }
        }
        if (MoveFileExW(temporary.c_str(), final.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE)
        {
            return;
        }
        report.WrittenLines = std::move(lines);
        report.WrittenStatus = status;
    }
    catch (...) // NOLINT(bugprone-empty-catch): the next update tries again.
    {
    }
}

void Run(const std::stop_token& stop) noexcept
{
    try
    {
        auto& report = State();
        std::unique_lock lock(report.Mutex);
        while (!stop.stop_requested())
        {
            std::ignore = report.Wake.wait_for(lock, stop, kInterval, [] { return false; });
            if (report.Running && !stop.stop_requested())
            {
                WriteLocked(report, kRunning);
            }
        }
    }
    catch (...) // NOLINT(bugprone-empty-catch): updates stop; FinishRunReport still writes the end.
    {
    }
}

BOOL WINAPI OnConsoleControl(DWORD /*type*/) noexcept
{
    FinishRunReport("ended early: OpenEra's console was closed or interrupted");
    return FALSE; // Let Windows end the process as usual.
}
} // namespace

std::filesystem::path CreateReportFolder(const std::filesystem::path& titleData, size_t keep)
{
    const auto root = titleData / "Reports";
    std::filesystem::create_directories(root);
    const std::string stamp =
        std::format("{:%Y%m%d-%H%M%S}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    auto folder = root / stamp;
    for (int suffix = 2; std::filesystem::exists(folder); ++suffix)
    {
        folder = root / std::format("{}-{}", stamp, suffix);
    }
    std::filesystem::create_directory(folder);

    // Report folder names sort by time, oldest first.
    std::vector<std::filesystem::path> folders;
    for (const auto& entry : std::filesystem::directory_iterator(root))
    {
        if (entry.is_directory())
        {
            folders.push_back(entry.path());
        }
    }
    std::ranges::sort(folders);
    for (size_t index = 0; index + keep < folders.size(); ++index)
    {
        std::error_code error;
        std::filesystem::remove_all(folders.at(index), error);
    }
    return folder;
}

void SetNextRunAccessStats(bool enabled) noexcept
{
    NextRunAccessStats().store(enabled, std::memory_order_relaxed);
}

void StartRunReport(const std::filesystem::path& folder, Kernel::StubRegistry& stubs, std::string header)
{
    FinishRunReport("ended: another report started");
    const std::scoped_lock control(Control());
    Kernel::AccessStats::Instance().Reset();
    const bool collectAccessStats = NextRunAccessStats().exchange(false, std::memory_order_relaxed);
    Kernel::AccessStats::Instance().SetEnabled(collectAccessStats);
    auto& report = State();
    {
        const std::scoped_lock lock(report.Mutex);
        report.Folder = folder;
        report.Stubs = &stubs;
        report.Header = std::move(header);
        report.WrittenLines.clear();
        report.WrittenStatus.clear();
        report.CollectAccessStats = collectAccessStats;
        report.Running = true;
        WriteLocked(report, kRunning);
    }
    Worker() = std::jthread(Run);
    SetConsoleCtrlHandler(&OnConsoleControl, TRUE);
}

void FinishRunReport(std::string_view status) noexcept
{
    try
    {
        const std::scoped_lock control(Control());
        auto& report = State();
        {
            const std::scoped_lock lock(report.Mutex);
            if (!report.Running)
            {
                Kernel::AccessStats::Instance().SetEnabled(false);
                report.CollectAccessStats = false;
                return;
            }
            report.Running = false;
            // Close new operation admission and drain complete DirectStorage requests before the final snapshot.
            Kernel::AccessStats::Instance().SetEnabled(false);
            WriteLocked(report, status);
            report.CollectAccessStats = false;
            report.Stubs = nullptr;
        }
        SetConsoleCtrlHandler(&OnConsoleControl, FALSE);
        if (Worker().joinable())
        {
            Worker().request_stop();
            Worker().join();
        }
    }
    catch (...) // NOLINT(bugprone-empty-catch): reporting is best effort.
    {
    }
}
} // namespace OpenEra::App
