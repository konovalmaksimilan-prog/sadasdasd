#include "patternscan.h"

#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../offsets/offsets.h"
#include "../../../../patterns.h"
#include "../../../../../external/kiero/minhook/src/hde/hde64.h"

namespace
{
    // How often each byte value occurs in a module's code, counted once per module. A scan then jumps (memchr) from
    // one occurrence of the pattern's rarest byte to the next instead of comparing at every address - the same first
    // match, a lot faster (most signatures have a byte that's 50-500x rarer than 48 / 8B / 89).
    struct CodeStats
    {
        const std::uint8_t* begin = nullptr;
        const std::uint8_t* end = nullptr;
        std::array<std::uint32_t, 256> counts{};
    };

    std::mutex g_statsMutex;
    std::vector<CodeStats> g_stats;   // a handful of modules: client.dll, panorama.dll, ...

    // what each scan found (module + the signature used -> the address): the same signature is looked for by several
    // features and by the signature check - one scan each is enough (code doesn't move). Only hits are kept.
    std::mutex g_cacheMutex;
    std::unordered_map<std::string, std::uint8_t*> g_cache;

    // RememberHooked: built-in signature -> the function's address from before it was hooked
    std::mutex g_hookedMutex;
    std::vector<std::pair<std::string, std::uint8_t*>> g_hooked;

    // the counts for [begin, end), counted the first time (g_statsMutex held)
    const std::array<std::uint32_t, 256>& CountsLocked(const std::uint8_t* begin, const std::uint8_t* end)
    {
        for (const CodeStats& stats : g_stats)
            if (stats.begin == begin && stats.end == end)
                return stats.counts;

        CodeStats stats;
        stats.begin = begin;
        stats.end = end;

        for (const std::uint8_t* p = begin; p < end; ++p)
            ++stats.counts[*p];

        g_stats.push_back(stats);
        return g_stats.back().counts;
    }

    using PatternByte = std::pair<std::uint8_t, bool>;   // the byte, a wildcard

    std::vector<PatternByte> Parse(const std::string& text)
    {
        std::vector<PatternByte> sequence;
        std::stringstream stream(text);
        std::string token;

        while (stream >> token)
        {
            if (!token.empty() && token[0] == '?')
            {
                sequence.emplace_back(0, true);
                continue;
            }

            if (token.size() < 2 || !std::isxdigit(static_cast<unsigned char>(token[0])) || !std::isxdigit(static_cast<unsigned char>(token[1])))
                continue;

            sequence.emplace_back(static_cast<std::uint8_t>(std::strtoul(token.c_str(), nullptr, 16)), false);
        }

        return sequence;
    }

    // The matches of `sequence` in [begin, end), in address order, at most `limit`.
    std::vector<const std::uint8_t*> ScanAll(const std::uint8_t* begin, const std::uint8_t* end, const std::vector<PatternByte>& sequence, std::size_t limit)
    {
        std::vector<const std::uint8_t*> hits;
        const std::size_t length = sequence.size();

        if (length == 0 || static_cast<std::size_t>(end - begin) < length)
            return hits;

        // the anchor: the pattern's rarest fixed byte in this module's code
        std::size_t anchor = length;
        {
            std::lock_guard lock(g_statsMutex);
            const auto& counts = CountsLocked(begin, end);

            for (std::size_t i = 0; i < length; ++i)
            {
                if (!sequence[i].second && (anchor == length || counts[sequence[i].first] < counts[sequence[anchor].first]))
                    anchor = i;
            }
        }

        if (anchor == length)   // only wildcards: matches right away (what std::search did)
        {
            hits.push_back(begin);
            return hits;
        }

        const std::uint8_t anchorByte = sequence[anchor].first;
        const std::uint8_t* last = end - length;   // the last address a match can start at

        for (const std::uint8_t* start = begin; start <= last;)
        {
            const auto* hit = static_cast<const std::uint8_t*>(std::memchr(start + anchor, anchorByte, static_cast<std::size_t>(last - start) + 1));

            if (!hit)
                break;

            const std::uint8_t* candidate = hit - anchor;
            bool match = true;

            for (std::size_t i = 0; i < length; ++i)
            {
                if (!sequence[i].second && candidate[i] != sequence[i].first)
                {
                    match = false;
                    break;
                }
            }

            if (match)
            {
                hits.push_back(candidate);

                if (hits.size() >= limit)
                    break;
            }

            start = candidate + 1;
        }

        return hits;
    }

