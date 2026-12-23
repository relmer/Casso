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
//  Every snapshot has the identity, so the hash is computed again only when
//  RomGeneration indicates that a ROM image changed since the last one.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::Get (
    const std::vector<std::unique_ptr<MemoryDevice>>  & ownedDevices,
    const CxxxRomRouter                               * router,
    const Apple2cRomBank                              * romBank,
    const std::vector<DiskBootRoms>                   & bootRoms) const
{
    uint64_t  generation = RomGeneration::Get();



    if (generation != m_generation)
    {
        m_identity   = Compute (ownedDevices, router, romBank, bootRoms, BootRom::SixteenSector);
        m_generation = generation;
        m_hashCount++;
    }

    return m_identity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::IsMatch
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRomIdentity::IsMatch (
    uint64_t                                            identity,
    const std::vector<std::unique_ptr<MemoryDevice>>  & ownedDevices,
    const CxxxRomRouter                               * router,
    const Apple2cRomBank                              * romBank,
    const std::vector<DiskBootRoms>                   & bootRoms) const
{
    return identity == Get     (ownedDevices, router, romBank, bootRoms) ||
           identity == Compute (ownedDevices, router, romBank, bootRoms, BootRom::ThirteenSector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::Compute
//
//  A hash over every ROM image the machine reads: the ROM devices in device
//  order, the //e internal $Cxxx ROM and the slot ROMs, then the //c
//  firmware banks. A debugger ROM patch changes it: a patched ROM is a
//  different ROM. On the //c the internal $Cxxx ROM is a slice of whichever
//  bank is switched in, so it is left out of the hash for the banks
//  themselves, and a state saved in one bank loads in the other.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRomIdentity::Compute (
    const std::vector<std::unique_ptr<MemoryDevice>>  & ownedDevices,
    const CxxxRomRouter                               * router,
    const Apple2cRomBank                              * romBank,
    const std::vector<DiskBootRoms>                   & bootRoms,
    BootRom                                             choice)
{
    constexpr int            kRomBankCount = 2;
    constexpr size_t         kDiskPage     = 0x0600;    // $C600 in a bank image, which starts at $C000
    constexpr size_t         kPageSize     = 0x0100;
    uint64_t                 hash          = StateHash::kSeed;
    const RomDevice        * rom           = nullptr;
    const Byte             * page          = nullptr;
    size_t                   size          = 0;
    int                      index         = 0;
    std::vector<Firmware>    firmwares     = GetFirmwares();
    std::vector<Byte>        bank;
    const Byte             * data          = nullptr;



    for (const std::unique_ptr<MemoryDevice> & owned : ownedDevices)
    {
        rom = dynamic_cast<const RomDevice *> (owned.get());

        if (rom != nullptr)
        {
            //  With a router, a 13-sector disk swaps the router's copy of the
            //  card's ROM, and the ROM device isn't changed.
            size = static_cast<size_t> (rom->GetEnd() - rom->GetStart()) + 1;
            data = (router == nullptr) ? PickBootRom (rom->GetData(), size, bootRoms, choice) : rom->GetData();
            hash = HashImage (hash, data, size, firmwares);
        }
    }

    for (index = 0; router != nullptr && index < DiskBayTable::kSlotCount; index++)
    {
        size = router->GetSlotRom (index).size();
        hash = HashImage (hash, PickBootRom (router->GetSlotRom (index).data(), size, bootRoms, choice), size, firmwares);
    }

    if (router != nullptr && romBank == nullptr)
    {
        hash = HashBytes (hash, router->GetInternalRom());
    }

    for (index = 0; romBank != nullptr && index < kRomBankCount; index++)
    {
        bank = romBank->GetBankImage (index);

        //  A 13-sector disk swaps the page in the main bank only, and the
        //  other bank can have the same page.
        if (index == 0 && bank.size() >= kDiskPage + kPageSize)
        {
            page = PickBootRom (bank.data() + kDiskPage, kPageSize, bootRoms, choice);
            std::copy (page, page + kPageSize, bank.begin() + kDiskPage);
        }

        hash = HashBytes (hash, bank);
    }

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity::PickBootRom
//
//  The chosen ROM of the pair that has these bytes as one of its ROMs, and the
//  bytes themselves when there is no such pair. A boot ROM with a debugger
//  patch is in no pair.
//
////////////////////////////////////////////////////////////////////////////////

const Byte * MachineRomIdentity::PickBootRom (const Byte * data, size_t size, const std::vector<DiskBootRoms> & bootRoms, BootRom choice)
{
    for (const DiskBootRoms & pair : bootRoms)
    {
        bool  isPair = size != 0 && pair.rom16.size() == size && pair.rom13.size() == size;



        if (isPair && (std::equal (pair.rom16.begin(), pair.rom16.end(), data) || std::equal (pair.rom13.begin(), pair.rom13.end(), data)))
        {
            return (choice == BootRom::ThirteenSector) ? pair.rom13.data() : pair.rom16.data();
        }
    }

    return data;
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
