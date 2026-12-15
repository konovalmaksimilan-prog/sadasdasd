#pragma once

#include <cstdint>
#include <cstddef>

// Native owner prefix. The remaining state is managed by the engine.
struct CCompositeMaterialOwner
{
    void** vtable;
};

// Prefix of a complete C_BaseModelEntity-derived entity. The non-virtual owner
// base at 0x610 was verified in both researched clients and requires revalidation
// after layout changes. This also covers the HUD weapon and preview models.
struct ModelEntityCompositeLayout
{
    uint8_t pad_00[0x610];
    CCompositeMaterialOwner owner;
};

[[nodiscard]] inline CCompositeMaterialOwner* GetCompositeMaterialOwner(void* entity)
{
    return entity ? &static_cast<ModelEntityCompositeLayout*>(entity)->owner : nullptr;
}
