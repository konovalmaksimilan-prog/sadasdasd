#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace InventorySync
{
    void Initialize();
    void Run();
    void ForceRebuild();

    // true, пока InventorySync сам вызывает GameInv::LoadoutEquip / CreateItem.
    // Нужно, чтобы хук LoadoutEquip не принимал наши же вызовы за действия игрока.
    bool IsSyncing();

    // Вызывается из хука LoadoutEquip, когда игрок сам экипировал предмет в инвентаре CS2.
    // kind: 0 = оружие, 1 = нож, 2 = перчатки, 3 = агент, 4 = музыка
    void NotifyExternalEquip(int team, int kind, std::uint16_t def, std::uint64_t id, const std::string& slot);
}