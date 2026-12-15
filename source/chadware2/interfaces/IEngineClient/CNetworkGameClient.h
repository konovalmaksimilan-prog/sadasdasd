#pragma once

#include "../../utils/memory/vfunc/vfunc.h"

class CNetworkGameClient
{
public:
    bool IsFullySignedOn()
    {
        return M::CallVFunc<bool, 14>(this);
    }

    bool IsBackgroundMap()
    {
        return M::CallVFunc<bool, 19>(this);
    }
};
