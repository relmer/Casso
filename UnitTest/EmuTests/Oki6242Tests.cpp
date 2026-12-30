#include "Pch.h"

#include "HResultAssert.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Oki6242.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242Tests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Oki6242Tests)
{
public:

    TEST_METHOD (TheRegistersHaveTheTime)
    {
        HostTime  now   = MakeTime (2026, 12, 9, 13, 45, 37);
        Oki6242   clock ([&now] { return now; });



        AssertRegisters (clock, { 7, 3, 5, 4, 3, 1, 9, 0, 2, 1, 6, 2, 3 });

        now = MakeTime (2009, 2, 28, 23, 59, 59);
        AssertRegisters (clock, { 9, 5, 9, 5, 3, 2, 8, 2, 2, 0, 9, 0, 6 });

        Assert::AreEqual (0, (int) clock.Read (kD));
        Assert::AreEqual (4, (int) clock.Read (kF), L"24-hour mode");
    }





    TEST_METHOD (TwelveHourMode)
    {
        struct Case
        {
            int  hour;
            int  ones;
            int  tens;
        };

        const Case  kCases[] = { { 0, 2, 1 }, { 1, 1, 0 }, { 11, 1, 1 }, { 12, 2, 5 }, { 13, 1, 4 }, { 23, 1, 5 } };
        HostTime    now      = MakeTime (2026, 12, 9, 13, 45, 37);
        Oki6242     clock    ([&now] { return now; });



        //  The bit doesn't change without REST.
        Store (clock, kF, 0);
        Assert::AreEqual (4, (int) clock.Read (kF));

        Store (clock, kF, 1);
        Store (clock, kF, 0);
        Assert::AreEqual (0, (int) clock.Read (kF));

        for (const Case & test : kCases)
        {
            now.hour = test.hour;
            Assert::AreEqual (test.ones, (int) clock.Read (4));
            Assert::AreEqual (test.tens, (int) clock.Read (5));
        }

        //  11 PM, set by a program.
        now.hour = 8;
        Store (clock, 4, 1);
        Store (clock, 5, 5);
        Store (clock, kF, 5);
        Store (clock, kF, 4);
        Assert::AreEqual (3, (int) clock.Read (4));
        Assert::AreEqual (2, (int) clock.Read (5));
    }





    TEST_METHOD (TheThirdWriteInARowChangesARegister)
    {
        Oki6242  clock ([] { return HostTime(); });



        clock.Write (kE, 5);
        clock.Write (kE, 5);
        Assert::AreEqual (0, (int) clock.Read (kE));

        //  The read started the count again.
        clock.Write (kE, 5);
        Assert::AreEqual (0, (int) clock.Read (kE));
        clock.Write (kE, 5);
        clock.Write (kE, 6);
        clock.Write (kE, 7);
        Assert::AreEqual (7, (int) clock.Read (kE));

        //  So does a write to another register.
        clock.Write (kE, 1);
        clock.Write (kE, 1);
        clock.Write (kF, 4);
        clock.Write (kE, 1);
        Assert::AreEqual (7, (int) clock.Read (kE));

        //  Three more writes are needed after a change.
        Store (clock, kE, 2);
        clock.Write (kE, 3);
        clock.Write (kE, 3);
        Assert::AreEqual (2, (int) clock.Read (kE));
    }





    TEST_METHOD (HoldStopsTheRegistersAndNotTheClock)
    {
        HostTime  now   = MakeTime (2026, 12, 9, 13, 45, 37);
        Oki6242   clock ([&now] { return now; });



        Store (clock, kD, 5);
        Assert::AreEqual (1, (int) clock.Read (kD), L"HOLD is set, and BUSY and the interrupt flag are not");

        now.second = 41;
        Assert::AreEqual (7, (int) clock.Read (0));
        Assert::AreEqual (3, (int) clock.Read (1));

        Store (clock, kD, 4);
        Assert::AreEqual (1, (int) clock.Read (0));
        Assert::AreEqual (4, (int) clock.Read (1));
    }





    TEST_METHOD (AProgramSetsTheTime)
    {
        HostTime  now   = MakeTime (2026, 12, 31, 13, 45, 37);
        Oki6242   clock ([&now] { return now; });



        //  Every digit, with HOLD set, then two seconds.
        Store (clock, kD, 5);

        for (int reg = 0; reg < Oki6242::kTimeRegisterCount; reg++)
        {
            Store (clock, reg, (Byte) kLeapDay[reg]);
        }

        AssertRegisters (clock, kLeapDay);
        Store (clock, kD, 4);
        AssertRegisters (clock, kLeapDay);

        now.second += 2;
        AssertRegisters (clock, { 0, 0, 0, 0, 0, 0, 1, 0, 3, 0, 8, 2, 5 });

        //  The weekday that the program set is there after a stop and an adjust.
        Store (clock, kF, 6);
        Store (clock, kF, 4);
        Assert::AreEqual (5, (int) clock.Read (0xC));
        Store (clock, kD, 0xC);
        Assert::AreEqual (5, (int) clock.Read (0xC));

        //  A bit that a register doesn't have reads 0.
        Store (clock, 9, 0xF);
        Assert::AreEqual (1, (int) clock.Read (9));

        //  The PM bit is 0 in 24-hour mode, and the registers that a program
        //  wrote are the same after a write to control F.
        Store (clock, kD, 5);
        Store (clock, 5, 6);
        Store (clock, 0, 0xE);
        Store (clock, kF, 4);
        Assert::AreEqual (2,   (int) clock.Read (5));
        Assert::AreEqual (0xE, (int) clock.Read (0));
    }





    TEST_METHOD (StopLosesTime)
    {
        HostTime  now   = MakeTime (2026, 12, 9, 13, 45, 10);
        Oki6242   clock ([&now] { return now; });



        Store (clock, kF, 6);
        now.second = 30;
        Store (clock, kF, 4);
        Assert::AreEqual (1, (int) clock.Read (1));

        now.second = 35;
        Assert::AreEqual (1, (int) clock.Read (1));
        Assert::AreEqual (5, (int) clock.Read (0));
    }





    TEST_METHOD (TheAdjustBitRoundsToAMinute)
    {
        HostTime  now   = MakeTime (2026, 12, 9, 13, 59, 30);
        Oki6242   clock ([&now] { return now; });



        Store (clock, kD, 0xC);
        AssertRegisters (clock, { 0, 0, 0, 0, 4, 1, 9, 0, 2, 1, 6, 2, 3 });
        Assert::AreEqual (0, (int) clock.Read (kD));

        now = MakeTime (2026, 12, 9, 13, 59, 59);
        Assert::AreEqual (9, (int) clock.Read (0));
        Assert::AreEqual (2, (int) clock.Read (1));

        Store (clock, kD, 0xC);
        AssertRegisters (clock, { 0, 0, 0, 0, 4, 1, 9, 0, 2, 1, 6, 2, 3 });

        //  Into the next day, with a weekday that a program set. The clock is
        //  a second ahead of the time source here.
        now = MakeTime (2026, 12, 9, 23, 59, 58);
        Store (clock, 0xC, 6);
        Store (clock, kD, 0xC);
        AssertRegisters (clock, { 0, 0, 0, 0, 0, 0, 0, 1, 2, 1, 6, 2, 0 });
    }





    TEST_METHOD (APowerCycleClearsHold)
    {
        HostTime  now   = MakeTime (2026, 12, 9, 13, 45, 37);
        Oki6242   clock ([&now] { return now; });



        Store (clock, 2, 0);
        Store (clock, kD, 5);
        Store (clock, kF, 5);
        clock.Write (kE, 1);
        clock.Write (kE, 1);
        clock.PowerCycle();

        Assert::AreEqual (0, (int) clock.Read (kD));
        Assert::AreEqual (4, (int) clock.Read (kF));
        Assert::AreEqual (0, (int) clock.Read (2), L"the time is the one that was set");

        now.second = 39;
        Assert::AreEqual (9, (int) clock.Read (0));
    }





    //  A replay has only the times that an access read, so a power cycle of a
    //  running clock doesn't read the time.
    TEST_METHOD (APowerCycleOfARunningClockReadsNoTime)
    {
        int      reads = 0;
        Oki6242  clock ([&reads] { reads++; return MakeTime (2026, 12, 9, 13, 45, 37); });



        clock.PowerCycle();
        Assert::AreEqual (0, reads);
    }





    //  The clock is stopped by HOLD and in 12-hour mode, with another time and weekday
    //  than the host's, and two of the three writes to a register made.
    TEST_METHOD (EveryFieldRoundTrips)
    {
        HostTime     now    = MakeTime (2026, 12, 9, 13, 45, 37);
        Oki6242      saved  ([&now] { return now; });
        Oki6242      loaded ([&now] { return now; });
        StateWriter  writer;
        StateWriter  again;
        HRESULT      hr     = S_OK;



        Store (saved, kF, 1);
        Store (saved, kF, 0);
        Store (saved, 0xC, 4);
        Store (saved, 8, 5);
        Store (saved, kE, 0xA);
        Store (saved, kD, 1);
        Store (saved, 2, 9);
        saved.Write (3, 2);
        saved.Write (3, 2);

        hr = saved.SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        StateReader  reader (writer.GetBytes());

        hr = loaded.LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
        Assert::IsTrue (reader.IsAtEnd());

        hr = loaded.SaveState (again);
        AssertSucceeded (hr, L"SaveState");
        Assert::IsTrue (writer.GetBytes() == again.GetBytes());

        for (Oki6242 * clock : { &saved, &loaded })
        {
            clock->Write (3, 2);
            Store (*clock, kD, 0);
        }

        for (int reg = 0; reg <= kF; reg++)
        {
            Assert::AreEqual ((int) saved.Read (reg), (int) loaded.Read (reg), std::format (L"register {:X}", reg).c_str());
        }

        Assert::AreEqual (9,   (int) loaded.Read (2));
        Assert::AreEqual (2,   (int) loaded.Read (3));
        Assert::AreEqual (0xA, (int) loaded.Read (kE));
        Assert::AreEqual (0,   (int) loaded.Read (kF));
    }





    TEST_METHOD (AValueThatTheClockCantHaveFailsToLoad)
    {
        static constexpr size_t  kPayload  = StateWriter::kSectionHeaderSize;
        static constexpr size_t  kWeekday  = kPayload + 8;
        static constexpr size_t  kFrozen   = kWeekday + 1;
        static constexpr size_t  kControlE = kFrozen + Oki6242::kTimeRegisterCount + 2;

        for (size_t offset : { kPayload + 7, kWeekday, kFrozen, kFrozen + 12, kControlE, kControlE + 1, kControlE + 2, kControlE + 3 })
        {
            HostTime           now   = MakeTime (2026, 12, 9, 13, 45, 37);
            Oki6242            clock ([&now] { return now; });
            StateWriter        writer;
            std::vector<Byte>  bytes;
            HRESULT            hr    = S_OK;



            hr = clock.SaveState (writer);
            AssertSucceeded (hr, L"SaveState");

            bytes         = writer.GetBytes();
            bytes[offset] = 0x10;

            StateReader  reader (bytes);

            hr = clock.LoadState (reader);
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, std::format (L"offset {}", offset).c_str());
        }
    }

private:

    static constexpr int  kD = 0xD;
    static constexpr int  kE = 0xE;
    static constexpr int  kF = 0xF;

    //  Tuesday 2028-02-29 23:59:58, with Thursday's number in the weekday.
    static constexpr std::array<int, Oki6242::kTimeRegisterCount>  kLeapDay = { 8, 5, 9, 5, 3, 2, 9, 2, 2, 0, 8, 2, 4 };

    static HostTime MakeTime (int year, int month, int day, int hour, int minute, int second)
    {
        HostTime  time;



        time.year   = year;
        time.month  = month;
        time.day    = day;
        time.hour   = hour;
        time.minute = minute;
        time.second = second;

        return time;
    }

    static void Store (Oki6242 & clock, int reg, Byte value)
    {
        for (int i = 0; i < Oki6242::kWritesToStore; i++)
        {
            clock.Write (reg, value);
        }
    }

    static void AssertRegisters (Oki6242 & clock, const std::array<int, Oki6242::kTimeRegisterCount> & digits)
    {
        for (int reg = 0; reg < Oki6242::kTimeRegisterCount; reg++)
        {
            Assert::AreEqual (digits[(size_t) reg], (int) clock.Read (reg), std::format (L"register {:X}", reg).c_str());
        }
    }
};
