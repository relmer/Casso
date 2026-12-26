#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Machines/Apple2/Apple2eGs/Apple2eGs.h"
#include "Machines/MachineDeviceTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eGs::GetInternalDevices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<InternalDevice> Apple2eGs::GetInternalDevices() const
{
    std::vector<InternalDevice>  devices = Apple2eEnhanced::GetInternalDevices();



    devices.push_back ({ .type = MachineDeviceTypes::kScc8530 });
    devices.push_back ({ .type = MachineDeviceTypes::kFpiClock });

    return (devices);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eGs::PatchSystemRom
//
//  `rom` is $D000 to $FFFF. The ID call is an RTS on a //e, so the C flag
//  returns as it was; here it is CLC and RTS. $FE20, the monitor's LT, is
//  overwritten.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eGs::PatchSystemRom (std::span<Byte> rom) const
{
    constexpr size_t  kIdCall = 0xFE1F - 0xD000;
    constexpr Byte    kClc    = 0x18;
    constexpr Byte    kRts    = 0x60;



    if (rom.size() > kIdCall + 1)
    {
        rom[kIdCall]     = kClc;
        rom[kIdCall + 1] = kRts;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eGs::MakePortFirmware
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple2eGs::MakePortFirmware()
{
    constexpr size_t   kFirstEntry  = 0x0D;     // the Pascal entries' offsets
    constexpr size_t   kLastEntry   = 0x10;
    constexpr Byte     kReturn      = 0x40;     // where each entry points
    constexpr Byte     kRts         = 0x60;
    std::vector<Byte>  rom (256, 0);



    rom[0x05] = 0x38;
    rom[0x07] = 0x18;
    rom[0x0B] = 0x01;
    rom[0x0C] = 0x31;

    for (size_t entry = kFirstEntry; entry <= kLastEntry; entry++)
    {
        rom[entry] = kReturn;
    }

    rom[kReturn] = kRts;

    return (rom);
}
