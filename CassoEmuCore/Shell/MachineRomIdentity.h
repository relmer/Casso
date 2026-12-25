#pragma once

#include "Pch.h"

class Apple2cRomBank;
class CxxxRomRouter;
class MemoryDevice;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBootRoms
//
//  The 16-sector and 13-sector boot ROMs of a Disk II card or of the //c's
//  built-in drive. MachineStorage swaps them with the disk in drive 1.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskBootRoms
{
    std::vector<Byte>  rom16;
    std::vector<Byte>  rom13;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRomIdentity
//
//  A hash of every ROM image a machine was built with, which a saved state
//  has so that it loads only on the same ROM set. The hash is worked out
//  again only after a ROM image is patched or replaced, and GetHashCount
//  returns how many times it was worked out.
//
//  Casso's firmware for a card in a slot page is hashed as its ID, not its
//  bytes, so a state loads after an update changes that firmware.
//
//  A 13-sector boot ROM is hashed as the 16-sector ROM of its pair. The disk
//  in drive 1 selects which of the two the machine has, and a state replaces
//  that disk, so a state saved with one of them loads on a machine that has
//  the other.
//
////////////////////////////////////////////////////////////////////////////////

class MachineRomIdentity
{
public:
    uint64_t  Get          (const std::vector<std::unique_ptr<MemoryDevice>> & ownedDevices, const CxxxRomRouter * router, const Apple2cRomBank * romBank, const std::vector<DiskBootRoms> & bootRoms) const;

    //  Whether a saved state's identity is this machine's. An earlier build
    //  could save the identity with the 13-sector boot ROM hashed as it is,
    //  so that one matches too.
    bool      IsMatch      (uint64_t identity, const std::vector<std::unique_ptr<MemoryDevice>> & ownedDevices, const CxxxRomRouter * router, const Apple2cRomBank * romBank, const std::vector<DiskBootRoms> & bootRoms) const;

    uint64_t  GetHashCount () const noexcept { return m_hashCount; }

    //  A slot page of Casso's firmware, and the ID it is hashed as. The ID is
    //  the same for every revision.
    struct Firmware
    {
        uint32_t           id    = 0;
        std::vector<Byte>  bytes;
    };

    static std::vector<Firmware>  GetFirmwares ();
    static uint64_t               HashImage    (uint64_t hash, const Byte * data, size_t size, const std::vector<Firmware> & firmwares);

private:
    //  The boot ROM of each pair that is hashed for either of them.
    enum class BootRom
    {
        SixteenSector,
        ThirteenSector,
    };

    static uint64_t      Compute     (const std::vector<std::unique_ptr<MemoryDevice>> & ownedDevices, const CxxxRomRouter * router, const Apple2cRomBank * romBank, const std::vector<DiskBootRoms> & bootRoms, BootRom choice);
    static const Byte *  PickBootRom (const Byte * data, size_t size, const std::vector<DiskBootRoms> & bootRoms, BootRom choice);

    static bool      IsFirmware (const Firmware & firmware, const Byte * data, size_t size);
    static uint64_t  HashBytes  (uint64_t hash, const Byte * data, size_t size);
    static uint64_t  HashBytes  (uint64_t hash, const std::vector<Byte> & bytes);

    mutable uint64_t  m_identity   = 0;
    mutable uint64_t  m_generation = 0;
    mutable uint64_t  m_hashCount  = 0;
};
