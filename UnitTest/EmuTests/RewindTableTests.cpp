#include "Pch.h"

#include "DiskLossBench.h"

#include "../EhmTestHelper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RewindTableTests
//
//  DiskLossBench rows with the machine behind live, and after it went on from
//  there. A disk's file never gets older contents over a newer write, unless
//  the user agreed to drop the later history. How to add a row is in
//  SharedImageTableTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewindTableTests)
{
public:

    using enum BenchStep;

    static constexpr BenchDisk   kDsk     = BenchDisk::Dsk;
    static constexpr BenchDisk   kNib     = BenchDisk::Nib;
    static constexpr BenchDrive  kGuest   = BenchDrive::GuestDisk;
    static constexpr BenchDrive  kOutside = BenchDrive::OutsideDisk;
    static constexpr BenchDrive  kOther   = BenchDrive::OtherDisk;
    static constexpr BenchDrive  kEmpty   = BenchDrive::Empty;



    TEST_METHOD (ASaveBehindLive_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"back and live again",       kDsk, { Write, MotorStop, SetPoint, Write, MotorStop, GoBack, GoLive, MotorStop }, kGuest, 0 },
            { L"motor stop behind live",    kDsk, { Write, SetPoint, Write, MotorStop, GoBack, MotorStop, GoLive },            kGuest, 0 },
            { L"save behind live",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, SaveNow, GoLive },              kGuest, 0 },
            { L"save behind live, .nib",    kNib, { Write, SetPoint, Write, MotorStop, GoBack, SaveNow, GoLive },              kGuest, 0 },
            { L"commit behind live",        kDsk, { Write, SetPoint, Write, MotorStop, GoBack, Commit },                       kGuest, 0 },
            { L"protect drive behind live", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, ProtectDrive },                 kGuest, 0 },
        });
    }





    TEST_METHOD (ADiskTakenOutBehindLive_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"eject behind live",             kDsk, { Write, SetPoint, Write, MotorStop, GoBack, Eject },                kEmpty, 0 },
            { L"eject behind live, .nib",       kNib, { Write, SetPoint, Write, MotorStop, GoBack, Eject },                kEmpty, 0 },
            { L"insert another behind live",    kDsk, { Write, SetPoint, Write, MotorStop, GoBack, InsertOther },          kOther, 0 },
            { L"insert the same behind live",   kDsk, { Write, SetPoint, Write, MotorStop, GoBack, InsertSame },           kGuest, 0 },
            { L"exit behind live",              kDsk, { Write, SetPoint, Write, MotorStop, GoBack, ShutDown },             kGuest, 0 },
            { L"exit behind live, copies fail", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CopiesFail, ShutDown }, kGuest, 0 },
        });
    }





    //  After a yes to dropping the later history, the file gets the disk as it
    //  is.
    TEST_METHOD (ADiskAfterAYes_IsSavedToItsFile)
    {
        DiskLossBench::RunRows (
        {
            { L"yes, save",           kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, SaveNow },          kGuest, 0 },
            { L"yes, eject",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Eject },            kEmpty, 0 },
            { L"yes, insert another", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, InsertOther },      kOther, 0 },
            { L"yes, write",          kDsk, { Write, SetPoint, Write, MotorStop, GoBack, GoOn, Write, MotorStop }, kGuest, 0 },
        });
    }





    //  A replay to live that failed.
    TEST_METHOD (ACutHistory_IsNotWrittenOverTheNewerFile)
    {
        DiskLossBench::RunRows (
        {
            { L"cut, write", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CutHistory, Write, MotorStop }, kGuest, 0 },
            { L"cut, eject", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, CutHistory, Eject },            kEmpty, 0 },
            { L"stop, exit", kDsk, { Write, SetPoint, Write, MotorStop, GoBack, StopHistory, ShutDown },        kGuest, 0 },
        });
    }
};
