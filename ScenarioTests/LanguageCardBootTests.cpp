#include "Pch.h"

#include "AssetBootstrap.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Core/MachineConfig.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBootTests
//
//  The stock disks that use the Language Card, on the ][+, which ships with
//  it, and on a ][ with one added. ProDOS requires the card's 16K, and
//  DOS 3.3 loads the BASIC that isn't in the machine's ROM into it.
//
//  Scenario tests because they boot Apple's disks, which are fetched.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LanguageCardBootTests)
{
public:

    static constexpr uint64_t  kKeyCycles = 2'000'000ULL;
    static constexpr Byte      kReturn    = 0x0D;


    //  The ][+ with slot 0 empty.
    static void RemoveCard (MachineConfig & config)
    {
        std::erase_if (config.internalDevices, [] (const InternalDevice & device) { return device.type == kpszLanguageCardDevice; });
    }


    static void AddCard (MachineConfig & config)
    {
        config.internalDevices.push_back (InternalDevice { .type = kpszLanguageCardDevice });
    }


    //  ProDOS 2.4.3 in DOS sector order. The first test that needs it
    //  downloads it when it isn't on this machine.
    static std::vector<Byte> RequireProDos243Disk()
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

        return image;
    }


    static void PressKey (MachineHost & machine, Byte key)
    {
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, key, kKeyCycles));
        MachineIdle::RunUntilIdle (machine, GuestSession::kBootCycles);
    }


    static bool IsOnScreen (MachineHost & machine, const std::string & text)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (machine, rows);

        return GuestSession::AnyRowContains (rows, text);
    }


    //  PREFIX and CAT are BASIC.SYSTEM's commands.
    static void AssertAtBasicSystem (MachineHost & machine, const std::string & volume)
    {
        std::vector<std::string>  rows;



        Assert::IsTrue (GuestSession::IsAtBarePrompt (machine), L"BASIC's prompt");

        rows = GuestSession::TypeAndCollect (machine, "PREFIX");
        Assert::IsTrue (GuestSession::AnyRowIs (rows, volume + "/"), L"PREFIX prints the volume");

        rows = GuestSession::TypeAndCollect (machine, "CAT");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "BASIC.SYSTEM"), L"CAT lists the disk");
    }


    TEST_METHOD (Apple2Plus_ProDosUsersDisk_StartsBasic)
    {
        TestMachine  machine ("Apple2Plus");



        GuestSession::MountAndBoot (machine, GuestSession::RequireProDosUsersDisk());
        Assert::IsTrue (IsOnScreen (machine, "B - APPLESOFT BASIC"), L"the disk's menu");

        PressKey (machine, 'B');
        AssertAtBasicSystem (machine, "/USERS.DISK");
    }


    TEST_METHOD (Apple2Plus_ProDos243_StartsBasic)
    {
        TestMachine  machine ("Apple2Plus");



        GuestSession::MountAndBoot (machine, RequireProDos243Disk());
        Assert::IsTrue (IsOnScreen (machine, "/PRODOS.2.4.3"), L"Bitsy Bye lists the disk");

        //  Bitsy Bye's B key moves to BASIC.SYSTEM, and Return starts it.
        PressKey (machine, 'B');
        PressKey (machine, kReturn);
        AssertAtBasicSystem (machine, "/PRODOS.2.4.3");
    }


    //  Without the card, each disk prints that it can't run.
    TEST_METHOD (Apple2Plus_WithoutTheCard_ProDosStops)
    {
        TestMachine  usersDisk ("Apple2Plus", RemoveCard);
        TestMachine  proDos243 ("Apple2Plus", RemoveCard);



        Assert::IsNull (usersDisk.GetRefs().languageCard);

        GuestSession::MountAndBoot (usersDisk, GuestSession::RequireProDosUsersDisk());
        Assert::IsTrue (IsOnScreen (usersDisk, "UNABLE TO EXECUTE BASIC SYSTEM"));

        GuestSession::MountAndBoot (proDos243, RequireProDos243Disk());
        Assert::IsTrue (IsOnScreen (proDos243, "REQUIRES 64K"));
    }


    //  The ][ has Integer BASIC in ROM, which divides to whole numbers. FP
    //  switches to the Applesoft that DOS 3.3 loaded into the card.
    TEST_METHOD (Apple2_Dos33LoadsApplesoftIntoTheCard)
    {
        TestMachine                machine ("Apple2", AddCard);
        LanguageCard             * card    = machine.GetRefs().languageCard;
        std::vector<std::string>   rows;



        Assert::IsNotNull (card);

        GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());

        rows = GuestSession::TypeAndCollect (machine, "FP");
        Assert::IsTrue (card->IsReadRam(), L"FP reads the card");

        rows = GuestSession::TypeAndCollect (machine, "PRINT 7/2");
        Assert::IsTrue (GuestSession::AnyRowIs (rows, "3.5"), L"Applesoft");

        rows = GuestSession::TypeAndCollect (machine, "INT");
        Assert::IsFalse (card->IsReadRam(), L"INT reads the ROM");

        rows = GuestSession::TypeAndCollect (machine, "PRINT 7/2");
        Assert::IsTrue (GuestSession::AnyRowIs (rows, "3"), L"Integer BASIC");
    }
};