    // ── healing: a CS2 update broke a signature ──
    // The compiler moves things between builds: struct offsets, stack sizes, call targets, rip-relative addresses (an
    // operand's bytes), and which registers a function uses. A built-in signature that no longer matches is looked for
    // again with those parts let go - and only taken when exactly one place in the module fits (else the feature stays
    // off, as before: a wrong function would be worse than none).
    //   1. its operands' bytes as wildcards (displacements, immediates, branch targets) - every instruction keeps its length
    //   2. + the small ones (8-bit displacements and immediates)
    //   3. register-tolerant: the same instructions in the same order (opcode, operand size, memory or register form,
    //      rip-relative or not), any registers. Many signatures are read inside (a rip-relative address at match + 3, a
    //      call at + 17): for those every instruction must keep its length too. PLAIN ones are only called or hooked at
    //      their start, so for them the lengths may change (a push of rsi that became r14 is a byte longer).

    constexpr const char* PLAIN_SIGNATURES[] = {
        "AgentRadioText", "AgentRulesLevelInit", "AgentRulesLevelShutdown", "AgentVoiceStart", "GetFov", "KnifeInspect", "KnifeReflect",
        "LineupBuild", "SceneDrawArray", "SceneDrawArrayStatic", "ShouldDrawCrosshair", "SprayAction", "TradeUpCollectionRare",
        "TradeUpRecipeMatch", "ViewAspect", "ViewmodelSettings", "AddNametagEntity", "AgentPrecache", "AgentSetModel", "AnimGraphRebuild",
        "BuildModernSkin", "ChatPrint", "FindHudElement", "FindHudKeychainAddon", "GetLocalPawn", "GlowTypeChanged", "KnifeUpdateSubclass",
        "Kv3ContextInit", "Kv3ContextRoot", "LineupCompositeTouch", "MaterialCreate", "MaterialFind", "ModelColorChanged", "ParticleCreate",
        "ParticleDestroy", "ParticleSetControlPoint", "RasteriseSvg", "RegenerateSkins", "ReleaseCompositeMaterials", "RemoveHudKeychainAddon",
        "RemoveKeychainModule", "SkyUpdate",
    };

    constexpr std::size_t MIN_HEAL_INSTRUCTIONS = 6;   // fewer: too common to tell apart
    constexpr std::size_t MIN_HEAL_FIXED = 12;         // fixed bytes left after letting operands go

    struct Healed
    {
        std::string pattern;   // the built-in signature
        std::string line;      // "Name: how, module+0xRVA"
    };

    std::mutex g_healMutex;
    std::vector<Healed> g_healed;
    std::unordered_set<std::string> g_healTried;   // module + signature: healing was tried (it's slow - once each)

    const Patterns::Entry* KnownSignature(const std::string& builtInSequence)
    {
        for (const Patterns::Entry& entry : Patterns::All)
            if (builtInSequence == entry.pattern)
                return &entry;

        return nullptr;
    }

    bool IsPlain(const char* name)
    {
        return std::any_of(std::begin(PLAIN_SIGNATURES), std::end(PLAIN_SIGNATURES), [&](const char* plain) { return std::strcmp(plain, name) == 0; });
    }

    // one instruction (hde64) - code may end within 15 bytes: copied then. False = not an instruction.
    bool Disassemble(const std::uint8_t* code, std::size_t available, hde64s& hs)
    {
        if (available == 0)
            return false;

        unsigned int length = 0;

        if (available >= 16)
        {
            length = hde64_disasm(code, &hs);
        }
        else
        {
            std::uint8_t buffer[16]{};
            std::memcpy(buffer, code, available);
            length = hde64_disasm(buffer, &hs);
        }

        return length > 0 && length <= available && !(hs.flags & F_ERROR);
    }

    std::size_t ImmediateSize(const hde64s& hs)
    {
        return ((hs.flags & F_IMM8) ? 1 : 0) + ((hs.flags & F_IMM16) ? 2 : 0) + ((hs.flags & F_IMM32) ? 4 : 0) + ((hs.flags & F_IMM64) ? 8 : 0);
    }

    std::size_t DisplacementSize(const hde64s& hs)
    {
        return (hs.flags & F_DISP8) ? 1 : (hs.flags & F_DISP16) ? 2 : (hs.flags & F_DISP32) ? 4 : 0;
    }

    // the pattern's bytes (wildcards as 0) and how many of them are whole instructions
    std::vector<std::uint8_t> BytesOf(const std::vector<PatternByte>& sequence)
    {
        std::vector<std::uint8_t> bytes(sequence.size());
        for (std::size_t i = 0; i < sequence.size(); ++i)
            bytes[i] = sequence[i].first;
        return bytes;
    }

