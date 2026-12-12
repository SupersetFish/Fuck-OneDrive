#include "sha256.h"

#include <Windows.h>
#include <bcrypt.h>

#include <array>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace {

class AlgorithmHandle {
  public:
    AlgorithmHandle() {
        const NTSTATUS status = BCryptOpenAlgorithmProvider(&handle_, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
        if (status < 0) {
            throw std::runtime_error("BCryptOpenAlgorithmProvider failed.");
        }
    }

    ~AlgorithmHandle() {
        if (handle_ != nullptr) {
            BCryptCloseAlgorithmProvider(handle_, 0);
        }
    }

    BCRYPT_ALG_HANDLE get() const {
        return handle_;
    }

  private:
    BCRYPT_ALG_HANDLE handle_ = nullptr;
};

class HashHandle {
  public:
    HashHandle(BCRYPT_ALG_HANDLE algorithm, ULONG size) : objectBuffer_(size) {
        const NTSTATUS status = BCryptCreateHash(algorithm, &handle_, objectBuffer_.data(), static_cast<ULONG>(objectBuffer_.size()), nullptr, 0, 0);
        if (status < 0) {
            throw std::runtime_error("BCryptCreateHash failed.");
        }
    }

    ~HashHandle() {
        if (handle_ != nullptr) {
            BCryptDestroyHash(handle_);
        }
    }

    BCRYPT_HASH_HANDLE get() const {
        return handle_;
    }

  private:
    BCRYPT_HASH_HANDLE handle_ = nullptr;
    std::vector<unsigned char> objectBuffer_;
};

ULONG GetAlgorithmUlongProperty(BCRYPT_ALG_HANDLE algorithm, const wchar_t* property) {
    ULONG value = 0;
    ULONG bytesWritten = 0;
    const NTSTATUS status = BCryptGetProperty(algorithm, property, reinterpret_cast<PUCHAR>(&value), sizeof(value), &bytesWritten, 0);
    if (status < 0 || bytesWritten != sizeof(value)) {
        throw std::runtime_error("BCryptGetProperty ULONG read failed.");
    }

    return value;
}

std::string BytesToHex(const std::vector<unsigned char>& bytes) {
    std::ostringstream builder;
    builder.setf(std::ios::hex, std::ios::basefield);
    builder.fill('0');

    for (unsigned char value : bytes) {
        builder.width(2);
        builder << static_cast<int>(value);
    }

    return builder.str();
}

}  // namespace

namespace recovery {

namespace {

/** @brief 持有文件句柄直到校验结束，拒绝并发写入、替换和删除。 */
class CheckedFile
{
  public:
    explicit CheckedFile(const std::filesystem::path& path, bool allowDelete = false)
        : handle_ { CreateFileW(path.c_str(), GENERIC_READ | (allowDelete ? DELETE : 0),
                               FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr) }
    {
        if (handle_ == INVALID_HANDLE_VALUE)
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Open for verification");
    }

    CheckedFile(const CheckedFile&) = delete;
    auto operator=(const CheckedFile&) -> CheckedFile& = delete;
    ~CheckedFile() { CloseHandle(handle_); }
    [[nodiscard]] auto Get() const noexcept -> HANDLE { return handle_; }

  private:
    HANDLE handle_;
};

/** @brief 一个工作线程共用算法提供程序，每个文件独立构造哈希。 */
[[nodiscard]] auto Digest(const CheckedFile& input) -> std::string
{
    static thread_local AlgorithmHandle algorithm;
    static thread_local const ULONG objectLength = GetAlgorithmUlongProperty(algorithm.get(), BCRYPT_OBJECT_LENGTH);
    static thread_local const ULONG hashLength = GetAlgorithmUlongProperty(algorithm.get(), BCRYPT_HASH_LENGTH);
    HashHandle hash { algorithm.get(), objectLength };
    std::array<unsigned char, 1 << 16> buffer;
    for (;;)
    {
        DWORD count {};
        if (!ReadFile(input.Get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Read for verification");
        if (!count)
            break;
        const NTSTATUS status = BCryptHashData(hash.get(), buffer.data(), count, 0);
        if (status < 0) {
            throw std::runtime_error("BCryptHashData failed.");
        }
    }

    std::vector<unsigned char> digest(hashLength, 0);
    const NTSTATUS finishStatus = BCryptFinishHash(hash.get(), digest.data(), hashLength, 0);
    if (finishStatus < 0) {
        throw std::runtime_error("BCryptFinishHash failed.");
    }

    return BytesToHex(digest);
}

}  // namespace

std::string ComputeFileSha256(const std::filesystem::path& path)
{
    return Digest(CheckedFile { path });
}

void RemoveVerifiedSource(const std::filesystem::path& source, const std::filesystem::path& target,
                          const std::string& expected)
{
    if (std::filesystem::equivalent(source, target))
        throw std::runtime_error("Source and destination identify the same file.");
    CheckedFile local { target };
    CheckedFile original { source, true };
    if (Digest(local) != expected || Digest(original) != expected)
        throw std::runtime_error("A file changed during verification. Source retained.");
    FILE_DISPOSITION_INFO disposition { TRUE };
    if (!SetFileInformationByHandle(original.Get(), FileDispositionInfo, &disposition, sizeof(disposition)))
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Keep source");
}

}  // namespace recovery
