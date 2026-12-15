#pragma once

#include "../../../external/kiero/minhook/include/MinHook.h"

template <typename T>
class CInlineHookObj
{
public:
    bool Add(void* function, void* detour)
    {
        if (!function || !detour)
            return false;

        m_Function = function;
        if (MH_CreateHook(function, detour, &m_Original) != MH_OK)
            return false;

        return Replace();
    }

    bool Replace()
    {
        if (!m_Function || m_Hooked)
            return false;

        if (MH_EnableHook(m_Function) != MH_OK)
            return false;

        m_Hooked = true;
        return true;
    }

    bool Remove()
    {
        if (!m_Function)
            return false;

        if (m_Hooked && !Restore())
            return false;

        if (MH_RemoveHook(m_Function) != MH_OK)
            return false;

        m_Function = nullptr;
        m_Original = nullptr;

        return true;
    }

    bool Restore()
    {
        if (!m_Hooked)
            return false;

        if (MH_DisableHook(m_Function) != MH_OK)
            return false;

        m_Hooked = false;
        return true;
    }

    [[nodiscard]] T GetOriginal() const
    {
        return reinterpret_cast<T>(m_Original);
    }

    [[nodiscard]] bool IsHooked() const
    {
        return m_Hooked;
    }

private:
    bool m_Hooked = false;
    void* m_Function = nullptr;
    void* m_Original = nullptr;
};