    // 1 / 2: the operands' bytes as wildcards (tiny = also 8-bit displacements and immediates)
    std::vector<PatternByte> LetOperandsGo(const std::vector<PatternByte>& sequence, bool tiny)
    {
        std::vector<PatternByte> out = sequence;
        const std::vector<std::uint8_t> bytes = BytesOf(sequence);

        for (std::size_t at = 0; at < bytes.size();)
        {
            hde64s hs{};

            if (!Disassemble(bytes.data() + at, bytes.size() - at, hs))
                break;

            const std::size_t immediate = ImmediateSize(hs);
            const std::size_t displacement = DisplacementSize(hs);
            const std::size_t immediateAt = at + hs.len - immediate;
            const std::size_t displacementAt = immediateAt - displacement;

            if (displacement >= 4 || (tiny && displacement > 0))
                for (std::size_t k = 0; k < displacement; ++k)
                    out[displacementAt + k].second = true;

            if ((hs.flags & F_RELATIVE) || immediate >= 4 || (tiny && immediate > 0))
                for (std::size_t k = 0; k < immediate; ++k)
                    out[immediateAt + k].second = true;

            at += hs.len;
        }

        return out;
    }

    // 3: an instruction without its registers and operand values
    struct Shape
    {
        std::uint8_t prefixes = 0;   // 66, F2 / F3, lock, segment
        std::uint8_t opcode = 0;     // registers folded out of push / pop / xchg / mov r, imm / bswap
        std::uint8_t opcode2 = 0;
        std::uint8_t wide = 0;       // REX.W
        std::int8_t mod = -1;        // ModRM.mod (-1 = none): memory or register form
        std::int8_t extension = -1;  // ModRM.reg where it's part of the opcode (group opcodes)
        bool ripRelative = false;
        std::uint8_t length = 0;     // not compared: the layout check
    };

    bool SameShape(const Shape& a, const Shape& b)
    {
        return a.prefixes == b.prefixes && a.opcode == b.opcode && a.opcode2 == b.opcode2 && a.wide == b.wide && a.mod == b.mod &&
            a.extension == b.extension && a.ripRelative == b.ripRelative;
    }

    Shape ShapeOf(const hde64s& hs)
    {
        Shape shape;
        shape.prefixes = static_cast<std::uint8_t>((hs.p_66 ? 1 : 0) | (hs.p_rep == 0xF2 ? 2 : 0) | (hs.p_rep == 0xF3 ? 4 : 0) |
            (hs.p_lock ? 8 : 0) | (hs.p_seg ? 16 : 0));
        shape.opcode = hs.opcode;
        shape.opcode2 = hs.opcode2;
        shape.wide = hs.rex_w;
        shape.length = hs.len;

        if (hs.opcode != 0x0F)
        {
            for (const std::uint8_t base : { 0x50, 0x58, 0x90, 0xB0, 0xB8 })
                if (hs.opcode >= base && hs.opcode < base + 8)
                    shape.opcode = base;
        }
        else if (hs.opcode2 >= 0xC8 && hs.opcode2 < 0xD0)
        {
            shape.opcode2 = 0xC8;
        }

        if (hs.flags & F_MODRM)
        {
            shape.mod = static_cast<std::int8_t>(hs.modrm_mod);
            shape.ripRelative = hs.modrm_mod == 0 && hs.modrm_rm == 5;

            static constexpr std::uint8_t GROUPS[] = { 0x80, 0x81, 0x83, 0x8F, 0xC0, 0xC1, 0xC6, 0xC7, 0xD0, 0xD1, 0xD2, 0xD3, 0xF6, 0xF7, 0xFE, 0xFF };
            static constexpr std::uint8_t GROUPS_0F[] = { 0x18, 0x1F, 0x71, 0x72, 0x73, 0xAE, 0xBA, 0xC7 };
            const bool group = hs.opcode == 0x0F ? std::find(std::begin(GROUPS_0F), std::end(GROUPS_0F), hs.opcode2) != std::end(GROUPS_0F)
                : std::find(std::begin(GROUPS), std::end(GROUPS), hs.opcode) != std::end(GROUPS);

            if (group)
                shape.extension = static_cast<std::int8_t>(hs.modrm_reg);
        }

        return shape;
    }

    // the signature as instruction shapes (an instruction cut by its end is left out)
    std::vector<Shape> ShapesOf(const std::vector<PatternByte>& sequence)
    {
        std::vector<Shape> shapes;
        const std::vector<std::uint8_t> bytes = BytesOf(sequence);

        for (std::size_t at = 0; at < bytes.size();)
        {
            hde64s hs{};

            if (!Disassemble(bytes.data() + at, bytes.size() - at, hs))
                break;

            shapes.push_back(ShapeOf(hs));
            at += hs.len;
        }

        return shapes;
    }

