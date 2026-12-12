#include "app.h"
#include "common.h"
#include "ui.h"

#include <Windows.h>
#include <objbase.h>
#include <cmath>
#include <shellapi.h>
#include <algorithm>
#include <chrono>
#include <format>
#include <sstream>
#include <string_view>

namespace fs = std::filesystem;
using namespace ui;

namespace
{
constexpr const char* Pages[] { "Overview", "File preview", "Windows settings", "Activity" };
constexpr const char* NavIcons[] { "\uE80F", "\uE8B7", "\uE713", "\uE81C" };
constexpr const char* FolderIcons[] { "\uE7F8", "\uE8A5", "\uE91B", "\uE8D6", "\uE714" };
constexpr Color FolderColors[] {
    IM_COL32(128, 182, 255, 255), IM_COL32(175, 157, 255, 255), IM_COL32(249, 155, 183, 255),
    IM_COL32(251, 191, 113, 255), IM_COL32(102, 212, 218, 255)
};

auto Number(std::size_t number) -> std::string
{
    auto value { std::to_string(number) };
    for (auto pos { value.size() }; pos > 3; pos -= 3)
        value.insert(pos - 3, ",");
    return value;
}

/** @brief 演示数据只在内存中构造，不查询任何用户路径。 */
auto Sample() -> std::shared_ptr<recovery::ScanResult>
{
    auto scan { std::make_shared<recovery::ScanResult>() };
    scan->userProfilePath = LR"(C:\Users\Alex)";
    scan->oneDriveRoot = scan->userProfilePath / "OneDrive";
    constexpr int counts[] { 84, 326, 874, 0, 0 };
    constexpr const char* names[] { "Project brief.pdf", "Travel notes.docx", "Budget.xlsx", "Moodboard.png",
                                    "Presentation.pptx", "Receipts.pdf", "Sketches.png", "Meeting notes.txt" };
    for (int i {}; i < 5; ++i)
    {
        recovery::FolderBinding folder;
        folder.kind = static_cast<recovery::FolderKind>(i);
        folder.displayName = recovery::DescribeFolderKind(folder.kind);
        folder.localDefaultPath = scan->userProfilePath / folder.displayName;
        folder.sourcePath = scan->oneDriveRoot / folder.displayName;
        folder.sourceExists = folder.redirectedToOneDrive = i < 3;
        folder.currentPath = i < 3 ? folder.sourcePath : folder.localDefaultPath;
        if (i < 3) ++scan->redirectedFolderCount;
        scan->folders.push_back(folder);
        for (int j {}; j < counts[i]; ++j)
        {
            recovery::PlanItem item;
            item.folderName = folder.displayName;
            item.relativePath = i == 2 ? fs::path { std::format("IMG_{:04}.jpg", 1000 + j) }
                : j < 8 ? fs::path { names[j] } : fs::path { std::format("Archive/Notes-{:04}.pdf", j) };
            item.sourcePath = folder.sourcePath / item.relativePath;
            item.targetPath = folder.localDefaultPath / item.relativePath;
            item.bytes = (static_cast<std::uint64_t>((j * 1777 + 271) % (i == 2 ? 16423 : 5671)) + 16) * 1024;
            item.offline = j % 71 == 4;
            item.targetExists = j % 39 == 1;
            if (item.targetExists) item.action = recovery::PlannedAction::CompareExistingLocal;
            if (item.offline) ++scan->offlineFileCount;
            scan->totalSourceBytes += item.bytes;
            scan->items.push_back(std::move(item));
        }
    }
    return scan;
}

auto Hint(const fs::path& path) -> std::string
{
    return path.empty() ? "Not found" : common::PathToUtf8(path);
}

struct Apartment
{
    HRESULT result { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED) };
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};
} // namespace

RecoveryApp::RecoveryApp(bool demo, int page) : demo_ { demo }, page_ { page }
{
    if (demo_)
    {
        SetScan(Sample());
        env_.processRunning = env_.autoStartEnabled = env_.installed = true;
        env_.rootPath = scan_->oneDriveRoot;
        env_.executablePath = LR"(C:\Program Files\Microsoft OneDrive\OneDrive.exe)";
        Log("Demo loaded. All folders and files shown here are examples.");
    }
}

