#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Murmur2
{
    inline constexpr std::uint32_t STRING_TOKEN_SEED = 0x31415926u;

    [[nodiscard]] inline std::uint32_t Hash(const char* data, std::size_t length, std::uint32_t seed = STRING_TOKEN_SEED) noexcept
    {
        if (!data)
            return 0;

        constexpr std::uint32_t m = 0x5BD1E995u;
        constexpr int r = 24;

        std::uint32_t hash = seed ^ static_cast<std::uint32_t>(length);
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(data);

        while (length >= 4)
        {
            std::uint32_t k = static_cast<std::uint32_t>(bytes[0]) |
                              (static_cast<std::uint32_t>(bytes[1]) << 8) |
                              (static_cast<std::uint32_t>(bytes[2]) << 16) |
                              (static_cast<std::uint32_t>(bytes[3]) << 24);

            k *= m;
            k ^= k >> r;
            k *= m;

            hash *= m;
            hash ^= k;

            bytes += 4;
            length -= 4;
        }

        switch (length)
        {
        case 3:
            hash ^= static_cast<std::uint32_t>(bytes[2]) << 16;
            [[fallthrough]];
        case 2:
            hash ^= static_cast<std::uint32_t>(bytes[1]) << 8;
            [[fallthrough]];
        case 1:
            hash ^= static_cast<std::uint32_t>(bytes[0]);
            hash *= m;
            break;
        default:
            break;
        }

        hash ^= hash >> 13;
        hash *= m;
        hash ^= hash >> 15;
        return hash;
    }

    [[nodiscard]] inline std::uint32_t Hash(const char* string, std::uint32_t seed = STRING_TOKEN_SEED) noexcept
    {
        return string ? Hash(string, std::strlen(string), seed) : 0;
    }
}

class CUtlStringToken
{
public:
    explicit CUtlStringToken(const char* keyName) noexcept : m_nHashCode(Murmur2::Hash(keyName)), m_pDebugName(keyName)
    {
    }

public:
    std::uint32_t m_nHashCode = 0;
    // Native event tokens use -1 for an unresolved field index.
    std::uint32_t m_nPad = 0xFFFFFFFFu;
    const char* m_pDebugName = nullptr;
};
