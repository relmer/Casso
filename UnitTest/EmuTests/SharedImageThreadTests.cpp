#include "Pch.h"

#include "DiskLossBench.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedImageThreadTests
//
//  Rows of SharedImageTableTests with the store's file work on its I/O thread,
//  as in Casso. A write right after the motor stops is made while the save is
//  in flight.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SharedImageThreadTests)
{
public:

    using enum BenchStep;

    static constexpr BenchDisk   kDsk     = BenchDisk::Dsk;
    static constexpr BenchDisk   kNib     = BenchDisk::Nib;
    static constexpr BenchDisk   kWoz     = BenchDisk::Woz;
    static constexpr BenchDrive  kGuest   = BenchDrive::GuestDisk;
    static constexpr BenchDrive  kOutside = BenchDrive::OutsideDisk;
    static constexpr BenchDrive  kOther   = BenchDrive::OtherDisk;
    static constexpr BenchDrive  kEmpty   = BenchDrive::Empty;




    TEST_METHOD (AWriteDuringASave_IsSavedByTheNextOne)
    {
        DiskLossBench::RunRows (
        {
            { L"eject",                        kDsk, { Write, MotorStop, Write, MotorStop, Eject },              kEmpty, 0 },
            { L"eject a .nib",                 kNib, { Write, MotorStop, Write, Eject },                         kEmpty, 0 },
            { L"eject a flux track",           kWoz, { FluxWrite, MotorStop, HalfTrackWrite, Eject },            kEmpty, 0 },
            { L"insert another disk",          kDsk, { Write, MotorStop, Write, InsertOther },                   kOther, 0 },
            { L"reset",                        kDsk, { Write, MotorStop, Write, Reset },                         kGuest, 0 },
        }, true);
    }




    TEST_METHOD (AWriteDuringAFailedSave_IsInTheDrive)
    {
        DiskLossBench::RunRows (
        {
            { L"motor stop",                   kDsk, { SavesFail, Write, MotorStop, Write, MotorStop },          kGuest, 0 },
            { L"eject, save as",               kDsk, { SavesFail, Write, MotorStop, Write, Eject, SaveAs },      kEmpty, 1 },
            { L"shut down",                    kDsk, { SavesFail, Write, MotorStop, Write, ShutDown, Eject },    kEmpty, 0 },
        }, true);
    }




    TEST_METHOD (AWriteDuringTheCopyForAnOutsideChange_IsNotLost)
    {
        DiskLossBench::RunRows (
        {
            { L"keep, eject",                  kDsk, { Write, ChangeFile, MotorStop, Write, Keep, Eject },       kEmpty,   1 },
            { L"insert",                       kDsk, { Write, ChangeFile, MotorStop, Write, Insert },            kOutside, 1 },
            { L"copies fail, save as",         kDsk, { Write, ChangeFile, CopiesFail, MotorStop, Write,
                                                       CopiesWork, SaveAs, Eject },                              kEmpty,   1 },
            { L"file gone, save as",           kDsk, { DeleteFile, Settle, Write, MotorStop, Write, SaveAs },    kGuest,   1 },
        }, true);
    }




    TEST_METHOD (AnAnswer_IsAppliedOnce)
    {
        DiskLossBench::RunRows (
        {
            { L"insert a clean disk",          kDsk, { ChangeFile, Settle, Insert },                             kOutside, 1 },
            { L"insert after a write",         kDsk, { ChangeFile, Settle, Write, Insert },                      kOutside, 1 },
            { L"keep, eject",                  kDsk, { ChangeFile, Settle, Write, Keep, Eject },                 kEmpty,   1 },
            { L"file gone, discard",           kDsk, { DeleteFile, Settle, Write, Discard },                     kEmpty,   1 },
            { L"an answer to an earlier question",
              kDsk, { ChangeFile, Settle, Eject, InsertSame, ChangeFile, Settle, Write, LateInsert },            kGuest,   2, RowMark::EarlierQuestion },
        }, true);
    }




    TEST_METHOD (AStatedChange_IsAppliedAfterTheSave)
    {
        DiskLossBench::RunRows (
        {
            { L"reload",                       kDsk, { ChangeFile, StateReload, Tick },                          kOutside, 0 },
            { L"restart after a write",        kDsk, { Write, ChangeFile, StateRestart, Tick },                  kOutside, 0 },
            { L"a save finds it first",        kDsk, { Write, ChangeFile, StateReload, MotorStop, Write, Tick }, kOutside, 0 },
            { L"no stated intent",             kDsk, { Write, ChangeFile, MotorStop, Write, Tick },              kGuest,   1 },
        }, true);
    }
};