RecoveryApp::~RecoveryApp()
{
    Cancel();
    if (task_.valid()) task_.wait();
}

void RecoveryApp::Log(const std::string& text)
{
    log_.push_back(common::FormatNowForDisplay() + "   " + text);
    if (log_.size() > 300) log_.erase(log_.begin());
}

void RecoveryApp::SetScan(std::shared_ptr<recovery::ScanResult> scan)
{
    scan_ = std::move(scan);
    folder_ = -1;
    filter_ = 0;
    query_.fill(0);
    counts_.assign(scan_->folders.size(), 0);
    conflicts_ = 0;
    for (const auto& item : scan_->items)
    {
        if (item.targetExists) ++conflicts_;
        for (std::size_t i {}; i < counts_.size(); ++i)
            if (item.folderName == scan_->folders[i].displayName) ++counts_[i];
    }
    Filter();
    for (const auto& warning : scan_->warnings) Log(warning);
}

void RecoveryApp::Filter()
{
    rows_.clear();
    if (!scan_) return;
    const auto pattern { common::ToLowerCopy(common::ToWide(query_.data())) };
    for (std::size_t i {}; i < scan_->items.size(); ++i)
    {
        const auto& item { scan_->items[i] };
        if (folder_ >= 0 && scan_->folders[folder_].displayName != item.folderName) continue;
        if (filter_ == 1 && !item.targetExists) continue;
        if (filter_ == 2 && !item.offline && !item.placeholder) continue;
        if (!pattern.empty() && common::ToLowerCopy(item.relativePath.wstring()).find(pattern) == std::wstring::npos)
            continue;
        rows_.push_back(i);
    }
}

void RecoveryApp::Start(Job job)
{
    if (demo_ || Busy() || (!scan_ && job != Job::Scan)) return;
    if (job == Job::Copy && remove_ && std::string_view { phrase_.data() } != "DELETE") return;
    job_ = job;
    progress_ = {};
    cancel_.store(false);
    const recovery::ExecutionOptions copy { remove_ };
    const recovery::SystemRepairOptions repair { stop_, disable_, restore_ };
    remove_ = false;
    status_.clear();
    try
    {
        task_ = std::async(std::launch::async, [this, job, scan = scan_, copy, repair] {
            Apartment apartment;
            if (FAILED(apartment.result)) throw std::runtime_error("Unable to initialize Windows shell services.");
            Result result;
            if (job == Job::Export)
            {
                const auto path { common::GetLocalAppDataPath() / "FuckOneDrive" / "plans" /
                    ("plan-" + common::FormatNowForFilename() + ".json") };
                std::string error;
                if (!recovery::ExportScanToJson(*scan, path, error)) throw std::runtime_error(error);
                result.outcome = "Plan exported. See Activity for the file path.";
                result.messages.push_back(Hint(path));
                return result;
            }
            if (job == Job::Copy)
            {
                const auto summary { recovery::ExecutePlan(*scan, copy, cancel_, [this](const auto& value) {
                    std::lock_guard lock { mutex_ };
                    progress_ = value;
                }) };
                result.failed = summary.failedCount != 0 || summary.cancelled;
                result.outcome = std::format("{}   {} copied   /   {} renamed   /   {} matched   /   {} failed",
                    summary.cancelled ? "Stopped." : "Finished.", summary.copiedCount, summary.renamedCount,
                    summary.skippedCount, summary.failedCount);
                result.messages.push_back("Manifest: " + Hint(summary.manifestPath));
                result.messages.push_back("Log: " + Hint(summary.logPath));
                result.messages.push_back(std::format("Sources deleted: {}", summary.deletedSourceCount));
                for (const auto& item : summary.itemResults)
                    if (item.disposition == recovery::ExecutionDisposition::Failed && result.messages.size() < 80)
                        result.messages.push_back(Hint(item.plan.sourcePath) + "  ·  " + item.message);
                return result;
            }
            if (job == Job::Repair)
            {
                const auto summary { recovery::RepairSystemState(*scan, repair) };
                result.messages = summary.notes;
                result.messages.push_back("Audit: " + Hint(summary.auditPath));
                result.failed = (summary.attemptedShutdown && !summary.shutdownSucceeded) ||
                    (summary.attemptedDisableAutoStart && !summary.autoStartDisabled) ||
                    (repair.restoreKnownFolders && summary.folderResults.size() < scan->redirectedFolderCount);
                for (const auto& folder : summary.folderResults)
                {
                    result.messages.push_back(folder.displayName + "  ·  " + folder.message);
                    if (!folder.verified) result.failed = true;
                }
                if (summary.explorerRestartRecommended) result.messages.push_back("Some apps may need a sign-out to refresh.");
                result.outcome = result.failed ? "Some changes need attention. Check Activity." : "Settings updated. Review the refreshed scan.";
            }
            result.environment = recovery::DetectOneDriveEnvironment();
            result.scan = std::make_shared<recovery::ScanResult>(recovery::BuildScanResult(&cancel_));
            if (job == Job::Scan)
                result.outcome = std::format("Scan complete. {} files in the plan.", Number(result.scan->items.size()));
            return result;
        });
    }
    catch (const std::exception& e)
    {
        error_ = true;
        status_ = e.what();
        Log(status_);
    }
}

