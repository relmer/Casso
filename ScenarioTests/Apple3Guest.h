#pragma once

#include "EmuTests/TestMachine.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest
//
//  Drives an Apple /// guest headless for the scenario tests: its screen as
//  text, waits that end when a text is on the screen, typing at the rate the
//  guest takes keys, and disks from memory.
//
//  A boot from a floppy takes 20 to 40 seconds of emulated time, most of the
//  time of a test. A Boot is a machine's state at its prompt with the disk it
//  started from. A test class boots once, and each test loads that state
//  into a new machine of the same configuration.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3Guest
{
public:

    using Configure = std::function<void (MachineConfig &)>;

    struct Boot
    {
        std::vector<Byte>  disk;
        std::vector<Byte>  state;
    };

    static constexpr uint64_t      kTicksPerSecond   = 2040968;
    static constexpr int           kDiskSlot         = 6;
    static constexpr int           kDrive1           = 0;
    static constexpr int           kDrive2           = 1;
    static constexpr int           kDrive3           = 2;
    static constexpr int           kDrive4           = 3;
    static constexpr size_t        kDiskBytes        = 143360;
    static constexpr int           kSecondsToPrompt  = 60;
    static constexpr const char *  kpszBusinessBasic = "Disks/Apple/apple3-business-basic.dsk";
    static constexpr const char *  kpszConfidence    = "Disks/Apple/apple3-confidence-test.dsk";

    static std::string        GetScreenText          (TestMachine & machine);
    static std::wstring       GetScreenLine          (TestMachine & machine);

    static bool               RunUntilScreenHas      (TestMachine & machine, const std::string & text, int seconds);
    static void               RequireScreen          (TestMachine & machine, const std::string & text, int seconds = kSecondsToPrompt);
    static void               RequireRowIsUsed       (TestMachine & machine, int row, int seconds);

    static void               Type                   (TestMachine & machine, const std::string & text);
    static void               PressSpecial           (TestMachine & machine, AppleSpecialKey key);
    static void               RunCommand             (TestMachine & machine, const std::string & command, int seconds = 20);

    static void               MountBytes             (TestMachine & machine, int drive, const std::string & name, DiskFormat format, const std::vector<Byte> & bytes);
    static std::vector<Byte>  GetDiskBytes           (TestMachine & machine, int drive);
    static std::vector<Byte>  MakeBlankVolume        (const std::string & name);
    static std::vector<Byte>  MakeBasicWithNoStartup ();
    static std::vector<Byte>  RemoveFile             (const std::vector<Byte> & disk, const std::string & name);

    static Boot               MakeBoot               (const Configure & configure, const std::vector<Byte> & disk, const std::string & prompt);
    static void               LoadBoot               (TestMachine & machine, const Boot & boot);
};
