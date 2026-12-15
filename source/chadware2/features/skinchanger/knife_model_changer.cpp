#include "knife_model_changer.h"
#include "../../../patterns.h"
#include "item_schema.h"

#include <charconv>
#include <cstdint>

#include "../../utils/memory/patternscan/patternscan.h"

#include "../../../cs2/datatypes/cutlstringtoken/cutlstringtoken.h"
#include "../../../cs2/entity/C_EconEntity/C_EconEntity.h"
#include "../../../cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h"

namespace
{
    constexpr int ITEM_QUALITY_UNUSUAL = 3;
    using SetModelFn = void(__fastcall*)(void*, const char*);
    using UpdateSubclassFn = void(__fastcall*)(void*);

    SetModelFn GetSetModel()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<SetModelFn>(M::scan("client.dll", Patterns::AgentSetModel));
        });
        return fn;
    }

    UpdateSubclassFn GetUpdateSubclass()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<UpdateSubclassFn>(M::scan("client.dll", Patterns::KnifeUpdateSubclass));
        });
        return fn;
    }

    bool SetModel(C_CSWeaponBase* weapon, const char* modelName)
    {
        if (!weapon || !modelName || !*modelName)
            return false;

        const auto fn = GetSetModel();

        if (!fn)
            return false;

        fn(weapon, modelName);
        return true;
    }

    bool UpdateSubclass(C_CSWeaponBase* weapon)
    {
        if (!weapon)
            return false;

        const auto fn = GetUpdateSubclass();

        if (!fn)
            return false;

        fn(weapon);
        return true;
    }

    std::uint32_t GetKnifeSubclassId(std::uint16_t definitionIndex)
    {
        char name[6];
        const auto result = std::to_chars(name, name + sizeof(name), definitionIndex);
        return Murmur2::Hash(name, static_cast<std::size_t>(result.ptr - name));
    }
}

bool KnifeModelChanger::IsKnifeDefinition(std::uint16_t definitionIndex)
{
    return definitionIndex == 41 || definitionIndex == 42 || definitionIndex == 59 || (definitionIndex >= 500 && definitionIndex <= 526);
}

bool KnifeModelChanger::Apply(C_CSWeaponBase* weapon, C_EconItemView* item, std::uint16_t targetDefinitionIndex)
{
    if (!weapon || !item)
        return false;

    if (!IsKnifeDefinition(item->m_iItemDefinitionIndex()) || targetDefinitionIndex < 500)
        return false;

    const ItemDefinitionInfo* targetItem = Skins::g_ItemSchema.GetItem(targetDefinitionIndex);

    if (!targetItem || !targetItem->isKnife || targetItem->modelName.empty())
        return false;

    const std::uint32_t targetSubclassId = GetKnifeSubclassId(targetDefinitionIndex);

    if (targetSubclassId == 0)
        return false;

    if (item->m_iItemDefinitionIndex() == targetDefinitionIndex && static_cast<std::uint32_t>(weapon->m_nSubclassID()) == targetSubclassId)
    {
        return false;
    }

    item->m_iEntityQuality() = ITEM_QUALITY_UNUSUAL;
    item->m_iItemDefinitionIndex() = targetDefinitionIndex;
    weapon->m_nSubclassID() = static_cast<int>(targetSubclassId);

    if (!UpdateSubclass(weapon))
        return false;

    if (!SetModel(weapon, targetItem->modelName.c_str()))
        return false;

    return true;
}