void RecoveryApp::Poll()
{
    if (!Busy() || task_.wait_for(std::chrono::seconds { 0 }) != std::future_status::ready) return;
    try
    {
        auto result { task_.get() };
        if (job_ == Job::Scan && cancel_.load())
        {
            Log("Scan cancelled. Previous results were kept.");
            return;
        }
        error_ = result.failed;
        status_ = result.outcome;
        Log(status_);
        for (const auto& message : result.messages) Log(message);
        if (result.scan)
        {
            env_ = std::move(result.environment);
            SetScan(std::move(result.scan));
            if (job_ == Job::Scan) status_.clear();
            stop_ = false;
            disable_ = false;
        }
        if (job_ == Job::Copy || job_ == Job::Repair) page_ = 3;
        if (job_ == Job::Copy)
        {
            // 复制后目标文件已改变，下一次操作需要重新扫描。
            scan_.reset();
            rows_.clear();
        }
    }
    catch (const std::exception& e)
    {
        if (job_ == Job::Copy || job_ == Job::Repair) scan_.reset();
        error_ = true;
        status_ = "Operation failed. Check Activity before retrying.";
        Log(e.what());
        page_ = 3;
    }
}


void RecoveryApp::Render()
{
    Poll();
    const auto size { ImGui::GetIO().DisplaySize };
    width_ = size.x / scale;
    height_ = size.y / scale;
    origin = {};
    left_ = width_ >= 1050 ? 220.f : 190.f;
    span_ = width_ - left_ - 68;
    ImGui::SetNextWindowPos({ 0, 0 });
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##Recovery", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
    Sidebar();
    left_ += 34;
    Text(left_, 28, Pages[page_], White, 30, true);
    if (Busy())
        Working();
    else
    {
        if (page_ < 3 && scan_ && Button("Scan again", width_ - 166, 25, 132, "\uE72C", false, !demo_))
            Start(Job::Scan);
        if (!scan_ && page_ < 3)
            Overview();
        else if (page_ == 0) Overview();
        else if (page_ == 1) Files();
        else if (page_ == 2) Settings();
        else Activity();
    }
    Confirmation();
    ImGui::End();
}

