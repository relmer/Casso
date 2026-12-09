#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller
//
//  Puts CASSONSC.SYSTEM, the no-slot clock driver for ProDOS 8, on a ProDOS
//  volume image. The driver is a system file ahead of BASIC.SYSTEM, so ProDOS
//  runs it first and it then runs the next system file.
//
//  The stock ProDOS 2.4.3 disk is changed only when its bytes match the hash
//  the asset catalog pins. The hash comparison skips any other copy.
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

    static std::string      GetSource       ();
    static HRESULT          Assemble        (std::vector<Byte> & outBytes, size_t & outResidentBytes, std::string & outErrors);
    //  `image` is a 140K disk in DOS sector order, as ProDosVolume reads one.
    static HRESULT          Install         (std::vector<Byte> & image);
    //  `original` and `outPatched` are in ProDOS sector order, as the .po file is.
    static StockDiskAction  PatchStockDisk  (const std::vector<Byte> & original, const std::string & pinnedSha256, std::vector<Byte> & outPatched);
    static void             ToProDosOrder   (const std::vector<Byte> & dosOrder, std::vector<Byte> & outProDosOrder);
};
