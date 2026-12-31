#pragma once

#include "Pch.h"

class IZ80DebugInfo;
class MachineHost;
class PremiumSoftCard;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugZ80
//
//  The machine's Z80 that the debugger works on. A SoftCard's or a
//  Z-RAM's is exclusive: it runs while the 6502 is stopped. A Premium SoftCard
//  IIe's runs beside the 6502. On a //e with both cards it is the SoftCard's
//  while that one has the bus, then the Premium SoftCard IIe's while it runs,
//  and the SoftCard's otherwise.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugZ80
{
    IZ80DebugInfo    * cpu         = nullptr;   // null on a machine with no Z80
    PremiumSoftCard  * premiumCard = nullptr;   // the card, when the Z80 is a Premium SoftCard IIe's
    bool               isExclusive = false;
    bool               isNext      = false;     // the machine's next step is one of its instructions

    static DebugZ80    Find (MachineHost & host);
};
