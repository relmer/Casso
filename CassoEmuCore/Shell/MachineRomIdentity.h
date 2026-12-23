#pragma once

#include "Pch.h"

class Apple2cRomBank;
class CxxxRomRouter;
class MemoryDevice;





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
////////////////////////////////////////////////////////////////////////////////

class MachineRomIdentity
{
public:
    uint64_t  Get          (const std::vector<std::unique_ptr<MemoryDevice>> & ownedDevices, const CxxxRomRouter * router, const Apple2cRomBank * romBank) const;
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
    static bool      IsFirmware (const Firmware & firmware, const Byte * data, size_t size);
    static uint64_t  HashBytes  (uint64_t hash, const Byte * data, size_t size);
    static uint64_t  HashBytes  (uint64_t hash, const std::vector<Byte> & bytes);

    mutable uint64_t  m_identity   = 0;
    mutable uint64_t  m_generation = 0;
    mutable uint64_t  m_hashCount  = 0;
};
