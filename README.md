<div align="center">

# Fuck OneDrive

**Bring your Desktop, Documents and Pictures back to your PC.**

[![Windows x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-2378ce?style=flat-square)](#quick-start) [![Build](https://github.com/SupersetFish/Fuck-OneDrive/actions/workflows/windows.yml/badge.svg)](https://github.com/SupersetFish/Fuck-OneDrive/actions/workflows/windows.yml) [![Release](https://img.shields.io/github/v/release/SupersetFish/Fuck-OneDrive?style=flat-square&color=16886e)](https://github.com/SupersetFish/Fuck-OneDrive/releases/latest) [![License](https://img.shields.io/badge/license-MIT-64748b?style=flat-square)](LICENSE)

**[↓ Download for Windows](https://github.com/SupersetFish/Fuck-OneDrive/releases/latest)**　·　[Quick start](#quick-start)　·　[Verify the build](#verify-the-build)　·　[★ Star on GitHub](https://github.com/SupersetFish/Fuck-OneDrive)

![The recovery overview showing three redirected folders, two local folders and a plan for 1,284 example files](docs/overview.png)

*Captured from the v0.2.0 Windows app in read-only demo mode. All paths and counts are sample data.*

</div>

I picked a place for my files. Microsoft had a second opinion.

Fuck OneDrive shows where Windows actually sends your files, previews what can be copied back and restores redirected folder locations for your account. It leaves OneDrive installed. You can copy files without changing a single Windows setting.

**Did this get your Desktop back?** A [star on GitHub](https://github.com/SupersetFish/Fuck-OneDrive) helps the next person find the tool when their Documents folder goes missing.

## Quick start

1. Download the **Windows x64 ZIP** from [Releases](https://github.com/SupersetFish/Fuck-OneDrive/releases/latest), verify it and extract it. Run `fuck_onedrive.exe` as your normal Windows user.
2. Click **Scan folders**. Review Desktop, Documents, Pictures, Music and Videos. The scan makes no changes to your files or folder locations.
3. Open **File preview**. Check the total size and available local space. Hover over a row to see both paths. Use **Export plan** for a local JSON copy.
4. Choose **Review recovery** and leave deletion off. Click **Copy and verify**. Check **Activity** for failures and open several local copies before changing any settings.
5. Scan again. In **Windows settings**, select only the changes you want, review the list and confirm. Sign out and back in if Explorer still shows an old path.

> [!WARNING]
> **Keep the originals until you have an independent backup.** The optional deletion mode can remove synced files from OneDrive and other devices, including files that already matched locally. It requires the word `DELETE`. [Microsoft explains how synced deletions work](https://support.microsoft.com/en-us/onedrive/save-disk-space-with-onedrive-files-on-demand-for-windows).

## See the plan before you copy

![File preview with search, folder and availability filters, file sizes, and proposed actions](docs/files.png)

| What the preview shows | What happens during recovery |
| --- | --- |
| Copy & verify | Copies the file to its local Windows folder and compares SHA-256 digests. |
| Compare hashes | An identical copy stays in place. Different contents get a new name such as `Report (Recovered …).pdf`. |
| Download & copy | OneDrive may need to download the contents first. Keep it running and online. |

Filters only change what you see. **Recovery processes the full scan**, including rows hidden by search. Cancel stops between files. Copies already made stay on disk. A new scan is required after recovery.

## What changes on your PC?

| Control | Scope |
| --- | --- |
| Stop OneDrive | Requests a shutdown of the sync client. |
| Disable auto-start | Removes the OneDrive entry from the current user's Run key. |
| Restore redirected folders | Updates the selected account's redirected known folders and shell registry entries. It leaves unrelated custom folder locations alone. |
| Audit folder | Opens `%LOCALAPPDATA%\FuckOneDrive` with exported plans, system change records, recovery manifests and logs. |

Changing a folder location **does not move its files**. If OneDrive keeps restoring a redirect, review [Manage backup in OneDrive](https://support.microsoft.com/en-us/onedrive/back-up-your-folders-with-onedrive). Work or school policies can enforce folder backup.

The app looks for the current account's OneDrive, OneDriveConsumer and OneDriveCommercial environment paths. It checks one source per folder and skips links and junctions. It cannot recover deleted cloud data or guarantee access to online-only files. Audit files may contain private paths and names. Redact them before sharing.

## Verify the build

Compare the ZIP digest with the companion `.sha256` file. For v0.2.0 and later, use [GitHub CLI](https://cli.github.com/) to verify the GitHub Actions provenance of both files.

```powershell
$release = "Fuck-OneDrive-v0.2.0-windows-x64"
$repo = "SupersetFish/Fuck-OneDrive"
$workflow = "$repo/.github/workflows/windows.yml"
$checks = @("--repo", $repo, "--signer-workflow", $workflow,
            "--source-ref", "refs/tags/v0.2.0", "--deny-self-hosted-runners")

Get-FileHash ".\$release.zip" -Algorithm SHA256
gh attestation verify ".\$release.zip" @checks
Expand-Archive ".\$release.zip" -DestinationPath .\verified
gh attestation verify ".\verified\$release\fuck_onedrive.exe" @checks
```

A build attestation identifies the build workflow and source commit. The executable does not carry a Windows Authenticode signature.

<details>
<summary><strong>Try the read-only demo and reproduce the screenshots</strong></summary>

From the extracted folder, run `.\fuck_onedrive.exe --demo`. Demo mode uses a fixed in-memory dataset. It cannot scan your profile, export your files, run recovery or apply Windows changes.

The following commands save PNGs from the app's own OpenGL framebuffer in the working directory. Choose a folder without existing files named `overview.png` or `files.png`.

```powershell
.\fuck_onedrive.exe --snapshot
.\fuck_onedrive.exe --snapshot-files
```

</details>

<details>
<summary><strong>Build, test and package from source</strong></summary>

Use Windows x64, Visual Studio with the Desktop development with C++ workload, CMake 3.25+, Git and PowerShell 7. The app needs OpenGL 3.0. CMake fetches pinned revisions of Dear ImGui, GLFW and nlohmann/json.

```powershell
cmake -S . -B build/local -A x64 -DBUILD_TESTING=ON
cmake --build build/local --config Release --parallel
ctest --test-dir build/local -C Release --output-on-failure
.\tools\package.ps1 -BuildDirectory build/local
```

The executable is in `build/local/Release`. The ZIP and SHA-256 file go into `dist`. The [audit notes](AUDIT.md) describe the sandbox tests and the limits of verification.

</details>

## Project credits

[SupersetFish](https://github.com/SupersetFish) created the project, set the recovery requirements and manages releases.

| Release | AI assistant | Contribution |
| --- | --- | --- |
| [v0.1.0](https://github.com/SupersetFish/Fuck-OneDrive/releases/tag/v0.1.0) | GPT-5.4 Think | Built the original Windows app, including folder inspection, recovery planning and SHA-256 verification. |
| [v0.1.0](https://github.com/SupersetFish/Fuck-OneDrive/blob/v0.1.0/AUDIT.md) | GPT-5.5 Think | Audited the original implementation, including file hashing and Windows folder handling. |
| [v0.2.0](https://github.com/SupersetFish/Fuck-OneDrive/releases/tag/v0.2.0) | [GPT-6.3 Astra](https://github.com/codex) | Redesigned the interface, moved long operations off the UI thread and added recovery safeguards, sandbox tests and automated Windows builds. |

## License

[MIT](LICENSE) · Independent project by [SupersetFish](https://github.com/SupersetFish). No affiliation with Microsoft.
