#pragma once

#include "Pch.h"

struct LinkShimOptions;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDisk
//
//  The CassoLink ProDOS disk (FR-199): a ProDOS disk with the boot
//  blocks, PRODOS and BASIC.SYSTEM from the user's ProDOS disk, CASSOLINK,
//  the virtual drives' installer and driver (LinkProgram::BuildVirtualDrive),
//  and a STARTUP that runs it. It is a 140K 5.25-inch disk, or a larger
//  one, such as an 800K 3.5-inch disk, for a block device. Nothing of
//  ProDOS ships with Casso.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkProDosDisk
{
public:
    static constexpr const char *  kVolumeName    = "CASSOLINK";
    static constexpr const char *  kInstallerName = "CASSOLINK";
    static constexpr Byte          kBinaryType    = 0x06;
    static constexpr Byte          kBasicType     = 0xFC;

    static constexpr size_t  k140KBlocks = 280;

    //  usersDisk is a ProDOS disk image's file, of any size and format
    //  VolumeImage loads. A disk of k140KBlocks is in DOS 3.3 sector order,
    //  as a .dsk has it, and a larger one in ProDOS block order, as a .po
    //  has it. ERROR_FILE_NOT_FOUND when the user's disk lacks PRODOS or
    //  BASIC.SYSTEM. The driver is built for the options'
    //  connection; ERROR_INVALID_NETNAME for a W5100 with no address.
    static HRESULT  Make (const std::vector<Byte> & usersDisk,
                          const std::string       & usersPath,
                          const LinkShimOptions   & options,
                          size_t                    blocks,
                          std::vector<Byte>       & outImage);
};