void RecoveryApp::Sidebar()
{
    Box(0, 0, left_, height_, Side, 0);
    Line(left_ - 1, 0, left_ - 1, height_);
    Logo(20, 25);
    Text(66, 25, "Fuck OneDrive", White, 19, true);
    Text(67, 49, "Folder recovery", Soft, 13);
    Line(20, 87, left_ - 20, 87);
    Text(24, 113, "WORKSPACE", Muted, 12, true);
    for (int i {}; i < 4; ++i)
    {
        const auto y { 139 + 49.f * i };
        ImGui::PushID(i);
        const bool enabled { !Busy() && (i == 0 || i == 3 || scan_ != nullptr) };
        if (Hit("##page", 12, y, left_ - 24, 43, enabled)) page_ = i;
        const auto active { page_ == i };
        const auto color { active ? Mint : enabled ? Soft : Muted };
        if (active || (enabled && ImGui::IsItemHovered()))
            Box(12, y, left_ - 24, 43, active ? IM_COL32(28, 56, 54, 255) : Hover, 8);
        Icon(26, y + 12, NavIcons[i], color, 19);
        Text(57, y + 12, Pages[i], active ? Mint : enabled ? White : Muted, 16, active);
        ImGui::PopID();
    }
    if (scan_ && page_ != 3 && !scan_->warnings.empty()) Dot(left_ - 31, 308, 4, Amber);
    if (scan_)
    {
        const auto y { height_ - 248 };
        Text(24, y, "ONEDRIVE", Muted, 12, true);
        Dot(30, y + 40, 4, env_.processRunning ? Mint : Muted);
        Text(45, y + 31, env_.processRunning ? "Running" : "Not running", Soft, 15);
        Dot(30, y + 70, 4, env_.autoStartEnabled ? Amber : Muted);
        Text(45, y + 61, env_.autoStartEnabled ? "Starts at sign-in" : "Auto-start off", Soft, 15);
    }
    Line(20, height_ - 149, left_ - 20, height_ - 149);
    if (Hit("##star", 14, height_ - 138, left_ - 28, 37, !Busy()))
        ShellExecuteW(nullptr, L"open", L"https://github.com/SupersetFish/Fuck-OneDrive", nullptr, nullptr, SW_SHOWNORMAL);
    if (ImGui::IsItemHovered()) Box(14, height_ - 138, left_ - 28, 37, Hover, 7);
    Icon(25, height_ - 129, "\uE734", Amber, 18);
    Text(53, height_ - 129, "Star on GitHub", Soft, 15, true);
    Icon(left_ - 43, height_ - 126, "\uE8A7", Muted, 14);
    if (Hit("##audit", 14, height_ - 93, left_ - 28, 37, !demo_ && !Busy()))
    {
        try
        {
            const auto path { common::GetLocalAppDataPath() / "FuckOneDrive" };
            fs::create_directories(path);
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_NORMAL)) <= 32)
                throw std::runtime_error("Could not open the audit folder.");
        }
        catch (const std::exception& e) { Log(e.what()); page_ = 3; }
    }
    if (ImGui::IsItemHovered()) Box(14, height_ - 93, left_ - 28, 37, Hover, 7);
    Icon(25, height_ - 83, "\uE8B7", Soft, 17);
    Text(53, height_ - 84, "Audit folder", Soft, 15, true);
    Icon(left_ - 43, height_ - 81, "\uE8A7", Muted, 14);
    Text(24, height_ - 37, "v" APP_VERSION, Muted, 14);
    if (demo_) Tag(left_ - 112, height_ - 42, "Demo", Amber);
    else Text(left_ - 114, height_ - 37, "Windows x64", Muted, 14);
}

