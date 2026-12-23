#include "Pch.h"

#include "GuestProgramRig.h"
#include "ProDosMliGuest.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/NoSlotClock.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosGuestTests
//
//  ProDOS 1.1.1 on each kind of machine: the no-slot clock's driver, the RAM
//  disks, the ][+'s Language Card, and a volume with a deleted system file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProDosGuestTests)
{
public:

    static constexpr int   kRamSlot   = MemoryExpansionCard::kApple2cSlot;
    static constexpr int   kMemoryKB  = 1024;
    static constexpr Byte  kClockBit  = 0x01;
    static constexpr Byte  kGuestFile = 1;


    //  2026-12-09 14:37 as ProDOS stores it: (year << 9) | (month << 5) | day,
    //  low byte first, then the minute and the hour.
    static HostTime MakeFixedTime()
    {
        HostTime  time;



        time.year   = 2026;
        time.month  = 12;
        time.day    = 9;
        time.hour   = 14;
        time.minute = 37;
        time.second = 5;

        return time;
    }


    static std::vector<Byte> MakeVolumeWithDriver (bool hasKernel = true)
    {
        std::vector<Byte>  volume = ProDosMliGuest::MakeVolume ({ { "FIRST.SYSTEM", kGuestFile } }, hasKernel);



        AssertSucceeded (CassoNscInstaller::Install (volume));

        return volume;
    }


    static void SetFixedTime (TestMachine & machine)
    {
        NoSlotClock  * clock = machine.GetMmu()->GetNoSlotClock();



        Assert::IsNotNull (clock, L"the machine has a no-slot clock");
        clock->SetTimeSource ([] () { return MakeFixedTime(); });
    }


    //  The driver ran the next system file, and GET_TIME puts the clock's date
    //  in the global page.
    static void AssertDated (TestMachine & machine, Byte started)
    {
        const std::vector<Byte>  kExpected = { 0x89, 0x35, 37, 14 };



        Assert::AreEqual (kGuestFile, started, L"the driver runs the next system file");
        Assert::AreEqual (kClockBit, static_cast<Byte> (machine.GetMemoryBus().ReadByte (ProDosMliGuest::kMachId) & kClockBit), L"MACHID indicates a clock");

        ProDosMliGuest::Poke (machine, ProDosMliGuest::kDateTime, { 0, 0, 0, 0 });
        Assert::AreEqual (Byte (0), ProDosMliGuest::Call (machine, ProDosMliGuest::kGetTime, {}), L"GET_TIME returns no error");
        Assert::IsTrue (GuestSession::GuestBytesAt (machine, ProDosMliGuest::kDateTime, kExpected.size()) == kExpected, L"the date and time are the clock's");
    }


    //  The driver ran the next system file, and there is no date.
    static void AssertNotDated (TestMachine & machine)
    {
        const std::vector<Byte>  kNoDate = { 0, 0, 0, 0 };



        Assert::AreEqual (kGuestFile, ProDosMliGuest::Boot (machine), L"the driver runs the next system file");
        Assert::AreEqual (Byte (0), static_cast<Byte> (machine.GetMemoryBus().ReadByte (ProDosMliGuest::kMachId) & kClockBit), L"MACHID indicates no clock");
        Assert::AreEqual (Byte (0), ProDosMliGuest::Call (machine, ProDosMliGuest::kGetTime, {}), L"GET_TIME returns no error");
        Assert::IsTrue (GuestSession::GuestBytesAt (machine, ProDosMliGuest::kDateTime, kNoDate.size()) == kNoDate, L"the date and time are zero");
    }


    TEST_METHOD (Apple2e_ProDosReadsTheClock)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, "Apple2e", MakeVolumeWithDriver());



        SetFixedTime (*machine);
        AssertDated  (*machine, ProDosMliGuest::Boot (*machine));
    }


    //  The //c and the //c Plus have no slot for a hard disk card, so ProDOS
    //  starts from the RAM disk of their memory expansion.
    static void AssertDatedFromTheRamDisk (const char * modelId)
    {
        TestMachine  machine (modelId, TestMachine::Video::Timed, [] (MachineConfig & config) { config.memoryExpansionKB = kMemoryKB; });



        SetFixedTime                     (machine);
        ProDosMliGuest::RunUntilRomBasic (machine);
        ProDosMliGuest::WriteRamDisk     (machine, kRamSlot, MakeVolumeWithDriver (false));
        ProDosMliGuest::StartKernel      (machine, kRamSlot);
        AssertDated                      (machine, ProDosMliGuest::RunUntilStarted (machine));
    }


    TEST_METHOD (Apple2c_ProDosReadsTheClock)
    {
        AssertDatedFromTheRamDisk ("Apple2c");
    }


    //  With the processor at 4 MHz.
    TEST_METHOD (Apple2cPlus_ProDosReadsTheClock)
    {
        AssertDatedFromTheRamDisk ("Apple2cPlus");
    }


    //  A floppy with BASIC.SYSTEM and a STARTUP program. ProDOS calls the clock
    //  driver on each MLI call, so the program's file calls put the clock's
    //  date in the global page.
    static void AssertDatedFromAFloppy (const char * modelId)
    {
        const std::vector<Byte>  kExpected = { 0x89, 0x35, 37, 14 };
        std::vector<Byte>        image     = GuestProgramRig::MakeProDosDisk();
        TestMachine              machine (modelId, TestMachine::Video::Timed);



        GuestProgramRig::WriteProDosBasic (image, "STARTUP", std::format ("10 PRINT CHR$(4)\"CATALOG\"\n"
                                                                          "20 {}\n", GuestProgramRig::kSign));
        AssertSucceeded (CassoNscInstaller::Install (image));

        SetFixedTime                    (machine);
        GuestSession::Mount             (machine, image);
        GuestProgramRig::RunUntilSigned (machine, L"the driver runs BASIC.SYSTEM, which runs STARTUP");

        Assert::AreEqual (kClockBit, static_cast<Byte> (machine.GetMemoryBus().ReadByte (ProDosMliGuest::kMachId) & kClockBit), L"MACHID indicates a clock");
        Assert::IsTrue   (GuestSession::GuestBytesAt (machine, ProDosMliGuest::kDateTime, kExpected.size()) == kExpected, L"the date and time are the clock's");
    }


    TEST_METHOD (Apple2e_BasicFromAFloppy_HasTheClocksDate)
    {
        AssertDatedFromAFloppy ("Apple2eEnhanced");
    }


    TEST_METHOD (Apple2c_BasicFromAFloppy_HasTheClocksDate)
    {
        AssertDatedFromAFloppy ("Apple2c");
    }


    TEST_METHOD (Apple2PlusWithLanguageCard_BootsWithoutAClock)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, "Apple2Plus", MakeVolumeWithDriver());



        AssertNotDated (*machine);
    }


    TEST_METHOD (Apple2eWithClockOff_BootsWithoutAClock)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, "Apple2eEnhanced", MakeVolumeWithDriver(),
                                                                                     [] (MachineConfig & config) { config.noSlotClock = false; });



        Assert::IsNull (machine->GetMmu()->GetNoSlotClock(), L"the machine has no clock");
        AssertNotDated (*machine);
    }


    //  ProDOS lists the slot's RAM disk with its size, and a file on it has the
    //  same bytes after a reset.
    static void AssertRamDiskWorks (TestMachine & machine, int slot, int memoryKB)
    {
        using Guest = ProDosMliGuest;

        constexpr Byte           kNameLengthMask = 0x0F;
        constexpr Byte           kFullAccess     = 0xC3;
        constexpr Byte           kSeedling       = 1;
        constexpr size_t         kFileBytes      = 200;
        const std::string        volume          = std::format ("/RAM{}", slot);
        const std::vector<Byte>  infoList        = { 10, Guest::LowByte (Guest::kPath), Guest::HighByte (Guest::kPath), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        const std::vector<Byte>  createList      = { 7, Guest::LowByte (Guest::kPath), Guest::HighByte (Guest::kPath), kFullAccess, ProDosVolume::kTypeBinary, 0, 0, kSeedling, 0, 0, 0, 0 };
        std::vector<Byte>        contents (kFileBytes);
        std::vector<Byte>        bytes;



        std::iota (contents.begin(), contents.end(), Byte (1));

        Assert::IsTrue (Guest::IsDeviceListed (machine, slot), L"ProDOS lists the RAM disk");

        Assert::AreEqual (Byte (0), Guest::Call (machine, Guest::kOnLine, { 2, static_cast<Byte> (slot << 4), Guest::LowByte (Guest::kBuffer), Guest::HighByte (Guest::kBuffer) }), L"ON_LINE");
        bytes = GuestSession::GuestBytesAt (machine, Guest::kBuffer, volume.size());
        Assert::AreEqual (volume.size() - 1, static_cast<size_t> (bytes[0] & kNameLengthMask));
        Assert::AreEqual (volume.substr (1), std::string (bytes.begin() + 1, bytes.end()));

        Guest::PokePath (machine, volume);
        Assert::AreEqual (Byte (0), Guest::Call (machine, Guest::kGetFileInfo, infoList), L"GET_FILE_INFO on the volume");
        bytes = GuestSession::GuestBytesAt (machine, Guest::kParameters, infoList.size());
        Assert::AreEqual (memoryKB * 2, bytes[5] | (bytes[6] << 8), L"the volume's blocks");

        Guest::PokePath (machine, volume + "/FIRST");
        Assert::AreEqual (Byte (0), Guest::Call (machine, Guest::kCreate, createList), L"CREATE");
        Guest::Poke (machine, Guest::kBuffer, contents);
        CallOnFile  (machine, Guest::kWrite, kFileBytes);

        Guest::Reset (machine);

        Guest::PokePath (machine, volume + "/FIRST");
        Guest::Poke     (machine, Guest::kBuffer, std::vector<Byte> (kFileBytes, 0));
        CallOnFile      (machine, Guest::kRead, kFileBytes);
        Assert::IsTrue  (GuestSession::GuestBytesAt (machine, Guest::kBuffer, kFileBytes) == contents, L"the file has the bytes written before the reset");
    }


    //  Opens the file at the path in memory, reads or writes it, and closes it.
    static void CallOnFile (TestMachine & machine, Byte command, size_t count)
    {
        using Guest = ProDosMliGuest;

        constexpr Word  kReference = Guest::kParameters + 5;
        Byte            reference  = 0;



        Assert::AreEqual (Byte (0), Guest::Call (machine, Guest::kOpen, { 3, Guest::LowByte (Guest::kPath), Guest::HighByte (Guest::kPath), Guest::LowByte (Guest::kFileBuffer), Guest::HighByte (Guest::kFileBuffer), 0 }), L"OPEN");
        reference = machine.GetMemoryBus().ReadByte (kReference);

        Assert::AreEqual (Byte (0), Guest::Call (machine, command, { 4, reference, Guest::LowByte (Guest::kBuffer), Guest::HighByte (Guest::kBuffer), static_cast<Byte> (count), 0, 0, 0 }), L"READ or WRITE");
        Assert::AreEqual (Byte (0), Guest::Call (machine, Guest::kClose, { 1, reference }), L"CLOSE");
    }


    //  Casso's firmware on a slot card, with ProDOS booted from a hard disk.
    static void AssertSlotCardWorks (const char * modelId, int slot, int memoryKB)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, modelId, ProDosMliGuest::MakeVolume(), [slot, memoryKB] (MachineConfig & config)
        {
            SlotConfig  card;

            card.slot     = slot;
            card.device   = kpszMemoryExpansionDevice;
            card.memoryKB = memoryKB;
            config.slots.push_back (card);
        });



        Assert::AreEqual   (kGuestFile, ProDosMliGuest::Boot (*machine));
        AssertRamDiskWorks (*machine, slot, memoryKB);
    }


    TEST_METHOD (Apple2Plus_ProDosUsesTheRamDisk)
    {
        AssertSlotCardWorks ("Apple2Plus", kRamSlot, kMemoryKB);
    }


    //  The largest card, in another slot.
    TEST_METHOD (Apple2eEnhanced_ProDosUsesAn8MBRamDisk)
    {
        constexpr int  kSlot      = 5;
        constexpr int  kLargestKB = 8192;



        AssertSlotCardWorks ("Apple2eEnhanced", kSlot, kLargestKB);
    }


    //  The firmware in the ROM of the //c and the //c Plus. ProDOS starts as if
    //  it was read from the empty RAM disk, stops with its message that the
    //  volume has no system file, and its MLI is ready for calls.
    static void AssertBuiltInRamDiskWorks (const char * modelId)
    {
        TestMachine  machine (modelId, TestMachine::Video::Timed, [] (MachineConfig & config) { config.memoryExpansionKB = kMemoryKB; });



        ProDosMliGuest::RunUntilRomBasic (machine);
        ProDosMliGuest::StartKernel      (machine, kRamSlot);
        GuestRun::RunUntilText           (machine, "UNABLE", ProDosMliGuest::kBootCap, L"ProDOS finds no system file");
        AssertRamDiskWorks               (machine, kRamSlot, kMemoryKB);
    }


    TEST_METHOD (Apple2c_ProDosUsesA1024KRamDisk)
    {
        AssertBuiltInRamDiskWorks ("Apple2c");
    }


    TEST_METHOD (Apple2cPlus_ProDosUsesTheRamDisk)
    {
        AssertBuiltInRamDiskWorks ("Apple2cPlus");
    }


    //  The ][+'s ROM has no RAM under it, so ProDOS runs in the Language Card.
    TEST_METHOD (Apple2Plus_ProDosRunsInTheLanguageCard)
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, "Apple2Plus", ProDosMliGuest::MakeVolume());
        std::vector<Byte>             file    = ProDosMliGuest::MakeSystemFile (kGuestFile);



        Assert::IsNotNull (machine->GetRefs().languageCard);
        Assert::AreEqual  (kGuestFile, ProDosMliGuest::Boot (*machine));

        ProDosMliGuest::PokePath (*machine, "/GUEST/FIRST.SYSTEM");
        CallOnFile               (*machine, ProDosMliGuest::kRead, file.size());
        Assert::IsTrue (GuestSession::GuestBytesAt (*machine, ProDosMliGuest::kBuffer, file.size()) == file, L"a call reads a file");
    }


    //  ProDOS starts the first system file in the directory, and the next one
    //  once that file is deleted.
    TEST_METHOD (Boot_AfterASystemFileIsDeleted_StartsTheNextOne)
    {
        constexpr Byte     kFirst  = 1;
        constexpr Byte     kSecond = 2;
        std::vector<Byte>  volume  = ProDosMliGuest::MakeVolume ({ { "FIRST.SYSTEM", kFirst }, { "SECOND.SYSTEM", kSecond } });
        std::vector<Byte>  deleted;



        AssertSucceeded (ProDosVolume (volume).Delete (FilePath::Parse ("FIRST.SYSTEM"), deleted));

        for (const auto & [image, expected] : { std::pair (volume, kFirst), std::pair (deleted, kSecond) })
        {
            FakeDiskFileIo                io;
            std::unique_ptr<TestMachine>  machine = ProDosMliGuest::MakeHardDiskMachine (io, "Apple2eEnhanced", image);

            Assert::AreEqual (expected, ProDosMliGuest::Boot (*machine));
        }
    }
};



