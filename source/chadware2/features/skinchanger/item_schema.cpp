#include "item_schema.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>
#include <excpt.h>

#include "../../interfaces/interfaces.h"
#include "../../../patterns.h"
#include "../../utils/memory/patternscan/patternscan.h"

namespace
{
    // Economy definitions and KeyValues remain owned by the schema during catalog construction.
    bool CopyPrefix(CEconItemDefinition* definition, char (&prefix)[128])
    {
        if (!definition || !I::FindKey || !I::GetKeyValueString)
            return false;

        const void* data = definition->GetKeyValues();
        if (!data)
            return false;

        const void* key = I::FindKey(data, "vo_prefix");
        const char* text = key ? I::GetKeyValueString(key, nullptr, nullptr, 0) : nullptr;

        if (!text)
            return true;

        for (std::size_t i = 0; i < sizeof(prefix); ++i)
        {
            prefix[i] = text[i];
            if (!text[i])
                return true;
        }

        return false;
    }

    void PrepareAgentVoice(CEconItemDefinition* definition, ItemDefinitionInfo& item)
    {
        char prefix[128]{};
        item.hasAgentVoiceMetadata = CopyPrefix(definition, prefix);
        item.agentVoicePrefix = item.hasAgentVoiceMetadata ? prefix : "";
        item.agentVoiceKey.clear();

        if (!item.hasAgentVoiceMetadata)
            return;

        std::string voice = item.agentVoicePrefix;
        if (voice.empty())
        {
            voice = item.modelName.substr(item.modelName.find_last_of("/\\") + 1);
            if (const auto dot = voice.find('.'); dot != std::string::npos)
                voice.resize(dot);

            if (const auto variant = voice.find("_var"); variant != std::string::npos)
                voice.resize(variant);

            for (char& c : voice)
            {
                if (c >= 'A' && c <= 'Z')
                    c += 'a' - 'A';
            }

            if (voice == "ctm_fbi")
                voice = "ctm_swat";
        }

        for (char& c : voice)
        {
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        }

        item.agentVoiceKey = std::move(voice);
    }

    constexpr int MAX_REASONABLE_ITEM_DEFINITIONS = 10000;
    constexpr int MAX_REASONABLE_PAINT_KITS = 10000;
    constexpr std::uint64_t MAX_ITEMS_GAME_FILE_SIZE = 64ULL * 1024ULL * 1024ULL;

    bool TryCopyGameString(const char* source, char* destination, std::size_t capacity)
    {
        if (!destination || capacity == 0)
            return false;

        destination[0] = '\0';

        if (!source)
            return true;

        __try
        {
            for (std::size_t i = 0; i + 1 < capacity; ++i)
            {
                const char c = source[i];
                destination[i] = c;

                if (c == '\0')
                    return true;
            }

            destination[capacity - 1] = '\0';
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            destination[0] = '\0';
            return false;
        }
    }

    bool TryReadGameString(const char* source, std::string& output)
    {
        char buffer[2048]{};

        if (!TryCopyGameString(source, buffer, sizeof(buffer)))
        {
            output.clear();
            return false;
        }

        output.assign(buffer);
        return true;
    }

    struct ItemDefinitionSnapshot
    {
        std::uint16_t definitionIndex = 0;
        const char* itemBaseName = nullptr;
        const char* itemTypeName = nullptr;
        const char* modelName = nullptr;
        const char* simpleWeaponName = nullptr;
        const char* weaponName = nullptr;
        const char* itemName = nullptr;
        bool isKnife = false;
        bool isGlove = false;
        bool isAgent = false;
    };

