#pragma once

#include <atomic>
#include <vector>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <string>

namespace M
{
    // Keep lookup caches independent of the CRT's per-thread static-init epoch.
    // Each resolver type owns a constant-initialized cache. Concurrent first
    // calls may repeat a read-only lookup; a null result remains retryable.
    template <typename Resolver>
    auto ResolveCached(Resolver resolver)
    {
        using Pointer = decltype(resolver());
        static constinit std::atomic<Pointer> cached{ nullptr };

        Pointer value = cached.load(std::memory_order_acquire);
        if (value)
            return value;

        value = resolver();
        if (value)
        {
            Pointer expected = nullptr;
            if (!cached.compare_exchange_strong(expected, value,
                std::memory_order_acq_rel, std::memory_order_acquire))
                value = expected;
        }

        return value;
    }

    // A Lootline signature (patterns.h) that no longer matches - a CS2 update - is looked for again once, more loosely:
    // its operands let go, then other registers (patternscan.cpp says how). Taken only when exactly one place fits.
    std::uint8_t* FindPattern(const char* moduleName, const std::string& byteSequence);
    // the signatures found again that way: "Name: found again (how) at module+0xRVA" / whether this one was
    std::vector<std::string> HealedSignatures();
    bool WasHealed(const std::string& builtInSequence);
    // Start-up: every signature (module, pattern) found at once on a few threads - the answers are kept, so the scans
    // after it (hooks, features, the signature check) are instant.
    void Prewarm(const std::vector<std::pair<const char*, const char*>>& signatures);
    // A function one of our hooks starts with a jump now (custom colours hook BuildModernSkin, which the skin changer
    // and the lineups scan for later): its signature can't match live memory any more, so the address found before
    // hooking is answered for that built-in signature from then on.
    void RememberHooked(const char* builtInSequence, std::uint8_t* address);
    std::uint8_t* scan(const char* moduleName, const char* pattern);
    std::uint8_t* scan_absolute(const char* moduleName, const char* pattern, int preOffset = 0, int postOffset = 0);

    template <typename T = std::uint8_t>
    T* GetAbsoluteAddress(T* relativeAddress, int preOffset = 0, int postOffset = 0)
    {
        if (!relativeAddress)
            return nullptr;

        relativeAddress += preOffset;
        relativeAddress += sizeof(std::int32_t) + *reinterpret_cast<std::int32_t*>(relativeAddress);
        relativeAddress += postOffset;
        return relativeAddress;
    }
}