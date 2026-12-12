#include "common.h"
#include "onedrive_recovery.h"
#include "sha256.h"

#include <Windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace
{
void Require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void Write(const fs::path& path, const std::string& data)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << data;
    file.close();
}

auto Read(const fs::path& path) -> std::string
{
    std::ifstream file(path, std::ios::binary);
    Require(file.good(), "Missing file");
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}

auto Run(const fs::path& root) -> void
{
    // 测试进程的环境变量只指向新建目录，不扫描真实桌面，也不执行系统修复。
    Require(SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str()) != FALSE, "Cannot isolate logs");
    const auto source { root / L"Cloud" };
    const auto local { root / L"Local" };
    const auto name { fs::path { L"示例" } / "notes.txt" };
    const auto input { source / name };
    const auto output { local / name };
    Write(input, "abc");
    recovery::FolderBinding binding;
    binding.localDefaultPath = local / "Desktop";
    binding.currentPath = root / "CustomDesktop";
    fs::create_directories(binding.currentPath);
    Require(!recovery::ResolveSource(binding, {source}) && binding.sourcePath.empty(), "Custom folder misclassified");
    fs::create_directories(source / "Desktop");
    Require(recovery::ResolveSource(binding, {source}) == source && !binding.redirectedToOneDrive &&
            binding.sourcePath == source / "Desktop", "Old mirror not detected");
    binding.currentPath = source / L"桌面";
    Require(recovery::ResolveSource(binding, {source}) == source && binding.redirectedToOneDrive &&
            binding.sourcePath == binding.currentPath, "Active localized folder not detected");
    const auto sha { recovery::ComputeFileSha256(input) };
    Require(sha == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA256 mismatch");
    Require(!common::PathStartsWith(root / "Cloud-old", source), "Prefix collision");
    Require(common::PathStartsWith(input, root / "cloud"), "Case insensitive prefix mismatch");

    recovery::ScanResult scan;
    recovery::PlanItem item;
    item.folderName = "Documents";
    item.sourcePath = input;
    item.targetPath = output;
    item.relativePath = name;
    item.bytes = 3;
    scan.items.push_back(item);
    scan.totalSourceBytes = 3;
    std::atomic_bool cancelled {};
    const auto execute { [&](bool remove) {
        return recovery::ExecutePlan(scan, { remove }, cancelled, [](const auto&) {});
    } };
    std::string error;
    Require(recovery::ExportScanToJson(scan, root / "plan.json", error), "Cannot export");
    Require(!fs::exists(output), "Preview wrote a target");
    scan.items[0].modified = fs::last_write_time(input) - std::chrono::seconds { 10 };
    Require(execute(true).failedCount == 1 && !fs::exists(output) && fs::exists(input), "Stale scan accepted");
    scan.items[0].modified.reset();
    const auto copy { execute(false) };
    Require(copy.copiedCount == 1 && copy.verifiedBytes == 3 && copy.failedCount == 0, "Copy failed");
    Require(Read(input) == "abc" && Read(output) == "abc", "Copy-first changed source");
    Require(Read(copy.manifestPath).find(sha) != std::string::npos, "Digest missing from manifest");
    Require(fs::exists(copy.logPath) && common::PathStartsWith(copy.logPath, root), "Log location");
    const auto same { execute(false) };
    Require(same.skippedCount == 1 && Read(input) == "abc", "Identical local copy");

    Write(output, "keep");
    const auto collision { execute(false) };
    Require(collision.renamedCount == 1 && Read(output) == "keep", "Overwrote local file");
    Require(Read(collision.itemResults.at(0).actualTargetPath) == "abc", "Renamed copy missing");

    bool refused {};
    try { recovery::RemoveVerifiedSource(input, output, sha); }
    catch (const std::exception&) { refused = true; }
    Require(refused && Read(input) == "abc", "Changed target accepted for deletion");
    Write(output, "abc");
    Write(input, "new");
    refused = false;
    try { recovery::RemoveVerifiedSource(input, output, sha); }
    catch (const std::exception&) { refused = true; }
    Require(refused && Read(input) == "new", "Changed source accepted for deletion");
    scan.items[0].targetPath = input;
    Require(execute(true).failedCount == 1 && fs::exists(input), "Same-path protection");
    const auto alias { local / "alias.txt" };
    fs::create_hard_link(input, alias);
    scan.items[0].targetPath = alias;
    Require(execute(true).failedCount == 1 && fs::exists(input), "Hard link protection");
    scan.items[0].targetPath = output;
    cancelled = true;
    Require(execute(true).cancelled && Read(output) == "abc" && Read(input) == "new", "Cancellation");
    cancelled = false;
    Write(output, "new");
    const auto verified { execute(true) };
    Require(verified.deletedSourceCount == 1 && !fs::exists(input) && Read(output) == "new", "Verified cleanup");
    Require(execute(false).failedCount == 1 && Read(output) == "new", "Missing source");
}
} // namespace

int main()
{
    try
    {
        const auto root { fs::current_path() / ("sandbox-" + common::FormatNowForFilename()) };
        Require(fs::create_directory(root), "Fresh sandbox required");
        Run(root);
        fs::remove_all(root);
        std::cout << "PASS: isolated copy, compare, conflict, SHA-256, changed-file protection, cancel and audit\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
