#include "Pch.h"

#include "Shell/MachineParts.h"
#include "Machines/Apple3/Apple3System.h"
#include "Core/Prng.h"
#include "Devices/IAciaEndpoint.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineParts::MachineParts
//
////////////////////////////////////////////////////////////////////////////////

MachineParts::MachineParts() :
    memoryBus   (std::make_unique<MemoryBus>()),
    charRom     (std::make_unique<CharacterRomData>()),
    videoTiming (std::make_unique<VideoTiming>())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineParts::~MachineParts
//
//  Out of line, where the types the slots have are complete.
//
////////////////////////////////////////////////////////////////////////////////

MachineParts::~MachineParts()
{
}
