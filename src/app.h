#pragma once

#include "onedrive_system.h"
#include <array>
#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/** @brief 所有界面状态由主线程维护。后台任务持有只读扫描快照。 */
class RecoveryApp
{
  public:
    explicit RecoveryApp(bool demo = false, int page = 0);
    ~RecoveryApp();
    void Render();
    [[nodiscard]] auto Busy() const -> bool { return task_.valid(); }
    void Cancel() { cancel_.store(true); }

  private:
    enum class Job { Scan, Copy, Repair, Export };
    struct Result
    {
        std::shared_ptr<recovery::ScanResult> scan;
        recovery::OneDriveEnvironment environment;
        std::vector<std::string> messages;
        std::string outcome;
        bool failed {};
    };

    void Start(Job job);
    void Poll();
    void Log(const std::string& text);
    void SetScan(std::shared_ptr<recovery::ScanResult> scan);
    void Filter();
    void Sidebar();
    void Overview();
    void Files();
    void Settings();
    void Activity();
    void Confirmation();
    void Working();
    bool demo_ {};
    int page_ {};
    int filter_ {};
    int folder_ { -1 };
    int modal_ {};
    float width_ {}, height_ {}, left_ {}, span_ {};
    std::array<char, 160> query_ {};
    std::array<char, 16> phrase_ {};
    recovery::OneDriveEnvironment env_;
    std::shared_ptr<const recovery::ScanResult> scan_;
    std::vector<std::size_t> rows_;
    std::vector<std::size_t> counts_;
    std::size_t conflicts_ {};
    std::vector<std::string> log_;
    std::string status_;
    bool error_ {};
    bool remove_ {};
    bool stop_ {};
    bool disable_ {};
    bool restore_ { true };
    Job job_ { Job::Scan };
    std::atomic_bool cancel_ {};
    std::mutex mutex_;
    recovery::ProgressSnapshot progress_;
    std::future<Result> task_;
};
