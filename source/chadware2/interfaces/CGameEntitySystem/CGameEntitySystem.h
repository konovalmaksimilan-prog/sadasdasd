#pragma once

#include <cstdint>

#include "../../../patterns.h"
#include "../../../cs2/entity/handle.h"
#include "../../utils/memory/memorycommon.h"
#include "../../utils/memory/patternscan/patternscan.h"

class C_BaseEntity;

class CGameEntitySystem
{
    using EntityFn = void*(__fastcall*)(void*, int);

public:
    [[nodiscard]] static bool HasEntityAccessor() { return GetEntityAccessor() != nullptr; }

    template <typename T = C_BaseEntity>
    T* Get(int index)
    {
        return reinterpret_cast<T*>(GetEntityByIndex(index));
    }

    template <typename T = C_BaseEntity>
    T* Get(CBaseHandle handle)
    {
        return handle.valid() ? Get<T>(handle.index()) : nullptr;
    }

private:
    static EntityFn GetEntityAccessor()
    {
        return M::ResolveCached([]
        {
            return reinterpret_cast<EntityFn>(M::scan("client.dll", Patterns::GetBaseEntity));
        });
    }

    void* GetEntityByIndex(int index)
    {
        const auto fn = GetEntityAccessor();
        return fn ? fn(this, index) : nullptr;
    }
};

class IGameResourceService
{
public:
    MEM_PAD(0x58);
    CGameEntitySystem* Instance = nullptr;
};
