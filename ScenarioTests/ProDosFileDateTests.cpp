#include "Pch.h"

#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "AssetBootstrap.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileDateTests
//
//  A program saved in ProDOS's BASIC, and its date in CATALOG, on a machine
//  with the ThunderClock card, the no-slot clock, or both. Each clock is set to
//  a fixed time.
//
//  ProDOS works out the year for a ThunderClock from the month, day, and
//  weekday, with a table of a few years. The years a version doesn't have come
//  out wrong, so each test sets a year its version has. The no-slot clock's
//  driver reads the year from the clock.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProDosFileDateTests)
{
public:

    static constexpr int           kSlot6         = 6;
    static constexpr int           kDrive1        = 0;
    static constexpr int           kCardSlot      = 4;
    static constexpr const char *  kpszFile       = "DATED";
    static constexpr const char *  kpszBasic      = "BASIC.SYSTEM";
    static constexpr const char *  kpszQuit       = "QUIT.SYSTEM";
    static constexpr const char *  kpszUsersMenu  = "PLEASE SELECT ONE OF THE ABOVE";
    static constexpr Word          kDateTime      = 0xBF90;
    static constexpr Word          kProgram       = 0x0300;
    static constexpr int64_t       kSecondsPerDay = 24 * 60 * 60;
    static constexpr uint64_t      kCallCycles    = 3'000;

    enum class Clocks
    {
        ThunderClock,
        NoSlotClock,
        Both,
    };


    //  14:37 on a date, with its weekday.
    static HostTime MakeTime (int year, int month, int day)
    {
        HostTime  time;



        time.year   = year;
        time.month  = month;
        time.day    = day;
        time.hour   = 14;
        time.minute = 37;

        return HostClock::FromSeconds (HostClock::ToSeconds (time), 0);
    }


    static std::vector<Byte> SetStartupProgram (const std::vector<Byte> & image, const char * name)
    {
        std::vector<Byte>  started;



        AssertSucceeded (ProDosVolume (image).SetStartupProgram (FilePath::FromName (name), started));

        return started;
    }


    //  ProDOS 2.4.3 in DOS sector order, set to start BASIC.SYSTEM, or the
    //  no-slot clock's driver and then BASIC.SYSTEM. ProDOS runs the first
    //  system file in the directory, the driver runs the next one after it, and
    //  setting a startup program swaps it with the first.
    static std::vector<Byte> Make243Disk (bool runDriver)
    {
        std::wstring       path;
        std::string        error;
        std::ifstream      file;
        std::vector<Byte>  bytes;
        std::vector<Byte>  image;



        AssertSucceeded (AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, path, error));

        file.open (std::filesystem::path (path), std::ios::binary);
        Assert::IsTrue (file.is_open(), L"ProDOS 2.4.3 is on this machine");
        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());

        StockDisk800K::ToDosOrder (bytes, image);
        AssertSucceeded (CassoNscInstaller::Install (image));

        if (runDriver)
        {
            image = SetStartupProgram (image, kpszQuit);
        }

        image = SetStartupProgram (image, kpszBasic);

        if (runDriver)
        {
            image = SetStartupProgram (image, CassoNscInstaller::kpszFileName);
        }

        return image;
    }


    static std::vector<Byte> MakeUsersDisk (bool runDriver)
    {
        std::vector<Byte>  image = GuestSession::RequireProDosUsersDisk();



        if (runDriver)
        {
            AssertSucceeded (CassoNscInstaller::Install (image));
        }

        return image;
    }


    //  Puts the ThunderClock card in its slot in place of what the slot has,
    //  and 64K in a ][+.
    static void Configure (MachineConfig & config, bool isPlus, Clocks clocks)
    {
        if (isPlus)
        {
            InternalDevice  lc;

            lc.type = kpszLanguageCardDevice;
            config.internalDevices.push_back (lc);
        }

        if (clocks == Clocks::NoSlotClock)
        {
            return;
        }

        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == kCardSlot)
            {
                slot        = SlotConfig();
                slot.slot   = kCardSlot;
                slot.device = kpszThunderClockDevice;
                return;
            }
        }

        Assert::Fail (L"the machine has the card's slot");
    }


    static ThunderClockCard * FindCard (TestMachine & machine)
    {
        ThunderClockCard  * card = nullptr;



        for (const std::unique_ptr<MemoryDevice> & device : machine.GetOwnedDevices())
        {
            if (card == nullptr)
            {
                card = dynamic_cast<ThunderClockCard *> (device.get());
            }
        }

        return card;
    }


    static void Boot (TestMachine & machine, const std::vector<Byte> & image, Clocks clocks, const HostTime & time)
    {
        std::vector<std::string>  rows;
        uint64_t                  ran      = 0;
        bool                      isPrompt = false;



        if (clocks != Clocks::NoSlotClock)
        {
            ThunderClockCard  * card = FindCard (machine);

            Assert::IsNotNull (card, L"the machine has the ThunderClock card");
            card->SetTimeSource ([time] () { return time; });
        }

        if (clocks != Clocks::ThunderClock)
        {
            NoSlotClock  * clock = machine.GetMmu()->GetNoSlotClock();

            Assert::IsNotNull (clock, L"the machine has the no-slot clock");
            clock->SetTimeSource ([time] () { return time; });
        }

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "prodos.dsk", DiskFormat::Dsk, image));

        GuestSession::StartFromPowerOn (machine);
        ran = MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);
        IGNORE_RETURN_VALUE (ran, 0);

        //  The User's Disk starts a menu, where B is Applesoft BASIC.
        GuestSession::CollectRows (machine, rows);

        if (GuestSession::AnyRowContains (rows, kpszUsersMenu))
        {
            KeystrokeInjector::InjectKey (machine, 'B');
            ran = MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);
            IGNORE_RETURN_VALUE (ran, 0);
        }

        isPrompt = GuestSession::TryPageToPrompt (machine, rows);
        Log (rows);
        Assert::IsTrue (isPrompt, L"the disk boots to BASIC's prompt");
    }


    static void Log (const std::vector<std::string> & rows)
    {
        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }
    }


    //  Saves a program and returns its CATALOG entry: its row, and the row
    //  below it, where a 40-column screen continues it.
    static std::string SaveAndCatalog (TestMachine & machine)
    {
        std::vector<std::string>  rows;
        std::string               entry;



        rows = GuestSession::TypeAndCollect (machine, "NEW");
        rows = GuestSession::TypeAndCollect (machine, "10 PRINT 1");
        rows = GuestSession::TypeAndCollect (machine, std::string ("SAVE ") + kpszFile);
        rows = GuestSession::TypeAndCollect (machine, "CATALOG");
        Log (rows);

        for (size_t i = 0; i + 1 < rows.size(); i++)
        {
            if (rows[i].find (std::string (kpszFile) + " ") != std::string::npos && rows[i].find ("SAVE") == std::string::npos)
            {
                entry = rows[i] + rows[i + 1];
            }
        }

        Assert::IsFalse (entry.empty(), L"CATALOG lists the program");
        return entry;
    }


    static void AssertDated (const char * machineId, Clocks clocks, const std::vector<Byte> & image, const HostTime & time, const char * date)
    {
        TestMachine  machine (machineId, [&] (MachineConfig & config) { Configure (config, std::string (machineId) == "Apple2Plus", clocks); });
        std::string  entry;



        Boot (machine, image, clocks, time);
        entry = SaveAndCatalog (machine);

        Assert::IsTrue (entry.find (date) != std::string::npos,
                        TextEncoding::NarrowToWide (std::format ("{} in: {}", date, entry)).c_str());
        Assert::IsTrue (entry.find ("14:37") != std::string::npos,
                        TextEncoding::NarrowToWide ("14:37 in: " + entry).c_str());
    }


    TEST_METHOD (Apple2Plus_ThunderClock_ProDos243)
    {
        AssertDated ("Apple2Plus", Clocks::ThunderClock, Make243Disk (false), MakeTime (2026, 12, 9), "9-DEC-26");
    }


    //  The ProDOS User's Disk has the years 1982 to 1987.
    TEST_METHOD (Apple2Plus_ThunderClock_UsersDisk)
    {
        AssertDated ("Apple2Plus", Clocks::ThunderClock, MakeUsersDisk (false), MakeTime (1985, 12, 9), "9-DEC-85");
    }


    TEST_METHOD (Apple2eEnhanced_ThunderClock_ProDos243)
    {
        AssertDated ("Apple2eEnhanced", Clocks::ThunderClock, Make243Disk (false), MakeTime (2026, 12, 9), "9-DEC-26");
    }


    TEST_METHOD (Apple2eEnhanced_NoSlotClock_ProDos243)
    {
        AssertDated ("Apple2eEnhanced", Clocks::NoSlotClock, Make243Disk (true), MakeTime (2026, 12, 9), "9-DEC-26");
    }


    TEST_METHOD (Apple2eEnhanced_NoSlotClock_UsersDisk)
    {
        AssertDated ("Apple2eEnhanced", Clocks::NoSlotClock, MakeUsersDisk (true), MakeTime (2026, 12, 9), "9-DEC-26");
    }


    //  With both, ProDOS reads the card, and CASSONSC.SYSTEM installs nothing.
    TEST_METHOD (Apple2eEnhanced_BothClocks_ProDos243)
    {
        AssertDated ("Apple2eEnhanced", Clocks::Both, Make243Disk (true), MakeTime (2026, 12, 9), "9-DEC-26");
    }


    //  Every day from 2023 through February 2028, the dates ProDOS 2.4.3's
    //  table covers, read with a GET_TIME call to the MLI.
    TEST_METHOD (Apple2Plus_ThunderClock_ProDos243YearsCovered)
    {
        constexpr Byte  kGetTime[] = { 0x20, 0x00, 0xBF, 0x82, 0x00, 0x00, 0x4C, 0x06, 0x03 };    // JSR MLI, GET_TIME, JMP to itself
        TestMachine     machine ("Apple2Plus", [&] (MachineConfig & config) { Configure (config, true, Clocks::ThunderClock); });
        HostTime        time    = MakeTime (2023, 1, 1);
        int64_t         first   = HostClock::ToSeconds (time);
        int64_t         last    = HostClock::ToSeconds (MakeTime (2028, 2, 29));
        int             days    = 0;



        Boot (machine, Make243Disk (false), Clocks::ThunderClock, time);
        FindCard (machine)->SetTimeSource ([&time] () { return time; });

        for (size_t i = 0; i < sizeof (kGetTime); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kProgram + i), kGetTime[i]);
        }

        for (int64_t seconds = first; seconds <= last; seconds += kSecondsPerDay)
        {
            std::vector<Byte>  stamp;
            int                expected = 0;



            time = HostClock::FromSeconds (seconds, 0);

            machine.GetCpu()->SetPC (kProgram);
            machine.GetRunner().RunCycles (kCallCycles);

            stamp    = GuestSession::GuestBytesAt (machine, kDateTime, 4);
            expected = ((time.year % 100) << 9) | (time.month << 5) | time.day;

            Assert::AreEqual (expected, stamp[0] | (stamp[1] << 8),
                              TextEncoding::NarrowToWide (std::format ("{}-{}-{}", time.year, time.month, time.day)).c_str());
            Assert::AreEqual (time.minute, (int) stamp[2]);
            Assert::AreEqual (time.hour,   (int) stamp[3]);
            days++;
        }

        Assert::IsTrue (days > 0, L"at least one day was checked");
    }
};