    struct ShapeHit
    {
        const std::uint8_t* at = nullptr;
        bool sameLengths = false;
        int sameBytes = 0;   // the signature's fixed bytes found where they were (the tie-break)
    };

    // 3: a sweep over the module's code, instruction by instruction
    std::vector<ShapeHit> ScanShapes(const std::uint8_t* begin, const std::uint8_t* end, const std::vector<Shape>& wanted,
        const std::vector<PatternByte>& sequence, bool lengthsMayChange)
    {
        std::vector<ShapeHit> hits;

        for (const std::uint8_t* p = begin; p < end;)
        {
            hde64s hs{};

            if (!Disassemble(p, static_cast<std::size_t>(end - p), hs))
            {
                ++p;
                continue;
            }

            if (SameShape(ShapeOf(hs), wanted[0]))
            {
                const std::uint8_t* q = p;
                std::size_t inSignature = 0;
                bool match = true;
                bool sameLengths = true;
                int sameBytes = 0;

                for (const Shape& want : wanted)
                {
                    hde64s next{};

                    if (!Disassemble(q, static_cast<std::size_t>(end - q), next) || !SameShape(ShapeOf(next), want))
                    {
                        match = false;
                        break;
                    }

                    // the signature's fixed bytes still there - each instruction lined up at its end (a REX prefix in front
                    // of it moves nothing behind it)
                    const std::size_t common = std::min<std::size_t>(want.length, next.len);

                    for (std::size_t k = 1; k <= common; ++k)
                    {
                        const PatternByte& expected = sequence[inSignature + want.length - k];

                        if (!expected.second && q[next.len - k] == expected.first)
                            ++sameBytes;
                    }

                    sameLengths &= next.len == want.length;
                    inSignature += want.length;
                    q += next.len;
                }

                if (match && (sameLengths || lengthsMayChange))
                {
                    hits.push_back({ p, sameLengths, sameBytes });

                    if (hits.size() > 16)
                        break;   // a common shape: nothing to take
                }
            }

            p += hs.len;
        }

        return hits;
    }

    std::size_t FixedBytes(const std::vector<PatternByte>& sequence)
    {
        return static_cast<std::size_t>(std::count_if(sequence.begin(), sequence.end(), [](const PatternByte& b) { return !b.second; }));
    }

    // The broken signature looked for again (see above). Null = not found for sure. `how` says which way.
    const std::uint8_t* Heal(const Patterns::Entry& entry, const std::uint8_t* begin, const std::uint8_t* end, const std::vector<PatternByte>& sequence,
        std::string& how)
    {
        for (const bool tiny : { false, true })
        {
            const std::vector<PatternByte> loose = LetOperandsGo(sequence, tiny);

            if (FixedBytes(loose) < MIN_HEAL_FIXED || FixedBytes(loose) == FixedBytes(sequence))
                continue;

            const std::vector<const std::uint8_t*> hits = ScanAll(begin, end, loose, 2);

            if (hits.size() == 1)
            {
                how = tiny ? "its small operands let go" : "its operands let go";
                return hits[0];
            }

            if (hits.size() > 1)
                break;   // more operands let go only makes more of them
        }

        const std::vector<Shape> shapes = ShapesOf(sequence);

        if (shapes.size() < MIN_HEAL_INSTRUCTIONS)
            return nullptr;

        const bool plain = IsPlain(entry.name);
        const std::vector<ShapeHit> hits = ScanShapes(begin, end, shapes, sequence, plain);

        if (hits.size() == 1)
        {
            how = hits[0].sameLengths ? "other registers" : "other registers and lengths";
            return hits[0].at;
        }

        // a few functions of the same shape: the one that still has most of the signature's bytes, only well ahead
        if (hits.size() >= 2 && hits.size() <= 6)
        {
            std::vector<ShapeHit> ranked = hits;
            std::sort(ranked.begin(), ranked.end(), [](const ShapeHit& a, const ShapeHit& b) { return a.sameBytes > b.sameBytes; });
            const int fixed = static_cast<int>(FixedBytes(sequence));

            if (ranked[0].sameBytes * 10 >= fixed * 7 && ranked[0].sameBytes - ranked[1].sameBytes >= std::max(4, fixed / 8))
            {
                how = "other registers, the closest of " + std::to_string(hits.size());
                return ranked[0].at;
            }
        }

        return nullptr;
    }
}

