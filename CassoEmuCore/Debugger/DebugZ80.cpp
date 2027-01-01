#include "Pch.h"

#include "Debugger/DebugZ80.h"

#include "Core/ICoprocessor.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugZ80::Find
//
////////////////////////////////////////////////////////////////////////////////

DebugZ80 DebugZ80::Find (MachineHost & host)
{
    ICoprocessor     * coprocessor = host.GetRefs().coprocessor;
    PremiumSoftCard  * premium     = host.GetPremiumSoftCard();
    bool               isActive    = coprocessor != nullptr && coprocessor->IsActive();
    DebugZ80           found;



    if (premium != nullptr && (coprocessor == nullptr || (!isActive && premium->IsRunning())))
    {
        found.cpu         = &premium->GetZ80();
        found.premiumCard = premium;
        found.isNext      = premium->IsDue();
    }
    else if (coprocessor != nullptr)
    {
        found.cpu         = &coprocessor->GetZ80();
        found.isExclusive = true;
        found.isNext      = isActive;
    }

    return found;
}
