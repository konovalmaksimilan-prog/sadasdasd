#pragma once

#include "../../utils/memory/patternscan/patternscan.h"
#include "../../../patterns.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "../../utils/memory/vfunc/vfunc.h"

template <typename K, typename V>
class C_EconUtlMap
{
public:
    struct Node_t
    {
        int m_Left;
        int m_Right;
        V m_Value;
        int m_Flag;
        K m_Key;
    };

    [[nodiscard]] int Count() const
    {
        return m_Count;
    }

    [[nodiscard]] Node_t& Element(int index)
    {
        return m_Elements[index];
    }

    int m_Count;
    int m_CapacityFlags;
    Node_t* m_Elements;
};

class CPaintKit
{
public:
    [[nodiscard]] bool UsesOldModel() const
    {
        return m_UsesOldModel;
    }

    int m_ID; // 0x0000
    uint8_t pad_04[0x4]; // 0x0004
    const char* m_Name; // 0x0008
    const char* m_DescriptionString; // 0x0010
    const char* m_DescriptionTag; // 0x0018
    uint8_t pad_20[0x24]; // 0x0020
    int m_Rarity; // 0x0044
    uint8_t pad_48[0x66];
    bool m_UsesOldModel;
};

template <>
class C_EconUtlMap<int, CPaintKit*>
{
public:
    struct Node_t
    {
        int m_Left;
        int m_Right;
        int m_Pad08;
        int m_Pad0C;
        int m_Key;
        int m_Pad14;
        CPaintKit* m_Value;
    };

    [[nodiscard]] int Count() const
    {
        return m_Count;
    }

    [[nodiscard]] Node_t& Element(int index)
    {
        return m_Elements[index];
    }

    int m_Count;
    int m_CapacityFlags;
    Node_t* m_Elements;
};

class CEconItemDefinition
{
public:
    // The native parser reads definition metadata through this engine owned KeyValues object.
    [[nodiscard]] const void* GetKeyValues() const
    {
        return M::CallVFunc<const void*, 9U>(this);
    }

    [[nodiscard]] bool IsKnife(bool excludeDefault = false) const
    {
        if (!m_ItemTypeName || std::strcmp(m_ItemTypeName, "#CSGO_Type_Knife") != 0)
            return false;

        return !excludeDefault || m_DefinitionIndex >= 500;
    }

    [[nodiscard]] bool IsGlove(bool excludeDefault = false) const
    {
        if (!m_ItemTypeName || std::strcmp(m_ItemTypeName, "#Type_Hands") != 0)
            return false;

        return !excludeDefault || (m_DefinitionIndex != 5028 && m_DefinitionIndex != 5029);
    }

    [[nodiscard]] bool IsAgent() const
    {
        return m_ItemTypeName && std::strcmp(m_ItemTypeName, "#Type_CustomPlayer") == 0;
    }

    [[nodiscard]] const char* GetModelName() const
    {
        return m_ModelName;
    }

    [[nodiscard]] const char* GetSimpleWeaponName() const
    {
        return m_SimpleWeaponName;
    }

    [[nodiscard]] const char* GetWeaponName() const
    {
        return m_WeaponName;
    }

    [[nodiscard]] const char* GetItemName() const
    {
        return m_ItemName;
    }

    uint8_t pad_00[0x10]; // 0x0000
    std::uint16_t m_DefinitionIndex; // 0x0010
    uint8_t pad_12[0x5E]; // 0x0012
    char* m_ItemBaseName; // 0x0070
    uint8_t pad_78[0x8]; // 0x0078
    char* m_ItemTypeName; // 0x0080
    uint8_t pad_88[0xC0];
    const char* m_ModelName;
    uint8_t pad_150[0xE0];
    const char* m_SimpleWeaponName;
    uint8_t pad_238[0x10];
    const char* m_WeaponName;
    uint8_t pad_250[0x10];
    const char* m_ItemName;
};

struct CMusicKit
{
    int id;
    std::uint32_t unknown04;
    const char* name;
    const char* nameToken;
    const char* descriptionToken;
    const char* pedestalModel;
    const char* inventoryImage;
};

class CEconItemSchema
{
public:
    CMusicKit* FindMusicKitDefinition(int id)
    {
        using Fn = CMusicKit*(__fastcall*)(CEconItemSchema*, int);
        const auto fn = M::ResolveCached([]
        {
            auto* call = M::scan("client.dll", Patterns::FindMusicKitDefinitionCall);
            return reinterpret_cast<Fn>(M::GetAbsoluteAddress(call, 1));
        });
        return fn ? fn(this, id) : nullptr;
    }

    [[nodiscard]] C_EconUtlMap<int, CEconItemDefinition*>& GetSortedItemDefinitionMap()
    {
        return m_SortedItemDefinitions;
    }

    [[nodiscard]] C_EconUtlMap<int, CPaintKit*>& GetPaintKits()
    {
        return m_PaintKits;
    }

    uint8_t pad_00[0xF8];
    C_EconUtlMap<int, CEconItemDefinition*> m_SortedItemDefinitions;
    uint8_t pad_108[0x198];
    C_EconUtlMap<int, CPaintKit*> m_PaintKits;
};

class CEconItemSystem
{
public:
    [[nodiscard]] CEconItemSchema* GetEconItemSchema()
    {
        return m_Schema;
    }

    void* m_Vtable;
    CEconItemSchema* m_Schema;
};

class CSource2Client
{
public:
    [[nodiscard]] CEconItemSystem* GetEconItemSystem()
    {
        return M::CallVFunc<CEconItemSystem*, 129U>(this);
    }
};