void RecoveryApp::Overview()
{
    const float x { left_ }, w { span_ }, y { 87 };
    const auto h { std::clamp(height_ * 0.247f, 164.f, 201.f) };
    const auto redirected { scan_ && scan_->redirectedFolderCount };
    const auto files { scan_ && !scan_->items.empty() };
    Box(x, y, w, h, IM_COL32(20, 42, 43, 255), 14, IM_COL32(40, 79, 77, 255));
    const auto compact { w < 740 };
    const auto pad { compact ? 22.f : 28.f };
    if (!compact) Illustration(x, y, w, h);
    const auto content { w - (compact ? 44.f : 284.f) };
    const auto title { !scan_ ? "Where are your folders?" : redirected ?
        std::format("{} folder{} redirected", scan_->redirectedFolderCount, scan_->redirectedFolderCount == 1 ? "" : "s")
        : scan_->folders.empty() ? "Folder paths unavailable" : "No redirection detected" };
    const auto description { !scan_ ? "Check five Windows folders and preview files before copying." :
        files ? std::format("{} files  ·  {} in your recovery plan", Number(scan_->items.size()), common::FormatBytes(scan_->totalSourceBytes))
              : "No files found to copy from OneDrive." };
    Dot(x + pad + 4, y + 26, 4, Mint);
    Text(x + pad + 17, y + 18, !scan_ ? "READ-ONLY SCAN" : "SCAN COMPLETE", Mint, 13, true);
    Text(x + pad, y + h * 0.24f, title, White, 31, true, content);
    Text(x + pad, y + h * 0.47f, description, IM_COL32(182, 206, 207, 255), 16, false, content);
    if (!scan_)
    {
        if (Button("Scan folders", x + pad, y + h - 61, 154, "\uE721", true)) Start(Job::Scan);
    }
    else
    {
        if (Button("Preview files", x + pad, y + h - 61, 151, "\uE8B7", true, files))
        {
            query_.fill(0); folder_ = -1; filter_ = 0; Filter(); page_ = 1;
        }
        if (Button("Review settings", x + pad + 164, y + h - 61, 153)) page_ = 2;
    }

    const float titleY { y + h + 25 }, tableY { titleY + 39 };
    const float rowH { std::min(72.f, (height_ - tableY - 109) / 5) };
    Text(x, titleY, "Known folders", White, 21, true);
    if (scan_ && !scan_->warnings.empty())
    {
        if (Hit("##warnings", x + w - 188, titleY - 3, 188, 30)) page_ = 3;
        Text(x + w - 183, titleY + 3, "View scan warnings  →", Amber, 15, true);
    }
    else if (scan_) Text(x + w - 134, titleY + 4, "Select a folder  →", Muted, 14);
    const auto cols { x + w * 0.246f };
    const auto fileX { x + w * 0.673f };
    const auto stateX { x + w - 145 };
    Box(x, tableY, w, 42 + 5 * rowH, Card, 11, Border);
    Text(x + 20, tableY + 13, "FOLDER", Muted, 13, true);
    Text(cols, tableY + 13, "CURRENT LOCATION", Muted, 13, true);
    Text(fileX, tableY + 13, "FILES", Muted, 13, true);
    Text(stateX, tableY + 13, "STATUS", Muted, 13, true);
    for (int idx {}; idx < 5; ++idx)
    {
        const auto top { tableY + 42 + rowH * idx };
        const auto mid { top + rowH * 0.5f };
        const auto kind { static_cast<recovery::FolderKind>(idx) };
        const recovery::FolderBinding* f {};
        int row { -1 };
        if (scan_)
            for (std::size_t k {}; k < scan_->folders.size(); ++k)
                if (scan_->folders[k].kind == kind) { f = &scan_->folders[k]; row = static_cast<int>(k); }
        ImGui::PushID(idx + 10);
        if (Hit("##folder", x + 2, top, w - 4, rowH - 1, f != nullptr && !Busy()))
        {
            folder_ = row; filter_ = 0; query_.fill(0); Filter(); page_ = 1;
        }
        if (f && ImGui::IsItemHovered()) Box(x + 2, top + 1, w - 4, rowH - 2, Hover, 7);
        ImGui::PopID();
        Line(x + 1, top, x + w - 1, top);
        const auto tint { FolderColors[idx] };
        Box(x + 17, mid - 17, 34, 34, (tint & 0xffffffU) | 0x1b000000U, 8);
        Icon(x + 24, mid - 10, FolderIcons[idx], tint, 20);
        Text(x + 63, mid - 10, recovery::DescribeFolderKind(kind), White, 16, true);
        Text(cols, mid - 9, f ? Hint(f->currentPath) : "—", Soft, 15, false, fileX - cols - 16);
        Text(fileX, mid - 9, f ? Number(counts_[row]) : "—", White, 15);
        if (f)
        {
            const auto local { common::PathStartsWith(f->currentPath, f->localDefaultPath)
                            && common::PathStartsWith(f->localDefaultPath, f->currentPath) };
            if (f->redirectedToOneDrive) Tag(stateX, mid - 13, "Redirected", Amber);
            else Tag(stateX, mid - 13, local ? "Local" : "Custom", local ? Mint : Soft);
        }
        else Text(stateX, mid - 9, scan_ ? "Unavailable" : "Not scanned", Muted, 15);
    }

    Icon(x + 2, height_ - 41, "\uEA18", Mint, 18);
    Text(x + 30, height_ - 42, "Copy first     /     SHA-256 verification     /     No overwrites", Soft, 15);
}


