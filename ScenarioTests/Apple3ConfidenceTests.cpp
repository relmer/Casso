#include "Pch.h"

#include "Apple3Guest.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3Screen.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ConfidenceTests
//
//  Apple's Confidence Program run headless from a copy of its disk in memory:
//  its Machine Configuration screen, its Memory Test, its disk tests on the
//  built-in drive and three external drives, its video screens, and its
//  Continuous Test, which repeats the first three. Its one check of the serial
//  port is the ACIA's interrupt, in Machine Configuration.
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


    //  Moves down to the item, the first of which is 0, and accepts it.
    static void ChooseItem (TestMachine & machine, int item)
    {
        for (int i = 0; i < item; i++)
        {
            Guest::PressSpecial (machine, AppleSpecialKey::Down);
        }

        Guest::Type (machine, "\r");
    }


    //  The Memory Test marks a bad page in its bank's row, so a good bank's row
    //  is empty.
    static void CheckMemoryRowsAreEmpty (TestMachine & machine)
    {
        std::string  screen = Guest::GetScreenText (machine);



        for (const char * row : { "\n 64   0", "\n 96   1", "\n128   2" })
        {
            size_t       at   = screen.find (row);
            std::string  rest = (at != std::string::npos) ? screen.substr (at + strlen (row), Apple3TextCells::kColumns * 2 - strlen (row) + 1) : std::string ("missing");



            Assert::IsTrue (rest.find_first_not_of (' ') == std::string::npos, Guest::GetScreenLine (machine).c_str());
        }
    }


    //  The color of every dot on the screen.
    static std::vector<Byte> GetColors (TestMachine & machine)
    {
        std::unique_ptr<Apple3Screen>  screen = std::make_unique<Apple3Screen>();
        std::vector<Byte>              colors;



        machine.GetApple3()->GetVideo().Render (*screen);

        for (int y = 0; y < Apple3Screen::kHeight; y++)
        {
            for (int x = 0; x < Apple3Screen::kWidth; x++)
            {
                colors.push_back (screen->Get (x, y));
            }
        }

        return colors;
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



        BootToMenu              (machine);
        ChooseItem              (machine, 1);
        Guest::RequireScreen    (machine, "Pass:      3");
        CheckMemoryRowsAreEmpty (machine);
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
        ChooseItem           (machine, 2);
        Guest::RequireScreen (machine, "Make Ext. Drive Test Diskette", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsPerStep);
        ChooseItem           (machine, 2);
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


    //  The Disk Switch test on two drives. The program finds that a disk was
    //  taken out by its write protect sensor, and that another was put in by
    //  the disk switch.
    TEST_METHOD (ConfidenceProgram_DiskSwitchTestPasses)
    {
        constexpr int      kSecondsOut = 1;
        std::vector<Byte>  confidence  = GuestSession::RequireRepoImage (Guest::kpszConfidence);
        std::vector<Byte>  formatted   = Guest::MakeBlankVolume ("FORMATTED");
        TestMachine        machine ("Apple3");



        BootToMenu           (machine);
        Guest::MountBytes    (machine, Guest::kDrive2, "formatted.dsk", DiskFormat::Dsk, formatted);
        ChooseItem           (machine, 2);
        Guest::RequireScreen (machine, "Disk Switch", kSecondsPerStep);
        Guest::RequireScreen (machine, "ESCAPE to exit", kSecondsPerStep);
        ChooseItem           (machine, 1);
        Guest::RequireScreen (machine, "slowly remove diskette", kSecondsPerStep);

        machine.GetDiskStore().Eject    (Guest::kDiskSlot, Guest::kDrive1);
        Guest::RequireScreen            (machine, "Now re-insert diskette", kSecondsPerStep);
        machine.GetRunner().RunCycles   (Guest::kTicksPerSecond * kSecondsOut);
        Guest::MountBytes               (machine, Guest::kDrive1, "confidence.dsk", DiskFormat::Dsk, confidence);
        Guest::RequireScreen            (machine, "Disk Switch     [*]", kSecondsPerStep);
        Guest::RequireScreen            (machine, "slowly remove diskette", kSecondsPerStep);

        machine.GetDiskStore().Eject    (Guest::kDiskSlot, Guest::kDrive2);
        Guest::RequireScreen            (machine, "Now re-insert diskette", kSecondsPerStep);
        machine.GetRunner().RunCycles   (Guest::kTicksPerSecond * kSecondsOut);
        Guest::MountBytes               (machine, Guest::kDrive2, "formatted.dsk", DiskFormat::Dsk, formatted);
        Guest::RequireScreen            (machine, "Disk Switch     [*]          [*]", kSecondsPerStep);
    }


    //  The ten video screens. The first eight are a picture on page 1 and on
    //  page 2 of each graphics mode: the same dots on both, in other colors in
    //  the second mode. The ninth is a color bar. The tenth has the 16 colors in
    //  order, four across, with a label in each.
    TEST_METHOD (ConfidenceProgram_VideoTests)
    {
        constexpr int                   kScreens     = 10;
        constexpr int                   kSecondsShow = 6;
        constexpr int                   kColorHires  = 2;
        constexpr int                   kTilesAcross = 4;
        constexpr int                   kTileWidth   = Apple3Screen::kWidth / kTilesAcross;
        constexpr int                   kTileHeight  = Apple3Screen::kHeight / kTilesAcross;
        constexpr int                   kTileInset   = 4;
        TestMachine                     machine ("Apple3");
        std::vector<std::vector<Byte>>  screens;



        BootToMenu (machine);
        ChooseItem (machine, 3);

        for (int i = 1; i <= kScreens; i++)
        {
            Guest::RequireScreen (machine, std::format ("(Video Test {} of {})", i, kScreens), kSecondsPerStep);
            Guest::Type          (machine, "\r");
            machine.GetRunner().RunCycles (Guest::kTicksPerSecond * kSecondsShow);
            screens.push_back    (GetColors (machine));
            Guest::Type          (machine, "\r");
        }

        Guest::RequireScreen (machine, "End of Video Tests", kSecondsPerStep);

        for (int page1 : { 0, 4, 6 })
        {
            Assert::IsTrue (std::set<Byte> (screens[page1].begin(), screens[page1].end()).size() > 1, std::format (L"screen {} has a picture", page1 + 1).c_str());
            Assert::IsTrue (screens[page1] == screens[page1 + 1], std::format (L"screen {} is the next one", page1 + 1).c_str());
        }

        //  Both have two colors, with the same dots in the first of them.
        for (size_t dot = 0; dot < screens[kColorHires].size(); dot++)
        {
            bool  isGround1 = screens[kColorHires][dot]     == screens[kColorHires][0];
            bool  isGround2 = screens[kColorHires + 1][dot] == screens[kColorHires + 1][0];

            Assert::AreEqual (isGround1, isGround2, L"280 by 192 in color");
        }

        Assert::AreEqual ((size_t) 16, std::set<Byte> (screens[8].begin(), screens[8].end()).size(), L"every color is in the color bar");

        for (int color = 0; color < 16; color++)
        {
            size_t  x = (size_t) (color % kTilesAcross) * kTileWidth  + kTileInset;
            size_t  y = (size_t) (color / kTilesAcross) * kTileHeight + kTileInset;

            Assert::AreEqual (color, (int) screens[9][y * Apple3Screen::kWidth + x], L"the color of a tile");
        }
    }


    //  Two passes of the Continuous Test with no sound: Machine Configuration,
    //  the Memory Test, and the disk test, one after another.
    TEST_METHOD (ConfidenceProgram_ContinuousTestPasses)
    {
        constexpr int  kPasses         = 2;
        constexpr int  kSecondsPerPart = 40;
        TestMachine    machine ("Apple3");



        BootToMenu           (machine);
        ChooseItem           (machine, 4);
        Guest::RequireScreen (machine, "Turn Sound ON?", kSecondsPerStep);
        Guest::Type          (machine, "N");

        for (int pass = 1; pass <= kPasses; pass++)
        {
            std::string  title = std::format ("Pass:{:7}", pass);



            Guest::RequireScreen (machine, "Machine Configuration                                               " + title, kSecondsPerPart);
            Guest::RequireScreen (machine, "E.6522      [*]     [*]     [*]     [*]     [*]     [*]", kSecondsPerStep);
            Guest::RequireScreen (machine, "IRQ  [*]        I/O NMI  [*]           ACIA  [*]", kSecondsPerStep);

            Guest::RequireScreen (machine, "Memory Test                                                         " + title, kSecondsPerPart);
            Guest::RequireScreen (machine, "Testing Indirect Addressing", kSecondsPerStep);

            while (Guest::GetScreenText (machine).find ("\n128   2") != std::string::npos)
            {
                CheckMemoryRowsAreEmpty (machine);
                machine.GetRunner().RunCycles (Guest::kTicksPerSecond / 4);
            }

            Guest::RequireScreen (machine, "Seek/Read/Write/Align Disk Test                                     " + title, kSecondsPerPart);
            Guest::RequireScreen (machine, "Align           [*]", kSecondsPerPart);

            for (const char * test : { "Online          [*]", "Seek            [*]", "Read            [*]", "Write           [*]" })
            {
                CheckScreenHas (machine, test);
            }
        }
    }
};
