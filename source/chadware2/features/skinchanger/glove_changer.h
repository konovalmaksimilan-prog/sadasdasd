#pragma once

class C_CSPlayerPawn;

namespace GloveChanger
{
    void Run(C_CSPlayerPawn* localPawn);
    bool ApplyTo(C_CSPlayerPawn* pawn, int definition, int paintKit, int seed, float wear);
    void ForceUpdate();
    void Reset();
}