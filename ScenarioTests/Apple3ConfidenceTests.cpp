#include "Pch.h"

#include "Apple3Guest.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ConfidenceTests
//
//  Apple's Confidence Program run headless from a copy of its disk in memory:
//  its Machine Configuration screen, its Memory Test, and its disk tests on
//  the built-in drive and three external drives.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3ConfidenceTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr int           kSecondsPerStep      = 20;
    static constexpr int           kSecondsForDiskTests = 90;
    static constexpr const char *  kpszMenuReady        = "RETURN to accept";


    static void BootToMenu (TestMachine & machine)
    {
        Guest::MountBytes    (machine, Guest::kDrive1, "confidence.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (Guest::kpszConfidence));
        Guest::RequireScreen (machine, kpszMenuReady);
    }


    //  Moves down two items and accepts it.
    static void ChooseThirdItem (TestMachine & machine)
    {
        Guest::PressSpecial (machine, AppleSpecialKey::Down);
        Guest::PressSpecial (machine, AppleSpecialKey::Down);
        Guest::Type         (machine, "\r");
    }


    //  The disk in a drive as a WOZ image, which has the tracks as they were
    //  written.
    static std::vector<Byte> GetWozBytes (TestMachine & machine, int drive)
    {
        std::vector<Byte>  bytes;
        DiskImage        * image = machine.GetDiskStore().GetImage (Guest::kDiskSlot, drive);
        HRESULT            hr    = S_OK;



        image->SetSourceFormat (DiskFormat::Woz);

        hr = image->Serialize (bytes);
        AssertSucceeded (hr, L"the disk serializes");

        return bytes;
    }


    static void CheckScreenHas (TestMachine & machine, const std::string & text)
    {
        Assert::IsTrue (Guest::GetScreenText (machine).find (text) != std::string::npos, Guest::GetScreenLine (machine).c_str());
    }


    //  The Machine Configuration screen: the memory size, the drive online,
    //  and every interrupt source checked.
    static void CheckMachineConfiguration (uint32_t memoryK)
    {
        TestMachine  machine ("Apple3", [memoryK] (MachineConfig & config) { config.memoryK = memoryK; });



        BootToMenu           (machine);
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "ESCAPE to exit");

        CheckScreenHas (machine, std::format ("Memory Map good for: {}K", memoryK));
        CheckScreenHas (machine, "Online          [*]");
        CheckScreenHas (machine, "D.6522      [*]     [*]     [*]     [*]     [*]     [*]");
        CheckScreenHas (machine, "E.6522      [*]     [*]     [*]     [*]     [*]     [*]");
        CheckScreenHas (machine, "IRQ  [*]        I/O NMI  [*]           ACIA  [*]");
    }


    TEST_METHOD (ConfidenceProgram_MachineConfiguration_128K)
    {
        CheckMachineConfiguration (128);
    }


    TEST_METHOD (ConfidenceProgram_MachineConfiguration_256K)
    {
        CheckMachineConfiguration (256);
    }


    //  The Memory Test on 128K: three passes with no mark in the rows of banks
    //  0 to 2.
    TEST_METHOD (ConfidenceProgram_MemoryTestPasses)
    {
        TestMachine  machine ("Apple3");
        std::string  screen;



        BootToMenu           (machine);
        Guest::PressSpecial  (machine, AppleSpecialKey::Down);
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "Pass:      3");

        screen = Guest::GetScreenText (machine);

        for (const char * row : { "\n 64   0", "\n 96   1", "\n128   2" })
        {
            size_t       at   = screen.find (row);
            std::string  rest = (at != std::string::npos) ? screen.substr (at + strlen (row), Apple3TextCells::kColumns * 2 - strlen (row) + 1) : std::string ("missing");



            Assert::IsTrue (rest.find_first_not_of (' ') == std::string::npos, Guest::GetScreenLine (machine).c_str());
        }
    }


    //  The program makes its external drive test diskette from a formatted
    //  disk, and the seek, read, write and align tests pass on the built-in
    //  drive and three external drives with a copy of it in each.
    TEST_METHOD (ConfidenceProgram_DiskTestsPassOnFourDrives)
    {
        TestMachine        machine ("Apple3", [] (MachineConfig & config) { config.externalDrives = 3; });
        std::vector<Byte>  testDiskette;



        BootToMenu        (machine);
        Guest::MountBytes (machine, Guest::kDrive2, "formatted.dsk", DiskFormat::Dsk, Guest::MakeBlankVolume ("FORMATTED"));

        //  Disk Tests, then Make Ext. Drive Test Diskette.
        ChooseThirdItem      (machine);
        Guest::RequireScreen (machine, "Make Ext. Drive Test Diskette", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsPerStep);
        ChooseThirdItem      (machine);
        Guest::RequireScreen (machine, "Insert a formatted diskette into drive 2", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsPerStep);
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "CONFIGURATION COMPLETE", kSecondsPerStep);
        Guest::RequireScreen (machine, "? for help", kSecondsPerStep);

        //  The same diskette in each external drive.
        testDiskette = GetWozBytes (machine, Guest::kDrive2);
        Guest::MountBytes (machine, Guest::kDrive3, "test3.woz", DiskFormat::Woz, testDiskette);
        Guest::MountBytes (machine, Guest::kDrive4, "test4.woz", DiskFormat::Woz, testDiskette);

        //  Back to the main menu, and into the Disk Test Menu again, whose first
        //  item is Seek/Read/Write/Align.
        Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
        Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
        Guest::RequireScreen (machine, "Machine Configuration", kSecondsPerStep);
        Guest::RequireScreen (machine, kpszMenuReady, kSecondsPerStep);
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "Seek/Read/Write/Align", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsPerStep);
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "Align           [", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsForDiskTests);

        CheckScreenHas (machine, "Online          [*]          [*]          [*]          [*]");
        CheckScreenHas (machine, "Test Diskette   [*]          [*]          [*]          [*]");
        CheckScreenHas (machine, "Seek            [*]          [*]          [*]          [*]");
        CheckScreenHas (machine, "Read            [*]          [*]          [*]          [*]");
        CheckScreenHas (machine, "Write           [*]          [*]          [*]          [*]");
        CheckScreenHas (machine, "Align           [*]          [*]          [*]          [*]");
    }
};
