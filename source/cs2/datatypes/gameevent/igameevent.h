#pragma once

#include <cstdint>

#include "../cutlstringtoken/cutlstringtoken.h"
#include "../../../chadware2/utils/memory/vfunc/vfunc.h"

class CCSPlayerController;

class IGameEvent
{
public:
    virtual ~IGameEvent() = default;

    [[nodiscard]] const char* GetName() const
    {
        return M::CallVFunc<const char*, 1U>(this);
    }

    [[nodiscard]] int GetInt(const CUtlStringToken& keyToken, int defaultValue = 0) const
    {
        return M::CallVFunc<int, 7U>(this, &keyToken, defaultValue);
    }

    [[nodiscard]] int GetInt(const char* keyName, int defaultValue = 0) const
    {
        return GetInt(CUtlStringToken(keyName), defaultValue);
    }

    [[nodiscard]] CCSPlayerController* GetPlayerController(const CUtlStringToken& keyToken) const
    {
        return M::CallVFunc<CCSPlayerController*, 16U>(this, &keyToken);
    }

    [[nodiscard]] CCSPlayerController* GetPlayerController(const char* keyName) const
    {
        return GetPlayerController(CUtlStringToken(keyName));
    }

    void SetInt(const CUtlStringToken& keyToken, int value)
    {
        // Native round_mvp construction writes musickitid through vtable slot 21.
        M::CallVFunc<void, 21U>(this, &keyToken, value);
    }
};
