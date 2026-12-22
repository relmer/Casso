#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/StateHash.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/RomDevice.h"
#include "Devices/RomGeneration.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Common/ParallelFirmware.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Shell/MachineRomIdentity.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::Get
//
//  A hash over every ROM image the machine reads: the ROM devices in device
//  order, the //e internal $Cxxx ROM and the slot ROMs, then the //c
//  firmware banks. A debugger ROM patch changes it: a patched ROM is a
//  different ROM. On the //c the internal $Cxxx ROM is a slice of whichever
//  bank is switched in, so it is left out of the hash for the banks
//  themselves, and a state saved in one bank loads in the other.
//
//  Every snapshot carries it, so the hash is kept and taken again only once
//  RomGeneration says a ROM image changed since.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::Get (const std::vector<std::unique_ptr<MemoryDevice>> & ownedDevices, const CxxxRomRouter * router, const Apple2cRomBank * romBank) const
{
    constexpr int            kRomBankCount = 2;
    uint64_t                 hash          = StateHash::kSeed;
    const RomDevice        * rom           = nullptr;
    size_t                   size          = 0;
    int                      index         = 0;
    uint64_t                 generation    = RomGeneration::Get();
    std::vector<Firmware>    firmwares;



    if (generation == m_generation)
    {
        return m_identity;
    }

    firmwares = GetFirmwares();

    for (const std::unique_ptr<MemoryDevice> & owned : ownedDevices)
    {
        rom = dynamic_cast<const RomDevice *> (owned.get());

        if (rom != nullptr)
        {
            size = static_cast<size_t> (rom->GetEnd() - rom->GetStart()) + 1;
            hash = HashImage (hash, rom->GetData(), size, firmwares);
        }
    }

    for (index = 0; router != nullptr && index < DiskBayTable::kSlotCount; index++)
    {
        hash = HashImage (hash, router->GetSlotRom (index).data(), router->GetSlotRom (index).size(), firmwares);
    }

    if (router != nullptr && romBank == nullptr)
    {
        hash = HashBytes (hash, router->GetInternalRom());
    }

    for (index = 0; romBank != nullptr && index < kRomBankCount; index++)
    {
        hash = HashBytes (hash, romBank->GetBankImage (index));
    }

    m_identity           = hash;
    m_generation = generation;
    m_hashCount++;

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::GetFirmwares
//
//  The firmware MachineBuilder installs in a slot page from bytes in the
//  program. The other cards with Casso's firmware read it from the card, and
//  it isn't in the ROM identity.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineRomIdentity::Firmware> MachineRomIdentity::GetFirmwares()
{
    return
    {
        { IMachineState::MakeTag ('P', 'R', 'L', 'F'), std::vector<Byte> (std::begin (s_kParallelFirmwareBytes), std::end (s_kParallelFirmwareBytes)) },
        { IMachineState::MakeTag ('T', 'C', 'K', 'F'), ThunderClockCard::GetFirmware() },
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::HashImage
//
//  A page that is one of the firmwares is hashed as its ID. A page with a
//  debugger patch isn't one, so its bytes are hashed.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::HashImage (uint64_t hash, const Byte * data, size_t size, const std::vector<Firmware> & firmwares)
{
    for (const Firmware & firmware : firmwares)
    {
        if (IsFirmware (firmware, data, size))
        {
            return HashBytes (hash, reinterpret_cast<const Byte *> (&firmware.id), sizeof (firmware.id));
        }
    }

    return HashBytes (hash, data, size);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::IsFirmware
//
//  Whether a slot page is the firmware's bytes, then the floating-bus fill to
//  the end of the page.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRomIdentity::IsFirmware (const Firmware & firmware, const Byte * data, size_t size)
{
    constexpr size_t  kPageSize = 0x100;
    constexpr Byte    kFill     = 0xFF;
    size_t            length    = firmware.bytes.size();



    return size == kPageSize                                                &&
           length <= size                                                   &&
           std::equal  (firmware.bytes.begin(), firmware.bytes.end(), data) &&
           std::all_of (data + length, data + size, [] (Byte value) { return value == kFill; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::HashBytes
//
//  StateHash continuing from hash. Every snapshot carries the ROM identity,
//  so this runs at every keyframe; a byte-at-a-time hash over the
//  ROMs cost more than saving the rest of the machine.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::HashBytes (uint64_t hash, const Byte * data, size_t size)
{
    return StateHash::Hash (data, size, hash);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::HashBytes
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::HashBytes (uint64_t hash, const std::vector<Byte> & bytes)
{
    return HashBytes (hash, bytes.data(), bytes.size());
}
