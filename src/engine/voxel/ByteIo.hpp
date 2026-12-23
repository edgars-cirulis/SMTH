#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Engine::Voxel {
inline void putBytes(std::string& out, std::uint64_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.push_back(static_cast<char>((value >> (8 * i)) & 0xffu));
}

inline std::uint64_t takeBytes(std::string_view in, std::size_t& at, int bytes)
{
    std::uint64_t value = 0;
    for (int i = 0; i < bytes; ++i)
        value |= static_cast<std::uint64_t>(static_cast<unsigned char>(in[at++])) << (8 * i);
    return value;
}

inline void putDouble(std::string& out, double value)
{
    putBytes(out, std::bit_cast<std::uint64_t>(value), 8);
}

inline void putFloat(std::string& out, float value)
{
    putBytes(out, std::bit_cast<std::uint32_t>(value), 4);
}

inline double takeDouble(std::string_view in, std::size_t& at)
{
    return std::bit_cast<double>(takeBytes(in, at, 8));
}

inline float takeFloat(std::string_view in, std::size_t& at)
{
    return std::bit_cast<float>(static_cast<std::uint32_t>(takeBytes(in, at, 4)));
}

constexpr std::array<std::uint32_t, 256> makeCrcTable()
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit)
            value = (value & 1u) ? (0xedb88320u ^ (value >> 1)) : (value >> 1);
        table[i] = value;
    }
    return table;
}

inline std::uint32_t crc32(std::string_view data)
{
    static constexpr std::array<std::uint32_t, 256> table = makeCrcTable();
    std::uint32_t crc = 0xffffffffu;
    for (const char byte : data)
        crc = table[(crc ^ static_cast<unsigned char>(byte)) & 0xffu] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}
}
