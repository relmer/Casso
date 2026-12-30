#pragma once

#include "Pch.h"

#include "Apple2EmulationLanguage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationImage
//
//  What Apple's Apple II Emulation disk puts in an Apple ///'s memory before
//  it sets the lockout, read from the disk's image with no boot: the Apple II
//  ROM for a language at $D000-$FFFF, the firmware for the built-in drive and
//  the emulated serial or communications card at $C500-$C7FF, and the
//  Apple II character set.
//
//  The disk has no file system. Its loader is the first blocks, with the
//  saved configuration and the tables for it in the loader's fifth page, and
//  the loader copies whole pages from fixed places on the disk. The same
//  pages are copied here, and the firmware is patched from the configuration
//  as the loader patches it.
//
////////////////////////////////////////////////////////////////////////////////

class Apple2EmulationImage
{
public:
    static constexpr size_t  kDiskBytes     = 143360;
    static constexpr Word    kFirmwareBase  = 0xC500;
    static constexpr size_t  kFirmwareBytes = 0x0300;
    static constexpr Word    kRomBase       = 0xD000;
    static constexpr size_t  kRomBytes      = 0x3000;
    static constexpr size_t  kGlyphBytes    = 0x0400;

    //  `disk` is a 140K image in DOS 3.3 sector order. Fails with
    //  ERROR_INVALID_DATA for an image that is not the Apple II Emulation
    //  disk, and with E_INVALIDARG for no language.
    HRESULT                Load        (std::span<const Byte> disk, Apple2EmulationLanguage language);

    bool                   IsLoaded    () const { return !m_rom.empty(); }
    std::span<const Byte>  GetFirmware () const { return m_firmware; }
    std::span<const Byte>  GetRom      () const { return m_rom; }
    std::span<const Byte>  GetGlyphs   () const { return m_glyphs; }

private:
    static std::vector<Byte>  ReadInBlockOrder (std::span<const Byte> disk);
    static void               PatchFirmware    (std::span<const Byte> loader, std::vector<Byte> & firmware);

    std::vector<Byte>  m_firmware;
    std::vector<Byte>  m_rom;
    std::vector<Byte>  m_glyphs;
};
