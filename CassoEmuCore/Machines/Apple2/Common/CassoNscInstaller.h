#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/VolumeTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller
//
//  Puts CASSONSC.SYSTEM, the no-slot clock driver for ProDOS 8, on a ProDOS
//  volume image. The driver is a system file ahead of BASIC.SYSTEM, so ProDOS
//  runs it first and it then runs the next system file.
//
//  A stock ProDOS disk is changed only when its bytes match the hash the asset
//  catalog pins. The hash comparison skips any other copy.
//
////////////////////////////////////////////////////////////////////////////////

class CassoNscInstaller
{
public:
    enum class StockDiskAction
    {
        Skip,
        Install,
        Failed
    };

    static constexpr const char *  kpszFileName         = "CASSONSC.SYSTEM";
    static constexpr size_t        kMaxResidentBytes    = 125;
    static constexpr Word          kLoadAddress         = 0x2000;
    static constexpr Byte          kUnlockedAccess      = 0xE3;   // the access a new ProDOS file has
    static constexpr Byte          kLockedAccess        = 0x21;   // read and backup, the access BASIC.SYSTEM's LOCK sets

    static std::string      GetSource       ();
    static HRESULT          Assemble        (std::vector<Byte> & outBytes, size_t & outResidentBytes, std::string & outErrors);
    //  `image` is a 140K disk in DOS sector order, as ProDosVolume reads one.
    static HRESULT          Install         (std::vector<Byte> & image);
    static HRESULT          Install         (std::vector<Byte> & image, const SYSTEMTIME & when);
    //  `original` and `outPatched` are in the file's sector order: ProDOS order
    //  for a .po file, DOS order for a .dsk file.
    static StockDiskAction  PatchStockDisk  (const std::vector<Byte> & original, const std::string & pinnedSha256, bool isProDosOrder, std::vector<Byte> & outPatched);
    static void             ToProDosOrder   (const std::vector<Byte> & dosOrder, std::vector<Byte> & outProDosOrder);

private:
    static constexpr Byte  kTypeHidden = 0x06;   // BIN, which ProDOS does not start at boot

    static bool  IsSystemProgram (const FileEntry & entry);
};