void RecoveryApp::Files()
{
    const float x { left_ }, w { span_ };
    Text(x, 69, std::format("{} files   /   {}   /   {} existing names   /   {} cloud-backed",
        Number(scan_->items.size()), common::FormatBytes(scan_->totalSourceBytes), conflicts_, scan_->offlineFileCount), Soft, 16);
    const auto searchW { w - 356 };
    At(x, 108);
    ImGui::SetNextItemWidth(searchW * scale);
    bool changed { ImGui::InputTextWithHint("##find", "Search filenames or paths", query_.data(), query_.size()) };
    At(x + searchW + 12, 108);
    ImGui::SetNextItemWidth(156 * scale);
    if (ImGui::BeginCombo("##folder", folder_ < 0 ? "All folders" : scan_->folders[folder_].displayName.c_str()))
    {
        if (ImGui::Selectable("All folders", folder_ < 0)) { folder_ = -1; changed = true; }
        for (int i {}; i < static_cast<int>(scan_->folders.size()); ++i)
            if (ImGui::Selectable(scan_->folders[i].displayName.c_str(), folder_ == i)) { folder_ = i; changed = true; }
        ImGui::EndCombo();
    }
    At(x + searchW + 180, 108);
    ImGui::SetNextItemWidth(176 * scale);
    changed |= ImGui::Combo("##filter", &filter_, "All files\0Existing names\0Cloud-backed\0");
    if (changed) Filter();

    const float nameX { x + 18 }, sizeX { x + w - 265 }, typeX { x + w - 158 };
    const float folderX { x + std::min(w * 0.41f, w - 384) };
    Box(x, 161, w, height_ - 288, Card, 10, Border);
    Text(nameX, 175, "NAME", Muted, 13, true);
    Text(folderX, 175, "FOLDER", Muted, 13, true);
    Text(sizeX, 175, "SIZE", Muted, 13, true);
    Text(typeX, 175, "ACTION", Muted, 13, true);
    Line(x, 202, x + w, 202);
    At(x + 2, 204);
    ImGui::BeginChild("files", { (w - 4) * scale, (height_ - 337) * scale });
    if (changed) ImGui::SetScrollY(0);
    if (rows_.empty()) Text(x + 20, 228, "No files match this view.", Soft);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(rows_.size()), 44 * scale);
    while (clipper.Step())
    {
        for (auto row { clipper.DisplayStart }; row < clipper.DisplayEnd; ++row)
        {
            const auto& item { scan_->items[rows_[row]] };
            const auto sy { ImGui::GetCursorScreenPos().y / scale };
            ImGui::Dummy({ (w - 25) * scale, 44 * scale - ImGui::GetStyle().ItemSpacing.y });
            const auto cloud { item.offline || item.placeholder };
            if (ImGui::IsItemHovered())
            {
                Box(x + 2, sy, w - 15, 43, Hover, 4);
                ImGui::SetTooltip("From: %s\nTo: %s\n%s", Hint(item.sourcePath).c_str(), Hint(item.targetPath).c_str(),
                    item.targetExists ? "Different contents will get a new name." : "Verify after copying.");
            }
            Icon(nameX, sy + 13, cloud ? "\uE753" : "\uE8A5", cloud ? Amber : Soft, 17);
            Text(nameX + 26, sy + 12, Hint(item.relativePath), White, 15, false, folderX - nameX - 40);
            Text(folderX, sy + 12, item.folderName, Soft, 15);
            Text(sizeX, sy + 12, common::FormatBytes(item.bytes), Soft, 15);
            Text(typeX, sy + 12, item.targetExists ? "Compare hashes" : cloud ? "Download & copy" : "Copy & verify",
                 item.targetExists || cloud ? Amber : Mint, 15);
            Line(x + 16, sy + 43, x + w - 18, sy + 43);
        }
    }
    ImGui::EndChild();
    Text(x, height_ - 110, std::format("Showing {} of {}. Filters only change the preview. Recovery covers the full plan.",
        Number(rows_.size()), Number(scan_->items.size())), Soft, 15);
    if (Button("Export plan", x, height_ - 72, 145, "\uE74E", false, !demo_))
        Start(Job::Export);
    if (Button("Review recovery", x + w - 188, height_ - 72, 188, "\uE72A", true, !scan_->items.empty()))
    {
        modal_ = 1;
        remove_ = false;
        phrase_.fill(0);
        ImGui::OpenPopup("##confirm");
    }
    if (!status_.empty()) Text(x + 159, height_ - 62, status_, error_ ? Red : Soft, 14, false, w - 360);
}

