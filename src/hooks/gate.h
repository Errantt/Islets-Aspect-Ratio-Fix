#pragma once
#include "core/pe_image.h"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Decides when hooking is safe. An unpacked exe's code is final at load. A packed
// one (SteamStub etc.) decrypts .text after we load, while its name table is
// already readable, so we wait for decrypted built-in registration code AND for
// every target's first bytes to stop changing.
namespace gate {
using Bytes = std::array<uint8_t, 16>;
bool safeToHook(std::string_view packer, bool builtinsResolved, bool targetsStable);
// Keep retrying name lookups? Only while a packed exe may still be decrypting.
inline bool retryLookups(std::string_view packer) { return packer != "none"; }
// First 16 bytes of each target, read fault-safely; empty if any target is unreadable.
std::vector<Bytes> snapshot(const PeImage& img, std::span<const uint64_t> vas);
}  // namespace gate
