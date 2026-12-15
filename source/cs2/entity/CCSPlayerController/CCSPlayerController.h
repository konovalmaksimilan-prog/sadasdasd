#pragma once

#include "../C_EntityInstance/C_EntityInstance.h"
#include "../../../chadware2/utils/schema/schema.h"

class CCSPlayerController_InventoryServices
{
public:
    schema(std::uint16_t, m_unMusicID, "CCSPlayerController_InventoryServices->m_unMusicID");
};

class CCSPlayerController : public CEntityInstance
{
public:
    schema(bool, IsLocalPlayer, "CBasePlayerController->m_bIsLocalPlayerController");
    schema(CCSPlayerController_InventoryServices*, m_pInventoryServices, "CCSPlayerController->m_pInventoryServices");
};
