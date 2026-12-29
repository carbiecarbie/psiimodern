// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace psii {
using Bytes=std::vector<std::uint8_t>;
using Image=std::array<std::uint8_t,8192>;
// Host notifications only. Never stored in a console snapshot or cartridge.
enum class SlotEvent { NewGame, Reset, Load, Save, Clear, Initialize, Repair, Write, Return };
inline constexpr std::string_view first_us="fcd032ded2235171f51db316ad1b7688fbbdafe4";
inline constexpr std::string_view rev_a="0711080e968490a6b8c5fafbb9db3e62ba597231";

std::string sha256(std::span<const std::uint8_t> bytes);
std::string sha1(std::span<const std::uint8_t> bytes);

class Sha256 {
    std::array<std::uint32_t, 8> state;
    std::array<std::uint8_t, 64> buf{};
    std::uint64_t total{};
    std::size_t filled{};
    void compress(const std::uint8_t* blocks, std::size_t count);
public:
    Sha256();
    void update(const void* data, std::size_t size);
    std::string finish();
};

Image blank_save();
bool valid_slot(const Image& image,unsigned slot);
bool consistent(const Image& image);
bool repairable(const Image& image);

class Cartridge {
    friend class GameText;
    static Bytes read_file(const std::filesystem::path& path);
    static Bytes brazilian_data(const std::filesystem::path& path);
#ifdef PSII_REFERENCE_BOARD
    friend struct Original;
#endif
    Bytes bytes;
    std::string identity;
    Cartridge(Bytes data,std::string hash):bytes(std::move(data)),identity(std::move(hash)) {}
public:
    static Cartridge load(const std::filesystem::path& path);
    std::string_view id() const {return identity;}
    std::span<const std::uint8_t> raw() const { return bytes; }
    std::uint8_t byte(unsigned a) const { return bytes.at(a); }
    std::uint16_t word(unsigned a) const { return (byte(a)<<8)|byte(a+1); }
    std::uint32_t pointer(unsigned a) const { return (std::uint32_t(word(a))<<16)|word(a+2); }
};
} // namespace psii
