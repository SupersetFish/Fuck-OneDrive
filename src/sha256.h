#pragma once

#include <filesystem>
#include <string>

namespace recovery {

std::string ComputeFileSha256(const std::filesystem::path& path);

/** @brief 独占写入和删除权限后，重新校验源与目标，仅删除已验证的同一个源文件。 */
void RemoveVerifiedSource(const std::filesystem::path& source, const std::filesystem::path& target,
                          const std::string& expected);

}  // namespace recovery