void RecoveryApp::Settings()
{
    const float x { left_ }, w { span_ };
    Text(x, 73, "Choose which settings to change for this Windows account.", Soft, 16);
    Box(x, 115, w, 124, Card, 10, Border);
    Text(x + 20, 132, "OneDrive", White, 18, true);
    Tag(x + w - 136, 130, env_.processRunning ? "Running" : "Stopped", env_.processRunning ? Mint : Soft);
    Text(x + 20, 170, "Sync folder", Muted, 15);
    Text(x + 151, 170, Hint(env_.rootPath), White, 15, false, w - 179);
    Text(x + 20, 201, "Application", Muted, 15);
    Text(x + 151, 201, Hint(env_.executablePath), White, 15, false, w - 179);
    Box(x, 259, w, 253, Card, 10, Border);
    const auto option { [&](float top, const char* label, const std::string& help, bool& value, bool enabled) {
        if (!enabled) value = false;
        At(x + 18, top + 9);
        ImGui::BeginDisabled(!enabled);
        ImGui::Checkbox(label, &value);
        ImGui::EndDisabled();
        Text(x + 60, top + 46, help, Soft, 15, false, w - 76);
    } };
    option(262, "Stop OneDrive", "Pause sync by requesting a shutdown. Online-only files need OneDrive running.", stop_, env_.processRunning);
    Line(x + 20, 342, x + w - 20, 342);
    option(345, "Disable auto-start", "Remove OneDrive from this account's sign-in programs.", disable_, env_.autoStartEnabled);
    Line(x + 20, 425, x + w - 20, 425);
    option(428, "Restore redirected folders", std::format("Reset {} redirected paths to their Windows defaults. Files stay in place.",
        scan_->redirectedFolderCount), restore_, scan_->redirectedFolderCount != 0);
    Text(x, 536, "Copy files first. Changing a folder location does not move its contents.", Amber, 15, true);
    if (Button("Review changes", x + w - 181, height_ - 74, 181, "\uE72A", true, stop_ || disable_ || restore_))
    {
        modal_ = 2;
        ImGui::OpenPopup("##confirm");
    }
}

void RecoveryApp::Activity()
{
    const float x { left_ }, w { span_ };
    Text(x, 75, status_.empty() ? "This session’s operations and warnings." : status_, error_ ? Amber : Soft, 16, false, w);
    Box(x, 117, w, height_ - 157, Card, 10, Border);
    if (log_.empty()) Text(x + 23, 142, "No activity yet. Start a scan from Overview.", Soft);
    At(x + 18, 134);
    ImGui::BeginChild("log", { (w - 32) * scale, (height_ - 191) * scale });
    for (auto it { log_.rbegin() }; it != log_.rend(); ++it)
    {
        ImGui::TextWrapped("%s", it->c_str());
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
    }
    ImGui::EndChild();
}

