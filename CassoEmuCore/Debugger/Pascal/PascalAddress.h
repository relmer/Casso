#pragma once

#include "Pch.h"
#include "Debugger/DebugAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeAddress
//
//  The address of a byte of a segment in memory. On the Apple II it is a 16-bit
//  address. On the Apple ///, bits 16 to 23 are the extension byte that the
//  interpreter has beside the address, which selects a pair of banks.
//
////////////////////////////////////////////////////////////////////////////////

using PCodeAddress = uint32_t;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAddress
//
//  The Apple ///'s extended addresses. An extension byte of $80 plus n selects
//  bank n for the addresses below $8000 and bank n + 1 for the ones above, and
//  the first byte of a bank is where the 6502 has $2000.
//
////////////////////////////////////////////////////////////////////////////////

class PascalAddress
{
public:
    static PCodeAddress  Make         (Byte extension, Word address) { return ((PCodeAddress) extension << kExtensionShift) | address; }
    static Byte          GetExtension (PCodeAddress address)         { return (Byte) (address >> kExtensionShift); }

    //  The address in the memory it is in: a bank's, or the CPU's view without
    //  an extension byte.
    static DebugAddress  GetDebugAddress (PCodeAddress address);

    //  A number that is equal for the two extended addresses of a byte, and the
    //  one for an address the 6502 uses. An address outside the banks has a
    //  number that no extended address has.
    static uint32_t      GetPlace (PCodeAddress address);
    static uint32_t      GetPlace (const DebugAddress & mapped);

    //  `$1234`, or `BANK3:$4567` on the Apple ///.
    static std::string   Format   (PCodeAddress address);

private:
    static constexpr int       kExtensionShift = 16;
    static constexpr Byte      kBankMask       = 0x0F;
    static constexpr uint32_t  kBankBytes      = 0x8000;
    static constexpr uint32_t  kNoPlace        = 0xFFFF0000;
};