void M::RememberHooked(const char* builtInSequence, std::uint8_t* address)
{
    if (!builtInSequence || !address)
        return;

    std::lock_guard lock(g_hookedMutex);

    for (auto& [pattern, known] : g_hooked)
    {
        if (pattern == builtInSequence)
        {
            known = address;
            return;
        }
    }

    g_hooked.emplace_back(builtInSequence, address);
}

std::uint8_t* M::FindPattern(const char* moduleName, const std::string& builtInSequence)
{
    {
        std::lock_guard lock(g_hookedMutex);

        for (const auto& [pattern, address] : g_hooked)
            if (pattern == builtInSequence)
                return address;
    }

    // offsets\patterns.txt can replace any built-in signature after a CS2 update (see offsets\README.txt)
    const std::string* override = Offsets::PatternOverride(builtInSequence);
    const std::string& byteSequence = override ? *override : builtInSequence;

    const std::string cacheKey = std::string(moduleName ? moduleName : "") + '\n' + byteSequence;
    {
        std::lock_guard lock(g_cacheMutex);

        if (const auto it = g_cache.find(cacheKey); it != g_cache.end())
            return it->second;
    }

    const HMODULE module = GetModuleHandleA(moduleName);
    if (!module)
        return nullptr;

    const auto dos = reinterpret_cast<PIMAGE_DOS_HEADER>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;

    const auto nt = reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<std::uint8_t*>(module) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return nullptr;

    auto* codeBegin = reinterpret_cast<std::uint8_t*>(module) + nt->OptionalHeader.BaseOfCode;
    auto* codeEnd = codeBegin + nt->OptionalHeader.SizeOfCode;

    const std::vector<PatternByte> sequence = Parse(byteSequence);
    const std::vector<const std::uint8_t*> hits = ScanAll(codeBegin, codeEnd, sequence, 1);

    if (!hits.empty())
    {
        std::lock_guard lock(g_cacheMutex);
        g_cache.emplace(cacheKey, const_cast<std::uint8_t*>(hits[0]));
        return const_cast<std::uint8_t*>(hits[0]);
    }

    // not there: one of Lootline's own signatures that a CS2 update broke gets one try at healing (slow: never again)
    const Patterns::Entry* entry = KnownSignature(builtInSequence);

    if (!entry || sequence.empty())
        return nullptr;

    {
        std::lock_guard lock(g_healMutex);

        if (!g_healTried.insert(cacheKey).second)
            return nullptr;
    }

    std::string how;
    const std::uint8_t* healed = Heal(*entry, codeBegin, codeEnd, sequence, how);

    if (!healed)
        return nullptr;

    char line[256];
    snprintf(line, sizeof(line), "%s: found again (%s) at %s+0x%llX", entry->name, how.c_str(), moduleName ? moduleName : "?",
        static_cast<unsigned long long>(healed - reinterpret_cast<std::uint8_t*>(module)));
    {
        std::lock_guard lock(g_healMutex);
        g_healed.push_back({ builtInSequence, line });
    }
    {
        std::lock_guard lock(g_cacheMutex);
        g_cache.emplace(cacheKey, const_cast<std::uint8_t*>(healed));
    }

    return const_cast<std::uint8_t*>(healed);
}

std::vector<std::string> M::HealedSignatures()
{
    std::lock_guard lock(g_healMutex);
    std::vector<std::string> lines;

    for (const Healed& healed : g_healed)
        lines.push_back(healed.line);

    return lines;
}

bool M::WasHealed(const std::string& builtInSequence)
{
    std::lock_guard lock(g_healMutex);
    return std::any_of(g_healed.begin(), g_healed.end(), [&](const Healed& healed) { return healed.pattern == builtInSequence; });
}

void M::Prewarm(const std::vector<std::pair<const char*, const char*>>& signatures)
{
    if (signatures.empty())
        return;

    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 2u, 7u) - 1u;
    std::atomic<std::size_t> next{ 0 };
    std::vector<std::thread> workers;

    for (unsigned t = 0; t < threads; ++t)
    {
        workers.emplace_back([&]
            {
                for (std::size_t i = next.fetch_add(1); i < signatures.size(); i = next.fetch_add(1))
                    if (signatures[i].first && signatures[i].second)
                        FindPattern(signatures[i].first, signatures[i].second);
            });
    }

    for (std::thread& worker : workers)
        worker.join();
}

std::uint8_t* M::scan(const char* moduleName, const char* pattern)
{
    return FindPattern(moduleName, pattern ? pattern : "");
}

std::uint8_t* M::scan_absolute(const char* moduleName, const char* pattern, int preOffset, int postOffset)
{
    return GetAbsoluteAddress(FindPattern(moduleName, pattern ? pattern : ""), preOffset, postOffset);
}