void RecoveryApp::Working()
{
    const float x { left_ }, w { span_ };
    recovery::ProgressSnapshot p;
    {
        std::lock_guard lock { mutex_ };
        p = progress_;
    }
    Box(x, 102, w, 237, Card, 10, Border);
    const auto label { job_ == Job::Scan ? "Scanning folders" : job_ == Job::Export ? "Writing plan" :
                       job_ == Job::Repair ? "Updating Windows settings" : "Copying and verifying" };
    Text(x + 24, 126, cancel_.load() ? "Stopping after the current operation…" : label, White, 22, true);
    Box(x + 24, 181, w - 48, 7, Border, 4);
    if (p.totalItems > 0)
    {
        const auto fraction { static_cast<float>(p.processedItems) / static_cast<float>(p.totalItems) };
        Box(x + 24, 181, fraction * (w - 48), 7, Mint, 4);
        Text(x + 24, 211, std::format("{} / {} files  ·  {} / {}", p.processedItems, p.totalItems,
            common::FormatBytes(p.processedBytes), common::FormatBytes(p.totalBytes)), Mint);
        Text(x + 24, 240, p.currentPath, Soft, 15, false, w - 48);
    }
    else Box(x + 24 + (w - 162) * (0.5f + 0.5f * static_cast<float>(std::sin(ImGui::GetTime() * 3))), 181, 114, 7, Mint, 4);
    if ((job_ == Job::Copy || job_ == Job::Scan) && Button("Cancel", x + 24, 277, 111, nullptr, false, !cancel_.load()))
        Cancel();
}

void RecoveryApp::Confirmation()
{
    if (!modal_) return;
    const auto copy { modal_ == 1 };
    ImGui::SetNextWindowPos(Point(width_ / 2, height_ / 2), ImGuiCond_Always, { .5f, .5f });
    ImGui::SetNextWindowSize({ 572 * scale, 0 });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 24 * scale, 23 * scale });
    if (ImGui::BeginPopupModal("##confirm", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::PushFont(bold, 23 * scale);
        ImGui::TextUnformatted(copy ? "Review file recovery" : "Review Windows changes");
        ImGui::PopFont();
        ImGui::Separator();
        if (demo_) ImGui::TextColored(ImColor(Amber), "Demo only. No changes can be applied.");
        if (copy)
        {
            ImGui::TextWrapped("Process all %s files (%s) under %s. Existing files are compared by SHA-256. Different files get a new name.",
                Number(scan_->items.size()).c_str(), common::FormatBytes(scan_->totalSourceBytes).c_str(),
                Hint(scan_->userProfilePath).c_str());
            if (scan_->offlineFileCount)
                ImGui::TextWrapped("%zu files may need to download from OneDrive. Keep it running until the copy finishes.",
                                   scan_->offlineFileCount);
            ImGui::Spacing();
            ImGui::Checkbox("Delete source files after verification", &remove_);
            if (remove_)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(ImColor(Red)));
                ImGui::TextWrapped("This can also delete synced copies from the cloud and other devices, including files already matched locally.");
                ImGui::PopStyleColor();
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##delete", "Type DELETE to confirm", phrase_.data(), phrase_.size());
            }
            else ImGui::TextColored(ImColor(Mint), "Original files will be kept.");
        }
        else
        {
            if (stop_) ImGui::BulletText("Request that OneDrive shut down.");
            if (disable_) ImGui::BulletText("Disable OneDrive at sign-in for this account.");
            if (restore_)
            {
                ImGui::TextUnformatted("Restore these paths without moving files:");
                for (const auto& folder : scan_->folders)
                    if (folder.redirectedToOneDrive)
                        ImGui::TextWrapped("%s  →  %s", folder.displayName.c_str(), Hint(folder.localDefaultPath).c_str());
            }
            ImGui::TextWrapped("Windows may need a sign-out. OneDrive backup can redirect folders again.");
        }
        ImGui::Spacing();
        if (ImGui::Button("Back", { 104 * scale, 40 * scale }) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            modal_ = 0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(demo_ || (copy && remove_ && std::string_view { phrase_.data() } != "DELETE"));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(ImColor(copy && remove_ ? Red : Mint)));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(ImColor(copy && remove_ ? Red : Mint)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(ImColor(Ink)));
        if (ImGui::Button(copy ? (remove_ ? "Copy and delete originals" : "Copy and verify") : "Apply changes",
                          { 250 * scale, 40 * scale }) && modal_)
        {
            Start(copy ? Job::Copy : Job::Repair);
            modal_ = 0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
