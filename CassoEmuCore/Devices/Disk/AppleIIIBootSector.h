#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleIIIBootSector
//
//  Whether a 5.25-inch disk's first sector is Apple /// boot code. A disk
//  has no field for its machine, so the code is the evidence.
//
//  An Apple II loads the sector at $0800 and starts at its second byte. Its
//  first is the count of sectors to load, 1 on every Apple II disk. The
//  Apple /// loads it at $A000 and starts at the first byte.
//
////////////////////////////////////////////////////////////////////////////////

enum class BootSectorKind
{
    Other,
    AppleIII,   // Apple /// code that isn't the SOS loader
    Sos,
};


class AppleIIIBootSector
{
public:
    static BootSectorKind  GetKind (std::span<const Byte> sector);

private:
    static bool            IsStore (Byte op);
    static bool            IsLoad  (Byte op);
};
