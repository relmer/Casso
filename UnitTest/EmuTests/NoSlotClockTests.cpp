#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Shell/HostInputGate.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  NoSlotClockTests
//
//  The no-slot clock and the host time conversion, driven by a fake time
//  source. Every access is a direct call; no bus, no machine and no real
//  clock. The replay tests use a bare input journal and gate.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (NoSlotClockTests)
{
public:

    using Registers = std::array<Byte, 8>;

    static constexpr Word  kClockPage    = 0xC300;
    static constexpr Word  kReadAddress  = 0xC304;
    static constexpr Byte  kRomByte      = 0xA4;
    static constexpr int   kBitCount     = 64;
    static constexpr Byte  kPattern[8]   = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };


    //  Wednesday 2026-12-09 13:45:30.25, with a day of week field that the
    //  clock must not rely on.
    static HostTime MakeHostTime()
    {
        HostTime  t;



        t.year       = 2026;
        t.month      = 12;
        t.day        = 9;
        t.dayOfWeek  = 1;
        t.hour       = 13;
        t.minute     = 45;
        t.second     = 30;
        t.hundredths = 25;

        return t;
    }


    static HostTime MakeTime (int year, int month, int day, int hour, int minute, int second)
    {
        HostTime  t;



        t.year   = year;
        t.month  = month;
        t.day    = day;
        t.hour   = hour;
        t.minute = minute;
        t.second = second;

        return t;
    }


    //  A write of address bit 0 into the chip.
    static void SendBit (NoSlotClock & clock, int bit)
    {
        clock.OnInternalRomAccess (static_cast<Word> (kClockPage | bit), kRomByte);
    }


    static void SendUnlockPattern (NoSlotClock & clock)
    {
        for (int i = 0; i < kBitCount; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }
    }


    static void SendRegisters (NoSlotClock & clock, const Registers & registers)
    {
        for (int i = 0; i < kBitCount; i++)
        {
            SendBit (clock, (registers[i / 8] >> (i % 8)) & 1);
        }
    }


    static Registers ReadRegisters (NoSlotClock & clock)
    {
        Registers  registers = {};



        for (int i = 0; i < kBitCount; i++)
        {
            Byte  value = clock.OnInternalRomAccess (kReadAddress, kRomByte);

            Assert::AreEqual ((Byte) (kRomByte & 0xFE), (Byte) (value & 0xFE), L"only data bit 0 comes from the clock");

            registers[i / 8] = static_cast<Byte> (registers[i / 8] | ((value & 1) << (i % 8)));
        }

        return registers;
    }


    static Registers ReadAfterUnlock (NoSlotClock & clock)
    {
        SendUnlockPattern (clock);

        return ReadRegisters (clock);
    }


    TEST_METHOD (Locked_ReadsReturnTheRomByte)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });



        for (int i = 0; i < kBitCount; i++)
        {
            Assert::AreEqual (kRomByte, clock.OnInternalRomAccess (kReadAddress, kRomByte));
        }

        Assert::IsFalse (clock.IsUnlocked());
    }


    TEST_METHOD (Locked_WrongBitRestartsThePattern)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });



        for (int i = 0; i < kBitCount - 1; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }

        Assert::AreEqual (kBitCount - 1, clock.GetBitIndex());

        SendBit (clock, 1 - ((kPattern[7] >> 7) & 1));

        Assert::AreEqual (0, clock.GetBitIndex(), L"a wrong bit restarts the match");
        Assert::IsFalse (clock.IsUnlocked());

        SendUnlockPattern (clock);
        Assert::IsTrue (clock.IsUnlocked(), L"the full pattern after a restart unlocks");
    }


    TEST_METHOD (Locked_ReadRestartsThePattern)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });



        for (int i = 0; i < kBitCount / 2; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }

        clock.OnInternalRomAccess (kReadAddress, kRomByte);
        Assert::AreEqual (0, clock.GetBitIndex());

        for (int i = kBitCount / 2; i < kBitCount; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }

        Assert::IsFalse (clock.IsUnlocked(), L"the second half of the pattern alone doesn't unlock");
    }


    TEST_METHOD (Unlocked_ReadsReturnTheBcdRegisters)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Registers    r    = ReadAfterUnlock (clock);



        Assert::AreEqual ((Byte) 0x25, r[0], L"hundredths");
        Assert::AreEqual ((Byte) 0x30, r[1], L"seconds");
        Assert::AreEqual ((Byte) 0x45, r[2], L"minutes");
        Assert::AreEqual ((Byte) 0x13, r[3], L"hours, 24-hour mode");
        Assert::AreEqual ((Byte) 0x04, r[4], L"Wednesday is 4, derived from the date");
        Assert::AreEqual ((Byte) 0x09, r[5], L"day of month");
        Assert::AreEqual ((Byte) 0x12, r[6], L"month");
        Assert::AreEqual ((Byte) 0x26, r[7], L"year 2026 reads as $26");

        Assert::IsFalse (clock.IsUnlocked(), L"the clock locks after 64 reads");
        Assert::AreEqual (kRomByte, clock.OnInternalRomAccess (kReadAddress, kRomByte));
    }


    TEST_METHOD (Unlocked_SundayAndYearTwoThousandFive)
    {
        HostTime     host = MakeTime (2005, 1, 2, 0, 0, 0);
        NoSlotClock  clock ([&] { return host; });
        Registers    r    = ReadAfterUnlock (clock);



        Assert::AreEqual ((Byte) 0x01, r[4], L"Sunday is 1");
        Assert::AreEqual ((Byte) 0x05, r[7]);
        Assert::AreEqual ((Byte) 0x00, r[3]);
    }


    TEST_METHOD (Write_SetsTheOffsetAndLaterReadsAdvance)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Registers    set  = { 0x00, 0x05, 0x04, 0x03, 0x03, 0x02, 0x01, 0x30 };
        Registers    r;



        SendUnlockPattern (clock);
        SendRegisters (clock, set);

        Assert::IsFalse (clock.IsUnlocked(), L"the clock locks after a 64-bit write");
        Assert::AreEqual (HostClock::ToSeconds (MakeTime (2030, 1, 2, 3, 4, 5)) - HostClock::ToSeconds (MakeHostTime()),
                          clock.GetOffsetSeconds());

        r = ReadAfterUnlock (clock);
        Assert::AreEqual ((Byte) 0x05, r[1]);
        Assert::AreEqual ((Byte) 0x04, r[2]);
        Assert::AreEqual ((Byte) 0x03, r[3]);
        Assert::AreEqual ((Byte) 0x02, r[5]);
        Assert::AreEqual ((Byte) 0x01, r[6]);
        Assert::AreEqual ((Byte) 0x30, r[7]);
        Assert::AreEqual ((Byte) 0x25, r[0], L"hundredths come from the host");

        host.minute++;
        host.second += 30;

        r = ReadAfterUnlock (clock);
        Assert::AreEqual ((Byte) 0x35, r[1], L"the written time advances with the host");
        Assert::AreEqual ((Byte) 0x05, r[2]);
    }


    TEST_METHOD (Write_PartialWriteLeavesTheOffsetAlone)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Registers    set  = { 0x00, 0x05, 0x04, 0x03, 0x03, 0x02, 0x01, 0x30 };



        SendUnlockPattern (clock);

        for (int i = 0; i < kBitCount - 1; i++)
        {
            SendBit (clock, (set[i / 8] >> (i % 8)) & 1);
        }

        clock.OnInternalRomAccess (kReadAddress, kRomByte);

        Assert::AreEqual ((int64_t) 0, clock.GetOffsetSeconds(), L"63 writes and a read don't set the time");
    }


    TEST_METHOD (Reset_AbandonsAPartialUnlock)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });



        for (int i = 0; i < kBitCount / 2; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }

        clock.Reset();
        Assert::AreEqual (0, clock.GetBitIndex());

        for (int i = kBitCount / 2; i < kBitCount; i++)
        {
            SendBit (clock, (kPattern[i / 8] >> (i % 8)) & 1);
        }

        Assert::IsFalse (clock.IsUnlocked());
    }


    TEST_METHOD (Reset_LocksAnUnlockedClock)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });



        SendUnlockPattern (clock);
        Assert::IsTrue (clock.IsUnlocked());

        clock.Reset();
        Assert::IsFalse (clock.IsUnlocked());
    }


    TEST_METHOD (Reset_WithResetDisableKeepsTheUnlock)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Registers    set  = { 0x00, 0x05, 0x04, 0x03, 0x13, 0x02, 0x01, 0x30 };



        SendUnlockPattern (clock);
        SendRegisters (clock, set);
        Assert::IsTrue (clock.IsResetDisabled(), L"register 4 bit 4 disables reset");

        SendUnlockPattern (clock);
        Assert::IsTrue (clock.IsUnlocked());

        clock.Reset();
        Assert::IsTrue (clock.IsUnlocked(), L"reset doesn't abandon the unlock");
        Assert::AreEqual ((Byte) 0x14, ReadRegisters (clock)[4], L"the bit reads back in register 4, with the derived Wednesday");
    }


    TEST_METHOD (PowerCycle_ClearsTheOffsetAndResetDisable)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Registers    set  = { 0x00, 0x05, 0x04, 0x03, 0x13, 0x02, 0x01, 0x30 };
        Registers    r;



        SendUnlockPattern (clock);
        SendRegisters (clock, set);
        Assert::AreNotEqual ((int64_t) 0, clock.GetOffsetSeconds());

        clock.PowerCycle();

        Assert::AreEqual ((int64_t) 0, clock.GetOffsetSeconds());
        Assert::IsFalse (clock.IsResetDisabled());
        Assert::IsFalse (clock.IsUnlocked());

        r = ReadAfterUnlock (clock);
        Assert::AreEqual ((Byte) 0x30, r[1], L"seconds are the host's again");
        Assert::AreEqual ((Byte) 0x26, r[7]);
    }


    TEST_METHOD (HandlesPage_OnlySlot3AndExpansionPages)
    {
        HostTime     host = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        Byte         out  = 0;



        Assert::IsTrue  (clock.HandlesPage (0xC3));
        Assert::IsTrue  (clock.HandlesPage (0xC8));
        Assert::IsFalse (clock.HandlesPage (0xC1));
        Assert::IsFalse (clock.HandlesPage (0xC4));
        Assert::IsFalse (clock.HandlesPage (0xCC));
        Assert::IsFalse (clock.OnRomWindowAccess (kReadAddress, false, 0, out));
    }


    TEST_METHOD (HostClock_EpochIsASaturday)
    {
        HostTime  t = HostClock::FromSeconds (0, 0);



        Assert::AreEqual (2000, t.year);
        Assert::AreEqual (1,    t.month);
        Assert::AreEqual (1,    t.day);
        Assert::AreEqual (7,    t.dayOfWeek);
        Assert::AreEqual (0,    t.hour + t.minute + t.second);
        Assert::AreEqual ((int64_t) 0, HostClock::ToSeconds (MakeTime (2000, 1, 1, 0, 0, 0)));
    }


    TEST_METHOD (HostClock_KnownDateConvertsBothWays)
    {
        int64_t   seconds = HostClock::ToSeconds (MakeHostTime());
        HostTime  t       = HostClock::FromSeconds (seconds, 25);



        Assert::AreEqual ((int64_t) 850139130, seconds);
        Assert::AreEqual (2026, t.year);
        Assert::AreEqual (12,   t.month);
        Assert::AreEqual (9,    t.day);
        Assert::AreEqual (4,    t.dayOfWeek);
        Assert::AreEqual (13,   t.hour);
        Assert::AreEqual (45,   t.minute);
        Assert::AreEqual (30,   t.second);
        Assert::AreEqual (25,   t.hundredths);
    }


    TEST_METHOD (HostClock_LeapDayAndTimesBeforeTheEpoch)
    {
        HostTime  leap   = HostClock::FromSeconds (HostClock::ToSeconds (MakeTime (2024, 2, 29, 23, 59, 59)), 0);
        HostTime  before = HostClock::FromSeconds (-1, 0);



        Assert::AreEqual (2, leap.month);
        Assert::AreEqual (29, leap.day);
        Assert::AreEqual (5, leap.dayOfWeek, L"2024-02-29 was a Thursday");
        Assert::AreEqual (23, leap.hour);

        Assert::AreEqual (1999, before.year);
        Assert::AreEqual (12, before.month);
        Assert::AreEqual (31, before.day);
        Assert::AreEqual (6, before.dayOfWeek);
        Assert::AreEqual (23, before.hour);
        Assert::AreEqual (59, before.minute);
        Assert::AreEqual (59, before.second);
    }


    //  Every record the journal has, in order.
    static std::vector<InputRecord> GetRecords (const InputJournal & journal)
    {
        std::vector<InputRecord>  records;



        for (size_t i = journal.GetBeginIndex(); i < journal.GetEndIndex(); i++)
        {
            records.push_back (journal.GetRecord (i));
        }

        return records;
    }


    static HRESULT LoadClock (NoSlotClock & clock, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes.data(), bytes.size());



        return clock.LoadState (reader);
    }


    //  Sets 2024-07-04 08:30:15, then unlocks the clock and reads it.
    static Registers SetThenRead (NoSlotClock & clock)
    {
        static constexpr Registers  kWritten = { 0x00, 0x15, 0x30, 0x08, 0x05, 0x04, 0x07, 0x24 };



        SendUnlockPattern (clock);
        SendRegisters     (clock, kWritten);

        return ReadAfterUnlock (clock);
    }


    TEST_METHOD (Journal_EachHostTimeReadIsJournaled)
    {
        HostTime                  host    = MakeHostTime();
        NoSlotClock               clock   ([&] { return host; });
        InputJournal              journal;
        std::vector<InputRecord>  records;



        journal.SetOn (true);
        clock.SetInputJournal (&journal);

        SetThenRead (clock);

        records = GetRecords (journal);

        Assert::AreEqual ((size_t) 3, records.size(), L"each unlock and the write read the host time once");

        for (const InputRecord & record : records)
        {
            Assert::IsTrue (record.kind == InputKind::ClockRead);
            Assert::IsTrue (record.isObserved, L"made during the instruction that read it");
        }
    }


    TEST_METHOD (Replay_ReadsTheJournaledTimeNotTheSource)
    {
        HostTime       live        = MakeHostTime();
        HostTime       later       = MakeTime (2031, 3, 17, 4, 5, 6);
        int            sourceCalls = 0;
        NoSlotClock    liveClock   ([&] { return live; });
        NoSlotClock    replayClock ([&] { sourceCalls++; return later; });
        InputJournal   journal;
        HostInputGate  gate;
        Registers      liveRead;
        Registers      replayRead;



        journal.SetOn (true);
        liveClock.SetInputJournal  (&journal);
        liveClock.SetHostInputGate (&gate);

        SetThenRead (liveClock);

        //  A second second passes on the host between the two reads.
        live.second++;

        liveRead = ReadAfterUnlock (liveClock);

        gate.Hold();
        replayClock.SetHostInputGate (&gate);

        for (const InputRecord & record : GetRecords (journal))
        {
            Assert::IsTrue (replayClock.ApplyInput (record), L"the clock takes its records");
        }

        SetThenRead (replayClock);
        replayRead = ReadAfterUnlock (replayClock);

        gate.Release();

        Assert::AreEqual (0, sourceCalls, L"a replay never reads the host");
        Assert::AreEqual (liveClock.GetOffsetSeconds(), replayClock.GetOffsetSeconds(), L"the set time has the same offset");

        for (size_t i = 0; i < liveRead.size(); i++)
        {
            Assert::AreEqual (liveRead[i], replayRead[i], std::format (L"register {}", i).c_str());
        }
    }


    TEST_METHOD (Replay_WithNothingJournaledReadsTheSourceAndJournalsNothing)
    {
        HostTime       host  = MakeHostTime();
        NoSlotClock    clock ([&] { return host; });
        InputJournal   journal;
        HostInputGate  gate;
        Registers      r;



        journal.SetOn (true);
        clock.SetInputJournal  (&journal);
        clock.SetHostInputGate (&gate);

        gate.Hold();
        r = ReadAfterUnlock (clock);
        gate.Release();

        Assert::AreEqual ((Byte) 0x30, r[1], L"seconds, from the source");
        Assert::AreEqual (journal.GetBeginIndex(), journal.GetEndIndex(), L"nothing journaled behind live");
    }


    TEST_METHOD (Replay_DoesNotApplyAClockCardsTime)
    {
        HostTime     host  = MakeHostTime();
        NoSlotClock  clock ([&] { return host; });
        InputRecord  record;



        record.kind   = InputKind::ClockRead;
        record.detail = 4;

        Assert::IsFalse (clock.ApplyInput (record));
    }


    TEST_METHOD (Live_DropsJournaledTimesAReplayLeftUnread)
    {
        HostTime       host  = MakeHostTime();
        NoSlotClock    clock ([&] { return host; });
        HostInputGate  gate;
        InputRecord    stale;
        Registers      r;



        stale.kind = InputKind::ClockRead;
        stale.data = 0;

        clock.SetHostInputGate (&gate);
        clock.ApplyInput (stale);

        r = ReadAfterUnlock (clock);

        Assert::AreEqual ((Byte) 0x26, r[7], L"live, the year is the host's, not the queued 2000");
    }


    TEST_METHOD (State_ALoadResumesAReadPartWayThrough)
    {
        static constexpr int  kBitsBeforeSave = 20;

        HostTime           host   = MakeHostTime();
        HostTime           other  = MakeTime (2010, 1, 1, 0, 0, 0);
        NoSlotClock        saved  ([&] { return host; });
        NoSlotClock        loaded ([&] { return other; });
        StateWriter        writer;
        std::vector<Byte>  bytes;
        HRESULT            hr     = S_OK;



        SendUnlockPattern (saved);
        SendRegisters     (saved, { 0x00, 0x15, 0x30, 0x08, 0x15, 0x04, 0x07, 0x24 });
        SendUnlockPattern (saved);

        for (int i = 0; i < kBitsBeforeSave; i++)
        {
            saved.OnInternalRomAccess (kReadAddress, kRomByte);
        }

        hr = saved.SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        bytes = writer.GetBytes();

        hr = LoadClock (loaded, bytes);
        AssertSucceeded (hr, L"LoadState");

        Assert::IsTrue   (loaded.IsUnlocked(), L"unlocked");
        Assert::IsTrue   (loaded.IsResetDisabled(), L"the reset-disable bit");
        Assert::AreEqual (saved.GetBitIndex(), loaded.GetBitIndex(), L"bit index");
        Assert::AreEqual (saved.GetOffsetSeconds(), loaded.GetOffsetSeconds(), L"offset");

        for (int i = kBitsBeforeSave; i < kBitCount; i++)
        {
            Assert::AreEqual (saved.OnInternalRomAccess (kReadAddress, kRomByte), loaded.OnInternalRomAccess (kReadAddress, kRomByte), std::format (L"bit {}", i).c_str());
        }
    }
};