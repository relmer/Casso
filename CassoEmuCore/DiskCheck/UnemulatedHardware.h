#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware
//
//  Whether a disk image needs hardware Casso doesn't emulate, found from the
//  image alone, so the boot check doesn't build or run a machine for it. The
//  reason is one of BootProbe's not-tested reasons.
//
//  Apple ///: the first sector is Apple /// boot code, which an Apple II
//  can't run. Apple IIgs: a ProDOS volume whose block 0 loads the PRODOS
//  file, and that file prints that GS/OS requires a IIgs.
//
//  A CP/M disk needs a Z-80 card, which Casso emulates, so the boot check
//  builds machines that have one for it. It is found here from a CP/M
//  directory on track 3, and CP/M's name in the system on tracks 0 to 2. The
//  CP/M for the Premium SoftCard IIe doesn't run on another Z-80 card.
//
////////////////////////////////////////////////////////////////////////////////

class UnemulatedHardware
{
public:
    //  The not-tested reason for the disk, as BootImage::GetDisk returns it;
    //  empty for any other disk, or one whose sectors can't be read.
    static std::string  Find (const std::vector<Byte> & disk, DiskFormat format);

    //  The same, for a sector image as VolumeImage::Load returns it.
    static std::string  FindInSectors (const std::vector<Byte> & sectors);

    //  Whether an image's first sector is Apple /// boot code: the SOS
    //  loader, or code that addresses $A000 to $A1FF, where the Apple ///
    //  loads it, and not $0800 to $08FF, where an Apple II loads it.
    static bool         IsAppleIIIBoot (const std::vector<Byte> & image, DiskFormat format);

    //  Whether the disk, as BootImage::GetDisk returns it, is a CP/M disk
    //  with its system; false for one whose sectors can't be read.
    static bool         IsCpmDisk (const std::vector<Byte> & disk, DiskFormat format);

    //  Whether a 5.25-inch sector image is a CP/M disk with its system.
    static bool         IsCpmSystem (const std::vector<Byte> & sectors);

    //  Whether the disk, as BootImage::GetDisk returns it, has the CP/M for
    //  the Premium SoftCard IIe; false for one whose sectors can't be read.
    static bool         IsPremiumSoftCardDisk (const std::vector<Byte> & disk, DiskFormat format);

    //  Whether a ProDOS volume boots the GS/OS loader, which stops on a
    //  machine that isn't a IIgs.
    static bool         IsGsOsBoot (const std::vector<Byte> & sectors);

private:
    static HRESULT  LoadSectors (const std::vector<Byte> & disk, DiskFormat format, std::vector<Byte> & outSectors);
    static bool     HasText     (std::span<const Byte> bytes, std::string_view text);

    static constexpr size_t  s_k525Bytes       = 143360;
    static constexpr size_t  s_kCpmSystemBytes = (size_t) CpmVolume::kDirectoryTrack * NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;
};
