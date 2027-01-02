#include "Pch.h"

#include "Devices/Disk/AppleIIIBootSector.h"
#include "Machines/Apple2/Common/ProDosStartup.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleIIIBootSector::GetKind
//
//  The scan reads each byte as an opcode, so it finds the absolute addresses
//  of most instructions in the first kScanBytes. Code that isn't the SOS
//  loader is an Apple ///'s when it has kMinAddresses in $A000 to $A1FF, or a
//  store to the environment register at $FFDF, which is ROM on an Apple II,
//  and no address in $0800 to $08FF.
//
//  A sector that begins with 1 is an Apple II's, even when the text after
//  its code has bytes that read as $A0xx addresses.
//
////////////////////////////////////////////////////////////////////////////////

BootSectorKind AppleIIIBootSector::GetKind (std::span<const Byte> sector)
{
    constexpr size_t  kScanBytes     = 64;
    constexpr Byte    kSectorCount   = 0x01;
    constexpr Byte    kJsr           = 0x20;
    constexpr Byte    kJmp           = 0x4C;
    constexpr Byte    kAppleIIIFirst = 0xA0;
    constexpr Byte    kAppleIIILast  = 0xA1;
    constexpr Byte    kAppleIIPage   = 0x08;
    constexpr Word    kEnvironment   = 0xFFDF;
    constexpr int     kMinAddresses  = 2;
    BootSectorKind    kind           = BootSectorKind::Other;
    int               appleIII       = 0;
    int               appleII        = 0;
    bool              hasEnvironment = false;



    if (ProDosStartup::IsSosLoader (sector))
    {
        return BootSectorKind::Sos;
    }

    if (sector.size() < kScanBytes || sector[0] == kSectorCount)
    {
        return kind;
    }

    for (size_t at = 0; at + 2 < kScanBytes; at++)
    {
        Byte  op      = sector[at];
        Byte  high    = sector[at + 2];
        Word  address = (Word) (sector[at + 1] | (high << 8));

        if (op != kJsr && op != kJmp && !IsLoad (op) && !IsStore (op))
        {
            continue;
        }

        appleIII       += (high >= kAppleIIIFirst && high <= kAppleIIILast) ? 1 : 0;
        appleII        += (high == kAppleIIPage) ? 1 : 0;
        hasEnvironment  = hasEnvironment || (IsStore (op) && address == kEnvironment);
    }

    if (appleII == 0 && (hasEnvironment || appleIII >= kMinAddresses))
    {
        kind = BootSectorKind::AppleIII;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleIIIBootSector::IsStore
//
////////////////////////////////////////////////////////////////////////////////

bool AppleIIIBootSector::IsStore (Byte op)
{
    constexpr Byte  kStaAbsolute  = 0x8D;
    constexpr Byte  kStaAbsoluteX = 0x9D;
    constexpr Byte  kStaAbsoluteY = 0x99;



    return op == kStaAbsolute || op == kStaAbsoluteX || op == kStaAbsoluteY;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleIIIBootSector::IsLoad
//
////////////////////////////////////////////////////////////////////////////////

bool AppleIIIBootSector::IsLoad (Byte op)
{
    constexpr Byte  kLdaAbsolute  = 0xAD;
    constexpr Byte  kLdaAbsoluteX = 0xBD;
    constexpr Byte  kLdaAbsoluteY = 0xB9;



    return op == kLdaAbsolute || op == kLdaAbsoluteX || op == kLdaAbsoluteY;
}