    bool TryReadItemDefinition(CEconItemDefinition* definition, ItemDefinitionSnapshot& snapshot)
    {
        if (!definition)
            return false;

        __try
        {
            snapshot.definitionIndex = definition->m_DefinitionIndex;
            snapshot.itemBaseName = definition->m_ItemBaseName;
            snapshot.itemTypeName = definition->m_ItemTypeName;
            snapshot.modelName = definition->GetModelName();
            snapshot.simpleWeaponName = definition->GetSimpleWeaponName();
            snapshot.weaponName = definition->GetWeaponName();
            snapshot.itemName = definition->GetItemName();
            snapshot.isKnife = definition->IsKnife(false);
            snapshot.isGlove = definition->IsGlove(false);
            snapshot.isAgent = definition->IsAgent();
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    struct PaintKitSnapshot
    {
        int id = 0;
        int rarity = 0;
        const char* name = nullptr;
        const char* descriptionTag = nullptr;
        bool usesOldModel = false;
    };

    bool TryReadPaintKit(CPaintKit* paintKit, PaintKitSnapshot& snapshot)
    {
        if (!paintKit)
            return false;

        __try
        {
            snapshot.id = paintKit->m_ID;
            snapshot.rarity = paintKit->m_Rarity;
            snapshot.name = paintKit->m_Name;
            snapshot.descriptionTag = paintKit->m_DescriptionTag;
            snapshot.usesOldModel = paintKit->UsesOldModel();
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool IsReasonableMap(int count, const void* elements, int maxCount)
    {
        return count > 0 && count <= maxCount && elements;
    }

    bool IsNormalWeaponType(std::string_view typeName)
    {
        return typeName.find("Pistol") != std::string_view::npos ||
            typeName.find("Rifle") != std::string_view::npos ||
            typeName.find("SMG") != std::string_view::npos ||
            typeName.find("Sniper") != std::string_view::npos ||
            typeName.find("Shotgun") != std::string_view::npos ||
            typeName.find("Machine") != std::string_view::npos ||
            typeName.find("SubMachinegun") != std::string_view::npos;
    }

    std::string LocalizeToken(const std::string& token)
    {
        if (!I::Localize || token.empty())
            return {};

        const char* lookup = token.c_str();

        if (*lookup == '#')
            ++lookup;

        const char* localized = I::Localize->FindSafe(lookup);
        std::string localizedText;

        if (!TryReadGameString(localized, localizedText) || localizedText.empty())
            return {};

        if (localizedText == lookup || localizedText == token)
            return {};

        return localizedText;
    }

    std::string HumanizeName(std::string value)
    {
        for (char& c : value)
        {
            if (c == '_' || c == '-')
                c = ' ';
        }

        bool upperNext = true;

        for (char& c : value)
        {
            if (c == ' ')
            {
                upperNext = true;
                continue;
            }

            if (upperNext)
            {
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                upperNext = false;
            }
        }

        return value.empty() ? std::string("Unknown") : value;
    }

    std::string LowercaseAscii(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });

        return value;
    }

    bool GameModelExists(const std::string& modelName)
    {
        if (!I::FileSystem || modelName.empty())
            return false;

        std::string compiledPath = modelName;
        compiledPath += "_c";
        return I::FileSystem->Exists(compiledPath.c_str(), "GAME");
    }

    std::string GetAgentName(const std::string& itemName)
    {
        constexpr const char* CUSTOMPLAYER_PREFIX = "customplayer_";

        if (itemName.rfind(CUSTOMPLAYER_PREFIX, 0) != 0)
            return {};

        return itemName.substr(std::strlen(CUSTOMPLAYER_PREFIX));
    }

    std::string GetAgentFamilyName(const std::string& itemName, const std::string& fallbackModelName)
    {
        static constexpr const char* families[] =
        {
            "tm_jungle_raider",
            "tm_phoenix_heavy",
            "tm_professional",
            "tm_separatist",
            "tm_anarchist",
            "tm_jumpsuit",
            "tm_phoenix",
            "tm_balkan",
            "tm_pirate",
            "tm_leet",
            "ctm_gendarmerie",
            "ctm_heavy",
            "ctm_diver",
            "ctm_gign",
            "ctm_gsg9",
            "ctm_swat",
            "ctm_sas",
            "ctm_st6",
            "ctm_fbi",
            "ctm_idf"
        };

        const std::string agentName = GetAgentName(itemName);

        for (const char* family : families)
        {
            const std::size_t length = std::strlen(family);

            if (agentName.compare(0, length, family) == 0)
                return family;
        }

        const std::size_t lastSlash = fallbackModelName.find_last_of("/\\");

        if (lastSlash != std::string::npos && lastSlash > 0)
        {
            const std::size_t parentSlash = fallbackModelName.find_last_of("/\\", lastSlash - 1);
            const std::size_t begin = parentSlash == std::string::npos ? 0 : parentSlash + 1;

            if (lastSlash > begin)
            {
                const std::string family = fallbackModelName.substr(begin, lastSlash - begin);

                if (family.rfind("tm_", 0) == 0 || family.rfind("ctm_", 0) == 0)
                    return family;
            }
        }

        return {};
    }

    std::string GetModelStem(const std::string& modelName)
    {
        if (modelName.empty())
            return {};

        const std::size_t slash = modelName.find_last_of("/\\");
        const std::size_t begin = slash == std::string::npos ? 0 : slash + 1;
        std::string stem = modelName.substr(begin);

        constexpr const char* extension = ".vmdl";
        constexpr std::size_t extensionLength = 5;

        if (stem.size() >= extensionLength && stem.compare(stem.size() - extensionLength, extensionLength, extension) == 0)
            stem.resize(stem.size() - extensionLength);

        return LowercaseAscii(std::move(stem));
    }

    bool IsDefaultAgentEntry(const std::string& displayName, const std::string& itemName)
    {
        if (itemName == "customplayer_t_map_based" || itemName == "customplayer_ct_map_based")
            return true;

        const std::string name = LowercaseAscii(displayName);
        return name == "default t agent" || name == "default ct agent" || name == "default agent";
    }

    struct AgentModelResolution
    {
        std::string modelName;
        bool usable = false;
    };

    AgentModelResolution ResolveAgentModel(const std::string& itemName, const std::string& fallbackModelName, const std::string& displayName)
    {
        AgentModelResolution result;
        const std::string agentName = GetAgentName(itemName);

        if (agentName.empty())
        {
            if (GameModelExists(fallbackModelName))
            {
                result.modelName = fallbackModelName;
                result.usable = true;
            }

            return result;
        }

        // If the schema already points at this exact agent model, trust it first.
        if (GameModelExists(fallbackModelName) && GetModelStem(fallbackModelName) == LowercaseAscii(agentName))
        {
            result.modelName = fallbackModelName;
            result.usable = true;
            return result;
        }

        const std::string family = GetAgentFamilyName(itemName, fallbackModelName);

        if (!family.empty())
        {
            // Only models under agents/models are valid player-agent world models.
            // Legacy assets under characters/models can exist and even report as the
            // active model after SetModel(), while rendering the engine ERROR model.
            std::string agentModel = "agents/models/";
            agentModel.reserve(agentModel.size() + family.size() + agentName.size() + 7);
            agentModel += family;
            agentModel += "/";
            agentModel += agentName;
            agentModel += ".vmdl";

            if (GameModelExists(agentModel))
            {
                result.modelName = std::move(agentModel);
                result.usable = true;
                return result;
            }
        }

        // Named agents may use their schema model. Generic faction fallbacks would
        // give distinct legacy default-agent entries the same appearance.
        if (!IsDefaultAgentEntry(displayName, itemName) && GameModelExists(fallbackModelName))
        {
            result.modelName = fallbackModelName;
            result.usable = true;
        }

        return result;
    }

    bool ReadGameTextFile(const char* path, std::string& output)
    {
        output.clear();

        if (!I::FileSystem || !path || !*path)
            return false;

        void* handle = I::FileSystem->Open(path);

        if (!handle)
            return false;

        const std::uint64_t size = I::FileSystem->Size(handle);

        if (size == 0 || size > MAX_ITEMS_GAME_FILE_SIZE)
        {
            I::FileSystem->Close(handle);
            return false;
        }

        output.resize(static_cast<std::size_t>(size));
        const int bytesRead = I::FileSystem->Read(output.data(), static_cast<int>(size), handle);
        I::FileSystem->Close(handle);

        if (bytesRead != static_cast<int>(size))
        {
            output.clear();
            return false;
        }

        return true;
    }

    class KeyValuesTokenizer
    {
    public:
        explicit KeyValuesTokenizer(std::string_view input) : m_input(input)
        {
            if (m_input.starts_with("\xEF\xBB\xBF"))
                m_position = 3;
        }

        bool Next(std::string& token)
        {
            token.clear();
            m_brace = 0;
            SkipWhitespaceAndComments();

            if (m_error || m_position >= m_input.size())
                return false;

            const char c = m_input[m_position];

            if (c == '{' || c == '}')
            {
                m_brace = c;
                token.assign(1, c);
                ++m_position;
                return true;
            }

            if (c == '"')
            {
                ++m_position;

                while (m_position < m_input.size())
                {
                    const char current = m_input[m_position++];

                    if (current == '"')
                        return true;

                    if (current == '\\' && m_position < m_input.size())
                    {
                        const char escaped = m_input[m_position++];

                        switch (escaped)
                        {
                        case 'n':
                            token.push_back('\n');
                            break;
                        case 'r':
                            token.push_back('\r');
                            break;
                        case 't':
                            token.push_back('\t');
                            break;
                        default:
                            token.push_back(escaped);
                            break;
                        }

                        continue;
                    }

                    token.push_back(current);
                }

                m_error = true;
                return false;
            }

            const std::size_t start = m_position;

            while (m_position < m_input.size())
            {
                const char current = m_input[m_position];

                if (std::isspace(static_cast<unsigned char>(current)) || current == '{' || current == '}')
                    break;

                ++m_position;
            }

            if (m_position == start)
                return false;

            token.assign(m_input.substr(start, m_position - start));
            return true;
        }

        bool IsBrace(char brace) const
        {
            return m_brace == brace;
        }

        bool HasError() const
        {
            return m_error;
        }

    private:
        void SkipWhitespaceAndComments()
        {
            while (m_position < m_input.size())
            {
                while (m_position < m_input.size() && std::isspace(static_cast<unsigned char>(m_input[m_position])))
                    ++m_position;

                if (m_position + 1 >= m_input.size() || m_input[m_position] != '/')
                    return;

                if (m_input[m_position + 1] == '/')
                {
                    m_position += 2;

                    while (m_position < m_input.size() && m_input[m_position] != '\n')
                        ++m_position;

                    continue;
                }

                if (m_input[m_position + 1] == '*')
                {
                    m_position += 2;

                    while (m_position + 1 < m_input.size() && !(m_input[m_position] == '*' && m_input[m_position + 1] == '/'))
                        ++m_position;

                    if (m_position + 1 >= m_input.size())
                    {
                        m_error = true;
                        return;
                    }

                    m_position += 2;

                    continue;
                }

                return;
            }
        }

        std::string_view m_input;
        std::size_t m_position = 0;
        char m_brace = 0;
        bool m_error = false;
    };

    int ParseInt(const std::string& value)
    {
        int result = 0;
        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
        return error == std::errc{} && end == value.data() + value.size() ? result : 0;
    }

    bool ReadStickerKitDefinitions(std::string_view itemsGame, std::vector<StickerKitInfo>& stickers)
    {
        stickers.clear();

        KeyValuesTokenizer tokenizer(itemsGame);
        std::string key;
        std::string value;

        if (!tokenizer.Next(key) || key != "items_game" || !tokenizer.Next(value) || !tokenizer.IsBrace('{'))
            return false;

        std::vector<StickerKitInfo> collected;
        std::unordered_set<int> seenIds;
        StickerKitInfo info;
        int depth = 1;
        bool stickerSection = false;
        bool hasPatchMaterial = false;

        while (tokenizer.Next(key))
        {
            if (tokenizer.IsBrace('}'))
            {
                --depth;
                if (depth == 0)
                {
                    if (tokenizer.Next(key) || tokenizer.HasError())
                        return false;

                    stickers = std::move(collected);
                    return true;
                }

                if (depth == 2 && stickerSection)
                {
                    // Graffiti shares sticker_material and can use StickerKit localization tokens.
                    // The installed schema identifies it with these internal naming conventions.
                    const bool isGraffiti = info.name.starts_with("spray_") || info.name.ends_with("_graffiti");
                    if (info.id > 0 && !info.name.empty() && !info.material.empty() && !hasPatchMaterial && !isGraffiti)
                    {
                        // Retain the first complete eligible definition for each ID.
                        if (seenIds.emplace(info.id).second)
                            collected.emplace_back(std::move(info));
                    }
                }

                if (depth == 1)
                    stickerSection = false;

                continue;
            }

            if (tokenizer.IsBrace('{') || !tokenizer.Next(value) || tokenizer.IsBrace('}'))
                return false;

            if (depth == 3 && stickerSection && key == "patch_material")
                hasPatchMaterial = true;

            if (tokenizer.IsBrace('{'))
            {
                if (depth == 1)
                    stickerSection = key == "sticker_kits";
                else if (depth == 2 && stickerSection)
                {
                    info = {};
                    info.id = ParseInt(key);
                    hasPatchMaterial = false;
                }

                ++depth;
                continue;
            }

            if (depth != 3 || !stickerSection)
                continue;

            if (key == "name")
                info.name = value;
            else if (key == "item_name")
                info.itemName = value;
            else if (key == "sticker_material")
                info.material = value;
        }

        return false;
    }

    bool ReadMusicKitIds(std::string_view itemsGame, std::vector<int>& ids)
    {
        ids.clear();

        KeyValuesTokenizer tokenizer(itemsGame);
        std::string key;
        std::string value;

        if (!tokenizer.Next(key) || key != "items_game" || !tokenizer.Next(value) || !tokenizer.IsBrace('{'))
            return false;

        std::vector<int> collected;
        int depth = 1;
        bool musicSection = false;

        while (tokenizer.Next(key))
        {
            if (tokenizer.IsBrace('}'))
            {
                --depth;
                if (depth == 0)
                {
                    if (tokenizer.Next(key) || tokenizer.HasError())
                        return false;

                    std::sort(collected.begin(), collected.end());
                    collected.erase(std::unique(collected.begin(), collected.end()), collected.end());
                    ids = std::move(collected);
                    return true;
                }

                if (depth == 1)
                    musicSection = false;

                continue;
            }

            if (tokenizer.IsBrace('{') || !tokenizer.Next(value) || tokenizer.IsBrace('}'))
                return false;

            if (!tokenizer.IsBrace('{'))
                continue;

            // The native loader combines every root-level music_definitions block.
            if (depth == 1)
                musicSection = key == "music_definitions";
            else if (depth == 2 && musicSection)
            {
                const int id = ParseInt(key);
                if (id > 0 && id < 0xFFFF)
                    collected.push_back(id);
            }

            ++depth;
        }

        return false;
    }
}

bool ItemSchema::Initialize()
{
    if (m_initialized)
        return true;

    Reset();

    m_source2Client = I::Source2Client;

    if (!m_source2Client || !I::FileSystem)
        return false;

    m_itemSystem = m_source2Client->GetEconItemSystem();

    if (!m_itemSystem)
    {
        Reset();
        return false;
    }

    m_schema = m_itemSystem->GetEconItemSchema();

    if (!m_schema)
    {
        Reset();
        return false;
    }

    auto& itemDefinitions = m_schema->GetSortedItemDefinitionMap();
    auto& paintKits = m_schema->GetPaintKits();

    if (!IsReasonableMap(itemDefinitions.Count(), itemDefinitions.m_Elements, MAX_REASONABLE_ITEM_DEFINITIONS) ||
        !IsReasonableMap(paintKits.Count(), paintKits.m_Elements, MAX_REASONABLE_PAINT_KITS))
    {
        Reset();
        return false;
    }

    if (!BuildItemList() || !BuildPaintKitList())
    {
        Reset();
        return false;
    }

    {
        std::string itemsGame;
        if (ReadGameTextFile("scripts/items/items_game.txt", itemsGame))
        {
            BuildStickerKitList(itemsGame);
            BuildMusicKitList(itemsGame);
        }
    }

    std::sort(m_items.begin(), m_items.end(), [](const ItemDefinitionInfo& a, const ItemDefinitionInfo& b)
    {
        return a.definitionIndex < b.definitionIndex;
    });

    std::sort(m_paintKits.begin(), m_paintKits.end(), [](const PaintKitInfo& a, const PaintKitInfo& b)
    {
        return a.id < b.id;
    });

    std::sort(m_stickerKits.begin(), m_stickerKits.end(), [](const StickerKitInfo& a, const StickerKitInfo& b)
    {
        return a.id < b.id;
    });

    m_initialized = true;
    return true;
}

void ItemSchema::Reset()
{
    m_initialized = false;

    m_source2Client = nullptr;
    m_itemSystem = nullptr;
    m_schema = nullptr;

    m_items.clear();
    m_paintKits.clear();
    m_stickerKits.clear();
    m_musicKits.clear();
    m_itemPaintKits.clear();
}

bool ItemSchema::BuildItemList()
{
    if (!m_schema)
        return false;

    auto& map = m_schema->GetSortedItemDefinitionMap();

    if (!IsReasonableMap(map.Count(), map.m_Elements, MAX_REASONABLE_ITEM_DEFINITIONS))
        return false;

    m_items.reserve(map.Count());

    for (int i = 0; i < map.Count(); ++i)
    {
        const auto& node = map.Element(i);
        CEconItemDefinition* definition = node.m_Value;
        ItemDefinitionSnapshot snapshot{};

        if (!TryReadItemDefinition(definition, snapshot) || snapshot.definitionIndex == 0)
            continue;

        ItemDefinitionInfo info;
        info.definitionIndex = snapshot.definitionIndex;

        if (!TryReadGameString(snapshot.itemBaseName, info.baseName) ||
            !TryReadGameString(snapshot.itemTypeName, info.typeName) ||
            !TryReadGameString(snapshot.modelName, info.schemaModelName) ||
            !TryReadGameString(snapshot.simpleWeaponName, info.simpleWeaponName) ||
            !TryReadGameString(snapshot.weaponName, info.weaponName) ||
            !TryReadGameString(snapshot.itemName, info.itemName))
            continue;

        info.modelName = info.schemaModelName;
        info.displayName = LocalizeToken(info.baseName);

        info.isKnife = snapshot.isKnife;
        info.isGlove = snapshot.isGlove;
        info.isAgent = snapshot.isAgent;

        if (info.isAgent)
        {
            const AgentModelResolution resolution = ResolveAgentModel(info.itemName, info.schemaModelName, info.displayName);
            info.modelName = resolution.modelName;
            info.hasUsableAgentModel = resolution.usable;
            PrepareAgentVoice(definition, info);
            info.isTerroristAgent = info.itemName.rfind("customplayer_tm_", 0) == 0 ||
                info.itemName == "customplayer_t_map_based" || info.modelName.find("/tm_") != std::string::npos;
            info.isCounterTerroristAgent = info.itemName.rfind("customplayer_ctm_", 0) == 0 ||
                info.itemName == "customplayer_ct_map_based" || info.modelName.find("/ctm_") != std::string::npos;
        }

        // Zeus is paintable equipment and uses the regular weapon cosmetic path.
        info.isWeapon =
            !info.isKnife &&
            !info.isGlove &&
            !info.isAgent &&
            snapshot.definitionIndex <= 70 &&
            (IsNormalWeaponType(info.typeName) || info.itemName == "weapon_taser");

        m_items.emplace_back(std::move(info));
    }

    return !m_items.empty();
}

bool ItemSchema::BuildPaintKitList()
{
    if (!m_schema)
        return false;

    auto& map = m_schema->GetPaintKits();

    if (!IsReasonableMap(map.Count(), map.m_Elements, MAX_REASONABLE_PAINT_KITS))
        return false;

    m_paintKits.reserve(map.Count());

    for (int i = 0; i < map.Count(); ++i)
    {
        const auto& node = map.Element(i);
        CPaintKit* paintKit = node.m_Value;
        PaintKitSnapshot snapshot{};

        if (!TryReadPaintKit(paintKit, snapshot) || snapshot.id < 0)
            continue;

        PaintKitInfo info;
        info.id = snapshot.id;
        info.rarity = snapshot.rarity;

        if (!TryReadGameString(snapshot.name, info.name) || !TryReadGameString(snapshot.descriptionTag, info.descriptionTag))
            continue;

        info.displayName = LocalizeToken(info.descriptionTag);
        info.usesOldModel = snapshot.usesOldModel;

        m_paintKits.emplace_back(std::move(info));
    }

    return !m_paintKits.empty();
}

void ItemSchema::BuildStickerKitList(std::string_view itemsGame)
{
    if (!ReadStickerKitDefinitions(itemsGame, m_stickerKits))
        return;

    for (auto& info : m_stickerKits)
    {
        info.displayName = LocalizeToken(info.itemName);

        if (info.displayName.empty())
            info.displayName = HumanizeName(info.name);

        constexpr const char* DISPLAY_PREFIX = "Sticker | ";

        if (info.displayName.rfind(DISPLAY_PREFIX, 0) == 0)
            info.displayName.erase(0, std::strlen(DISPLAY_PREFIX));

        info.sortName = LowercaseAscii(info.displayName);

        info.searchText.reserve(info.displayName.size() + info.name.size() + info.itemName.size() + info.material.size() + 32);
        info.searchText = info.displayName;
        info.searchText += '\n';
        info.searchText += info.name;
        info.searchText += '\n';
        info.searchText += info.itemName;
        info.searchText += '\n';
        info.searchText += info.material;
        info.searchText += '\n';
        info.searchText += std::to_string(info.id);
        info.searchText = LowercaseAscii(std::move(info.searchText));
    }
}

bool ItemSchema::IsPaintKitForItem(const char* itemName, const char* paintKitName) const
{
    if (!I::FileSystem || !itemName || !*itemName || !paintKitName || !*paintKitName)
        return false;

    std::string path = "panorama/images/econ/default_generated/";
    path.reserve(path.size() + std::strlen(itemName) + std::strlen(paintKitName) + 20);

    path += itemName;
    path += "_";
    path += paintKitName;
    path += "_light_png.vtex_c";

    return I::FileSystem->Exists(path.c_str(), "GAME");
}

bool ItemSchema::BuildCompatiblePaintKitList(std::uint16_t definitionIndex)
{
    if (!I::FileSystem)
        return false;

    if (m_itemPaintKits.contains(definitionIndex))
        return true;

    const ItemDefinitionInfo* itemDefinition = GetItem(definitionIndex);

    if (!itemDefinition)
        return false;

    if ((!itemDefinition->isWeapon && !itemDefinition->isKnife && !itemDefinition->isGlove) || itemDefinition->itemName.empty())
        return false;

    std::vector<PaintKitInfo> compatible;
    compatible.reserve(128);

    PaintKitInfo defaultKit;
    defaultKit.id = 0;
    defaultKit.rarity = 0;
    defaultKit.name = "default";
    defaultKit.descriptionTag = "Default";
    defaultKit.displayName = "Default";

    compatible.emplace_back(std::move(defaultKit));

    for (const auto& paintKit : m_paintKits)
    {
        if (paintKit.id <= 0 || paintKit.name.empty())
            continue;

        if (!IsPaintKitForItem(itemDefinition->itemName.c_str(), paintKit.name.c_str()))
            continue;

        compatible.emplace_back(paintKit);
    }

    m_itemPaintKits.emplace(definitionIndex, std::move(compatible));
    return true;
}

const ItemDefinitionInfo* ItemSchema::GetItem(std::uint16_t definitionIndex) const
{
    const auto it = std::lower_bound(m_items.begin(), m_items.end(), definitionIndex, [](const ItemDefinitionInfo& item, std::uint16_t index)
    {
        return item.definitionIndex < index;
    });

    if (it == m_items.end() || it->definitionIndex != definitionIndex)
        return nullptr;

    return &*it;
}

const PaintKitInfo* ItemSchema::GetPaintKit(int paintKitId) const
{
    const auto it = std::lower_bound(m_paintKits.begin(), m_paintKits.end(), paintKitId, [](const PaintKitInfo& paintKit, int id)
    {
        return paintKit.id < id;
    });

    if (it == m_paintKits.end() || it->id != paintKitId)
        return nullptr;

    return &*it;
}

const StickerKitInfo* ItemSchema::GetStickerKit(int stickerKitId) const
{
    const auto it = std::lower_bound(m_stickerKits.begin(), m_stickerKits.end(), stickerKitId, [](const StickerKitInfo& stickerKit, int id)
    {
        return stickerKit.id < id;
    });

    if (it == m_stickerKits.end() || it->id != stickerKitId)
        return nullptr;

    return &*it;
}

const std::vector<PaintKitInfo>* ItemSchema::GetPaintKitsForItem(std::uint16_t definitionIndex)
{
    auto it = m_itemPaintKits.find(definitionIndex);

    if (it != m_itemPaintKits.end())
        return &it->second;

    if (!BuildCompatiblePaintKitList(definitionIndex))
        return nullptr;

    it = m_itemPaintKits.find(definitionIndex);

    return it != m_itemPaintKits.end() ? &it->second : nullptr;
}

void ItemSchema::BuildMusicKitList(std::string_view itemsGame)
{
    m_musicKits.clear();

    std::vector<int> ids;
    if (!m_schema || !ReadMusicKitIds(itemsGame, ids) || ids.empty())
        return;

    m_musicKits.reserve(ids.size());

    for (const int id : ids)
    {
        // The economy schema owns definitions throughout synchronous catalog construction.
        const auto* native = m_schema->FindMusicKitDefinition(id);
        if (!native || native->id != id || !native->name)
            continue;

        const auto& definition = *native;

        MusicKitInfo kit;
        std::string token;

        if (!TryReadGameString(definition.name, kit.name) || kit.name.empty() ||
            !TryReadGameString(definition.nameToken, token) ||
            !TryReadGameString(definition.inventoryImage, kit.inventoryImage))
            continue;

        kit.id = definition.id;
        kit.nativeName = definition.name;
        kit.displayName = LocalizeToken(token);

        if (kit.displayName.empty())
            kit.displayName = HumanizeName(kit.name);

        kit.searchText = kit.displayName + " " + kit.name;
        std::transform(kit.searchText.begin(), kit.searchText.end(), kit.searchText.begin(), [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });

        m_musicKits.emplace_back(std::move(kit));
    }
}

const MusicKitInfo* ItemSchema::GetMusicKit(int id) const
{
    const auto it = std::lower_bound(m_musicKits.begin(), m_musicKits.end(), id, [](const MusicKitInfo& kit, int value)
    {
        return kit.id < value;
    });

    return it != m_musicKits.end() && it->id == id ? &*it : nullptr;
}
