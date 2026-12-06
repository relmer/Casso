#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkSettings.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices
//
//  The CassoLink disks offered by Write CassoLink disk to and Save CassoLink
//  disk image, in the order the dialog lists them. Each choice that doesn't
//  fit the connection or the drive is disabled, with the reason.
//
////////////////////////////////////////////////////////////////////////////////

class LinkDiskChoices
{
public:
    enum class Kind
    {
        AppleIIBoot,
        ProDosVirtualDrives,
        Apple3Boot,
    };

    //  Where the disk goes: an image file, or the disk in a linked 5.25"
    //  drive or block device.
    enum class Target
    {
        ImageFile,
        FloppyDrive,
        BlockDrive,
    };

    enum class Size
    {
        Disk525,        // 140K
        Disk35,         // 800K
    };

    struct Choice
    {
        Kind          kind        = Kind::AppleIIBoot;
        std::wstring  label;
        std::wstring  description;
        bool          enabled     = true;
        std::wstring  reason;       // why a disabled choice is disabled
    };

    static std::vector<Choice>  Build (LinkTransport transport, Target target);

    //  The index of the first enabled choice, or -1 when none is.
    static int   FindFirstEnabled (const std::vector<Choice> & choices);

    //  Whether the disk is made from a disk of the user's: ProDOS for the
    //  virtual drives disk, SOS for the Apple /// disk.
    static bool  NeedsUsersDisk   (Kind kind);

    //  The ProDOS disk's driver uses a 6551, for a serial port, a Wi-Fi
    //  modem or Casso's emulated serial port on TCP, or an Uthernet II.
    static bool  HasVirtualDrives (LinkTransport transport);

    //  The SOS disk's program uses the Apple ///'s serial port through
    //  .RS232: a serial cable, or a Wi-Fi modem connection, which accepts
    //  MAME's serial socket too.
    static bool  CanMakeSosDisk   (LinkTransport transport);

    //  An Apple /// boots from a 5.25" disk alone.
    static bool  CanBeSize        (Kind kind, Size size);

    static size_t  GetBlocks (Size size);

    //  The disk image types of the size, for a file picker's filter, and
    //  whether a path has one of them.
    static const wchar_t *  GetFilterLabel   (Size size);
    static const wchar_t *  GetFilterPattern (Size size);
    static bool             IsSizeExtension  (Size size, const std::wstring & path);
};
