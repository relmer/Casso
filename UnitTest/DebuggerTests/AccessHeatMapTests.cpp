#include "Pch.h"

#include "Core/Cpu65C02Table.h"
#include "Debugger/AccessHeatMap.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMapTests
//
//  The counts and the fading heat behind the heat map pane, fed the way the
//  bus and the CPU feed it: the opcode as a read, then the fetch, then the
//  operand bytes as reads.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (AccessHeatMapTests)
    {
    public:

        static constexpr Byte  kLdaAbsolute  = 0xAD;
        static constexpr Byte  kStaAbsolute  = 0x8D;
        static constexpr Byte  kStaIndirectY = 0x91;
        static constexpr Byte  kIncAbsolute  = 0xEE;
        static constexpr Byte  kNop          = 0xEA;
        static constexpr Byte  kJsr          = 0x20;
        static constexpr Byte  kIncZeroPage  = 0xE6;
        static constexpr Byte  kBne          = 0xD0;
        static constexpr Byte  kLdaIndirectY = 0xB1;
        static constexpr Byte  kJmpAbsolute  = 0x4C;

        static void Read       (AccessHeatMap & map, Word address)             { map.OnWatchedAccess (address, 0,     BusAccess::Read,  std::nullopt); }
        static void Write      (AccessHeatMap & map, Word address)             { map.OnWatchedAccess (address, 0,     BusAccess::Write, std::nullopt); }
        static void ReadValue  (AccessHeatMap & map, Word address, Byte value) { map.OnWatchedAccess (address, value, BusAccess::Read,  std::nullopt); }
        static void WriteValue (AccessHeatMap & map, Word address, Byte value) { map.OnWatchedAccess (address, value, BusAccess::Write, std::nullopt); }

        //  An instruction as the CPU runs it: the opcode read, its fetch,
        //  then its operand bytes.
        static void Run (AccessHeatMap & map, Word pc, Byte opcode, int operands)
        {
            Read (map, pc);
            map.OnFetch (pc, opcode);

            for (int i = 1; i <= operands; i++)
            {
                Read (map, (Word) (pc + i));
            }
        }



        TEST_METHOD (AnInstructionsBytesAreExecutedAndItsOperandIsRead)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            // $0300: LDA $2000
            Run  (map, 0x0300, kLdaAbsolute, 2);
            Read (map, 0x2000);
            map.Fold (0);

            for (Word address = 0x0300; address <= 0x0302; address++)
            {
                Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Execute, address), L"each byte of the instruction ran once");
                Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read,    address), L"an instruction byte is not data");
            }

            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Read,    0x2000));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Execute, 0x2000));
        }



        //  A run of totals is the same as each address's total, and a space
        //  the map doesn't record is all zeros.
        TEST_METHOD (ARunOfTotalsMatchesEachAddresssTotal)
        {
            AccessHeatMap                map;
            std::array<uint32_t, 0x100>  totals = {};



            map.Start (GetCpu65C02InstructionSet(), 0);
            Write (map, 0x2010);
            Write (map, 0x2010);
            Write (map, 0x20FF);
            map.Fold (0);

            map.CopyTotals (HeatSpace::Cpu, HeatKind::Write, 0x2000, totals);

            for (size_t at = 0; at < totals.size(); at++)
            {
                Assert::AreEqual (map.GetTotal (HeatKind::Write, (Word) (0x2000 + at)), (uint64_t) totals[at]);
            }

            Assert::AreEqual (2u, totals[0x10]);
            Assert::AreEqual (1u, totals[0xFF]);

            AccessHeatMap().CopyTotals (HeatSpace::Cpu, HeatKind::Write, 0x2000, totals);
            Assert::AreEqual (0u, totals[0x10], L"zero from a map that is off");
        }


        TEST_METHOD (AWriteIsCountedAsAWrite)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            // $0300: STA $2000
            Run   (map, 0x0300, kStaAbsolute, 2);
            Write (map, 0x2000);
            Write (map, 0x2000);
            map.Fold (0);

            Assert::AreEqual (2.0f, map.GetHeat (HeatKind::Write, 0x2000));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read,  0x2000));
        }



        //  A store through a pointer reads its target before it writes it, as
        //  the CPU does; that read is not data, and RAM nothing wrote is not
        //  read before written by it. A read-modify-write's read is data.
        TEST_METHOD (AStoresReadOfItsTargetIsNotData)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            // $0300: STA ($06),Y, the pointer read, then the target read
            // and written.
            Run   (map, 0x0300, kStaIndirectY, 1);
            Read  (map, 0x0006);
            Read  (map, 0x0007);
            Read  (map, 0x2000);
            Write (map, 0x2000);

            // $0302: INC $2001
            Run   (map, 0x0302, kIncAbsolute, 2);
            Read  (map, 0x2001);
            Write (map, 0x2001);
            map.Fold (0);

            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Read,          0x0006), L"the pointer is data");
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read,          0x2000), L"the store's read of its target");
            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Write,         0x2000));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::UnwrittenRead, 0x2000), L"not read before written");
            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Read,          0x2001), L"INC reads what it changes");
            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Write,         0x2001));
        }



        //  Each address keeps the instruction that last wrote it and the one
        //  that last read it as data, with where it stood and its cycle; an
        //  opcode's read is the fetch's, not the instruction before's.
        TEST_METHOD (TheLastWriterAndReaderOfAnAddressAreKept)
        {
            AccessHeatMap   map;
            uint64_t        position = 10;
            uint64_t        cycles   = 500;
            HeatLastAccess  access;



            map.SetPositionSource (&position);
            map.SetCycleSource    (&cycles);
            map.Start (GetCpu65C02InstructionSet(), 0);

            // $0300: STA $2000
            Run   (map, 0x0300, kStaAbsolute, 2);
            Write (map, 0x2000);

            position = 11;
            cycles   = 504;

            // $0303: LDA $2000, then $0306: NOP, whose opcode comes as a read
            // before its fetch takes the read back.
            Run  (map, 0x0303, kLdaAbsolute, 2);
            Read (map, 0x2000);

            position = 12;
            cycles   = 508;

            Run (map, 0x0306, kNop, 0);

            position = 13;

            Assert::IsTrue   (map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access) == HeatAccessState::Found, L"written");
            Assert::AreEqual ((Word) 0x0300,    access.GetPc());
            Assert::AreEqual ((uint64_t) 10,    access.GetPosition());
            Assert::AreEqual ((uint64_t) 500,   access.cycle);

            Assert::IsTrue   (map.GetLastAccess (HeatSpace::Cpu, false, 0x2000, access) == HeatAccessState::Found, L"read");
            Assert::AreEqual ((Word) 0x0303,    access.GetPc());
            Assert::AreEqual ((uint64_t) 11,    access.GetPosition());
            Assert::AreEqual ((uint64_t) 504,   access.cycle);

            Assert::IsFalse  (map.GetLastAccess (HeatSpace::Cpu, false, 0x0306, access) == HeatAccessState::Found, L"an opcode is executed, not read");
            Assert::IsFalse  (map.GetLastAccess (HeatSpace::Cpu, true,  0x2001, access) == HeatAccessState::Found, L"untouched");

            //  As of a position before the write, it has not happened.
            position = 10;
            Assert::AreEqual ((int) HeatAccessState::Unknown, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access), L"as of its own position, the access before it is not in the map");

            //  A reset shows nothing from before it.
            position = 13;
            map.Reset();
            Assert::IsFalse  (map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access) == HeatAccessState::Found, L"from before the reset");
        }



        //  A replay of the past makes accesses at earlier positions, which
        //  leave a later record in place: the record is the last up to the
        //  furthest the machine ran, and unknown before it. History cut at a
        //  position forgets the records from there on.
        TEST_METHOD (ARecordOnlyMovesLaterAndACutForgetsTheFuture)
        {
            AccessHeatMap   map;
            uint64_t        position = 10;
            HeatLastAccess  access;



            map.SetPositionSource (&position);
            map.Start (GetCpu65C02InstructionSet(), 0);

            position = 50;
            Run   (map, 0x0300, kStaAbsolute, 2);
            Write (map, 0x2000);

            position = 20;
            Run   (map, 0x0400, kStaAbsolute, 2);
            Write (map, 0x2000);

            position = 60;
            Assert::AreEqual ((int) HeatAccessState::Found, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access));
            Assert::AreEqual ((Word) 0x0300, access.GetPc(), L"the replay's earlier write left the later one");

            position = 30;
            Assert::AreEqual ((int) HeatAccessState::Unknown, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access), L"before the later record, unknown");

            map.ForgetAccessesFrom (40);
            position = 60;
            Assert::AreEqual ((int) HeatAccessState::Unknown, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access), L"a record from a future dropped is forgotten");

            Run   (map, 0x0500, kStaAbsolute, 2);
            Write (map, 0x2000);
            position = 61;
            Assert::AreEqual ((int) HeatAccessState::Found, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access), L"and set again by the next write");
            Assert::AreEqual ((Word) 0x0500, access.GetPc());
        }



        //  History cut one keyframe at a time cuts the map again and again at
        //  or after a cut already made, with no access stored between: only
        //  the first walks the entries. An access stored after a cut is
        //  cleared by the next cut before it.
        TEST_METHOD (ACutRepeatedWithNoAccessBetweenIsQuick)
        {
            AccessHeatMap   map;
            uint64_t        position = 10;
            HeatLastAccess  access;
            ULONGLONG       start    = 0;
            ULONGLONG       elapsed  = 0;



            map.SetPositionSource (&position);
            map.Start (GetCpu65C02InstructionSet(), 0);

            position = 50;
            Run   (map, 0x0300, kStaAbsolute, 2);
            Write (map, 0x2000);

            start = GetTickCount64();

            for (int i = 0; i < 2000; i++)
            {
                map.ForgetAccessesFrom (40);
            }

            elapsed = GetTickCount64() - start;

            Assert::IsTrue (elapsed < 1000, std::format (L"{} ms for the cuts", elapsed).c_str());

            position = 60;
            Run   (map, 0x0500, kStaAbsolute, 2);
            Write (map, 0x2000);

            map.ForgetAccessesFrom (55);
            position = 61;
            Assert::AreEqual ((int) HeatAccessState::Unknown, (int) map.GetLastAccess (HeatSpace::Cpu, true, 0x2000, access), L"the write after the first cut is forgotten by the next");
        }



        TEST_METHOD (AReadOfTheNextAddressAfterAOneByteInstructionIsData)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            //  A NOP takes no operand, so a read of the byte after it is not
            //  part of it.
            Run  (map, 0x0300, kNop, 0);
            Read (map, 0x0301);
            map.Fold (0);

            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Execute, 0x0300));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Execute, 0x0301));
            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Read,    0x0301));
        }



        TEST_METHOD (HeatFadesByTheFramesThatWentBy)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 1000);
            Read (map, 0x2000);
            map.Fold (1000);
            map.Fold (1000 + AccessHeatMap::kCyclesPerFrame);

            Assert::AreEqual ((float) map.GetFadePerFrame(), map.GetHeat (HeatKind::Read, 0x2000), 1e-5f);

            map.Fold (1000 + AccessHeatMap::kCyclesPerFrame * 10000);
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read, 0x2000), L"a long-untouched address is cold again");
        }



        TEST_METHOD (ACycleCountThatWentBackFadesNothing)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 50000);
            Write (map, 0x2000);
            map.Fold (50000);
            map.Fold (10);

            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Write, 0x2000));
        }



        TEST_METHOD (AMapThatIsOffHoldsNothingAndCountsNothing)
        {
            AccessHeatMap      map;
            std::vector<Byte>  levels;



            Read (map, 0x2000);
            map.Fold (0);
            map.GetLevels (HeatKind::Read, levels);

            Assert::IsFalse (map.IsOn());
            Assert::IsTrue  (levels.empty());

            map.Start (GetCpu65C02InstructionSet(), 0);
            Read (map, 0x2000);
            map.Stop();

            Assert::IsFalse (map.IsOn());
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read, 0x2000));
        }



        TEST_METHOD (LevelsRiseWithHeatFromOneToTheTop)
        {
            constexpr double  kTop = 4096.0;



            Assert::AreEqual ((Byte) 0,   AccessHeatMap::ToLevel (0.0,   kTop));
            Assert::AreEqual ((Byte) 1,   AccessHeatMap::ToLevel (0.02,  kTop), L"any warm address shows");
            Assert::AreEqual ((Byte) 255, AccessHeatMap::ToLevel (kTop,  kTop));
            Assert::AreEqual ((Byte) 255, AccessHeatMap::ToLevel (kTop * 10, kTop));
            Assert::IsTrue   (AccessHeatMap::ToLevel (5.0, kTop) < AccessHeatMap::ToLevel (500.0, kTop));
        }



        TEST_METHOD (LevelsHoldOneEntryPerAddress)
        {
            AccessHeatMap      map;
            std::vector<Byte>  levels;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Write (map, 0xFFFF);
            map.Fold (0);
            map.GetLevels (HeatKind::Write, levels);

            Assert::AreEqual (AccessHeatMap::kAddressCount, levels.size());
            Assert::AreEqual (AccessHeatMap::ToLevel (map.GetRate (HeatKind::Write, 0xFFFF), AccessHeatMap::kHottestPerSecond), levels[0xFFFF]);
            Assert::AreEqual ((Byte) 0, levels[0xFFFE]);
        }



        //  About the top rate, in accesses a frame.
        static constexpr int  kHottestPerFrame = (int) (AccessHeatMap::kHottestPerSecond / AccessHeatMap::kFramesPerSecond) + 1;

        //  The cycles in a stretch of machine time.
        static uint64_t GetCycles (double seconds)
        {
            return (uint64_t) (seconds * AccessHeatMap::kCyclesPerSecond);
        }

        //  One address read `perFrame` times a frame for `frames` frames,
        //  folded each frame, starting at cycle 0.
        static void Feed (AccessHeatMap & map, Word address, int perFrame, int frames)
        {
            for (int frame = 1; frame <= frames; frame++)
            {
                for (int i = 0; i < perFrame; i++)
                {
                    Read (map, address);
                }

                map.Fold ((uint64_t) frame * AccessHeatMap::kCyclesPerFrame);
            }
        }



        TEST_METHOD (TheDefaultFadeKeepsASingleAccessForTenSeconds)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Read (map, 0x2000);
            map.Fold (0);

            map.Fold (GetCycles (9.5));
            Assert::IsTrue (map.GetHeat (HeatKind::Read, 0x2000) > 0.0f, L"still on the map after nine and a half seconds");

            map.Fold (GetCycles (10.5));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read, 0x2000), L"gone after ten");
        }



        TEST_METHOD (AFoldVisitsOnlyTheEntriesWithHeatUntilTheyGoCold)
        {
            AccessHeatMap      map;
            std::vector<Byte>  levels;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Assert::AreEqual ((size_t) 0, map.GetListedCount(), L"nothing to fold on a fresh map");

            Read  (map, 0x2000);
            Read  (map, 0x2000);
            Write (map, 0x3000);
            Assert::AreEqual ((size_t) 3, map.GetListedCount(), L"a read and a write, the write counted as a change too, listed once each");

            map.Fold (0);
            Assert::AreEqual ((size_t) 3, map.GetListedCount(), L"warm, they stay listed");

            map.GetLevels (HeatKind::Read, levels);
            Assert::IsTrue   (levels[0x2000] > 0);
            Assert::AreEqual ((Byte) 0, levels[0x2001]);

            map.Fold (GetCycles (25.0));
            Assert::AreEqual ((size_t) 0, map.GetListedCount(), L"cold, they leave the list");
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read, 0x2000));
            Assert::AreEqual ((uint64_t) 2, map.GetTotal (HeatKind::Read, 0x2000), L"the totals keep them");

            Read (map, 0x2000);
            map.Fold (GetCycles (25.5));
            Assert::AreEqual ((size_t) 1, map.GetListedCount(), L"touched again, listed again");
            Assert::AreEqual ((uint64_t) 3, map.GetTotal (HeatKind::Read, 0x2000));

            map.Reset();
            Assert::AreEqual ((size_t) 0, map.GetListedCount(), L"a reset leaves nothing to fold");
        }



        TEST_METHOD (TheFadeTimeIsHowLongASingleAccessStays)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);
            map.SetFadeSeconds (30.0);
            Read (map, 0x2000);
            map.Fold (0);

            map.Fold (GetCycles (29.0));
            Assert::IsTrue (map.GetHeat (HeatKind::Read, 0x2000) > 0.0f);

            map.Fold (GetCycles (31.0));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Read, 0x2000));
        }



        TEST_METHOD (ABusyAddressDimsStepByStepOnceLeft)
        {
            AccessHeatMap      map;
            std::vector<Byte>  levels;
            Byte               busy    = 0;
            Byte               later   = 0;
            Byte               latest  = 0;
            uint64_t           stopped = 0;



            //  At the top rate long enough to settle at a two-second fade.
            map.Start (GetCpu65C02InstructionSet(), 0);
            map.SetFadeSeconds (2.0);
            Feed (map, 0x2000, kHottestPerFrame, 200);
            stopped = 200 * AccessHeatMap::kCyclesPerFrame;

            map.GetLevels (HeatKind::Read, levels);
            busy = levels[0x2000];

            map.Fold (stopped + GetCycles (0.5));
            map.GetLevels (HeatKind::Read, levels);
            later = levels[0x2000];

            map.Fold (stopped + GetCycles (1.5));
            map.GetLevels (HeatKind::Read, levels);
            latest = levels[0x2000];

            Assert::AreEqual ((Byte) 255, busy, L"a busy address is at the top");
            Assert::IsTrue   (later < busy && later > 0, L"left half a second, it has dimmed but still shows");
            Assert::IsTrue   (latest < later && latest > 0, L"left a second and a half, dimmer still, and still shows");
        }



        TEST_METHOD (ASteadyRateShowsAtTheSameLevelWhateverTheFade)
        {
            AccessHeatMap      shortFade;
            AccessHeatMap      longFade;
            std::vector<Byte>  shortLevels;
            std::vector<Byte>  longLevels;



            shortFade.Start (GetCpu65C02InstructionSet(), 0);
            longFade.Start  (GetCpu65C02InstructionSet(), 0);
            shortFade.SetFadeSeconds (1.0);
            longFade.SetFadeSeconds  (4.0);

            //  Long enough for the longer fade to settle.
            Feed (shortFade, 0x2000, 20, 400);
            Feed (longFade,  0x2000, 20, 400);

            shortFade.GetLevels (HeatKind::Read, shortLevels);
            longFade.GetLevels  (HeatKind::Read, longLevels);

            Assert::IsTrue (std::abs ((int) shortLevels[0x2000] - (int) longLevels[0x2000]) <= 1, L"the level is the rate's, not the fade's");
            Assert::IsTrue (shortLevels[0x2000] > 1 && shortLevels[0x2000] < 255);
        }



        TEST_METHOD (TotalsNeverFade)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Read  (map, 0x2000);
            Write (map, 0x2001);
            Write (map, 0x2001);
            map.Fold (0);
            map.Fold (GetCycles (1000.0));

            Assert::AreEqual (0.0f,             map.GetHeat  (HeatKind::Read,  0x2000), L"the heat has faded");
            Assert::AreEqual ((uint64_t) 1,     map.GetTotal (HeatKind::Read,  0x2000), L"the total has not");
            Assert::AreEqual ((uint64_t) 2,     map.GetTotal (HeatKind::Write, 0x2001));
        }



        TEST_METHOD (TotalLevelsRiseWithTheLogarithmOfTheCountToTheBusiestAddress)
        {
            AccessHeatMap      map;
            std::vector<Byte>  reads;
            std::vector<Byte>  writes;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Feed (map, 0x2000, 100000, 10);     // a million reads
            Feed (map, 0x3000, 1000, 1);        // a thousand
            Read  (map, 0x4000);                // one
            Write (map, 0x5000);                // one, of another kind
            map.Fold (GetCycles (2000.0));

            map.GetTotalLevels (HeatKind::Read,  reads);
            map.GetTotalLevels (HeatKind::Write, writes);

            Assert::AreEqual ((Byte) 255, reads[0x2000], L"the busiest address is the top");
            Assert::IsTrue   (std::abs ((int) reads[0x3000] - 128) <= 2, L"a thousand is half way to a million on a log scale");
            Assert::IsTrue   (reads[0x4000] >= 1 && reads[0x4000] < reads[0x3000], L"a single access still shows");
            Assert::AreEqual (reads[0x4000], writes[0x5000], L"every kind is measured against the same busiest address");
            Assert::AreEqual ((Byte) 0, reads[0x6000]);
        }



        TEST_METHOD (ResetZeroesTheHeatAndTheTotalsAndKeepsTheMapOn)
        {
            AccessHeatMap      map;
            std::vector<Byte>  levels;



            map.Start (GetCpu65C02InstructionSet(), 0);
            Read (map, 0x2000);
            map.Fold (0);
            Read (map, 0x2001);
            map.Reset();
            map.Fold (0);

            Assert::IsTrue   (map.IsOn());
            Assert::AreEqual (0.0f,         map.GetHeat  (HeatKind::Read, 0x2000));
            Assert::AreEqual ((uint64_t) 0, map.GetTotal (HeatKind::Read, 0x2000));
            Assert::AreEqual ((uint64_t) 0, map.GetTotal (HeatKind::Read, 0x2001), L"a count not yet folded goes too");

            Read (map, 0x2002);
            map.Fold (0);
            map.GetTotalLevels (HeatKind::Read, levels);
            Assert::AreEqual ((Byte) 255, levels[0x2002], L"counting starts over");
        }


        //  Applesoft's statement loop calls CHRGET, which reads the
        //  statement's first token through TXTPTR, then calls the statement
        //  dispatcher from $D820; for a line's first statement the token is
        //  at the line's address plus 4. It is counted as a statement there,
        //  and as a read.
        TEST_METHOD (AStatementIsCountedAtItsFirstToken)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            RunStatement (map, 0x0805);
            RunStatement (map, 0x0805);
            map.Fold (0);

            Assert::AreEqual (2.0f, map.GetHeat (HeatKind::Statement, 0x0805), L"the line ran twice");
            Assert::AreEqual (2.0f, map.GetHeat (HeatKind::Read,      0x0805), L"and its token was read twice");
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Statement, 0x00B8), L"CHRGET's bytes are not a statement");
        }



        //  CHRGET called from inside a statement reads the next token of the
        //  same statement: that is no statement's start.
        TEST_METHOD (ACallOfChrGetFromAStatementIsNoStatement)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            // $D9AA: JSR $00B1, then CHRGET reading $0806.
            Run (map, 0xD9AA, kJsr, 2);
            RunChrGet (map, 0x0806);

            // A statement's start, then a later CHRGET with no dispatch at $D820.
            RunStatement (map, 0x0805);
            RunChrGet    (map, 0x0807);
            map.Fold (0);

            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Statement, 0x0806));
            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Statement, 0x0805));
            Assert::AreEqual (0.0f, map.GetHeat (HeatKind::Statement, 0x0807));
        }



        //  Under ProDOS, BASIC.SYSTEM's statement loop reads the token with
        //  LDA ($B8),Y and jumps to $D820 without calling CHRGET; each of its
        //  statements counts too.
        TEST_METHOD (BasicSystemsStatementsAreCounted)
        {
            AccessHeatMap  map;



            map.Start (GetCpu65C02InstructionSet(), 0);

            Run       (map, 0x9F2F, kLdaIndirectY, 1);
            ReadValue (map, 0x00B8, 0x11);
            ReadValue (map, 0x00B9, 0x08);
            Read      (map, 0x0811);
            Run       (map, 0x9F33, kJmpAbsolute, 2);
            Run       (map, 0xD820, kJsr, 2);
            map.Fold (0);

            Assert::AreEqual (1.0f, map.GetHeat (HeatKind::Statement, 0x0811));
        }



        //  CHRGET as Applesoft has it in zero page: INC $B8, BNE $00B7, then
        //  LDA from the address in $B8 and $B9, which reads the token there.
        static void RunChrGet (AccessHeatMap & map, Word token)
        {
            Run        (map, 0x00B1, kIncZeroPage, 1);
            ReadValue  (map, 0x00B8, (Byte) (token - 1));
            WriteValue (map, 0x00B8, (Byte) token);
            Run        (map, 0x00B3, kBne, 1);
            Read       (map, 0x00B7);
            map.OnFetch (0x00B7, kLdaAbsolute);
            ReadValue  (map, 0x00B8, (Byte) token);
            ReadValue  (map, 0x00B9, (Byte) (token >> 8));
            Read       (map, token);
        }

        //  The statement loop's JSR CHRGET at $D81D, CHRGET reading the
        //  statement's first token, then the JSR to the dispatcher at $D820.
        static void RunStatement (AccessHeatMap & map, Word token)
        {
            Run       (map, 0xD81D, kJsr, 2);
            Write     (map, 0x01FD);
            Write     (map, 0x01FC);
            RunChrGet (map, token);
            Run       (map, 0xD820, kJsr, 2);
        }
    };
}
