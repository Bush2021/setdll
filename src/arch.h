#ifndef SETDLL_SRC_ARCH_H_
#define SETDLL_SRC_ARCH_H_

#include <filesystem>
#include <optional>

enum class Arch { kX86, kX64, kArm64 };

#if defined(_M_ARM64)
inline constexpr Arch kOwnArch = Arch::kArm64;
#elif defined(_M_X64)
inline constexpr Arch kOwnArch = Arch::kX64;
#else
inline constexpr Arch kOwnArch = Arch::kX86;
#endif

const wchar_t* ArchName(Arch arch);

// Returns what `program` is built for, or `std::nullopt` when it isn't a
// Windows program setdll knows.
std::optional<Arch> ReadArch(const std::filesystem::path& program);

#endif  // SETDLL_SRC_ARCH_H_
