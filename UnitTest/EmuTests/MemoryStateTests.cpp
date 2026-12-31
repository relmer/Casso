#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Shell/HostInputGate.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryStateTests
//
//  Save and load of RAM, the //e MMU, the language card, the soft-switch banks
//  and the //c ROM bank. A rig wires the parts the way the //e builder does.
//  The round trips give the source a non-default value in every saved field
//  and the target a different one, load, and compare every field through the
//  parts' own accessors. The run tests save, run a fixed access script, load,
//  and check the same script reads the same bytes, which fails if a load
//  leaves the page tables pointing at the wrong bank.
//
////////////////////////////////////////////////////////////////////////////////

namespace MemoryState
{
    static constexpr HRESULT  kInvalidData = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);

    // Size of a section header: tag, version, payload size.
    static constexpr size_t   kHeaderSize  = sizeof (uint32_t) + sizeof (uint16_t) + sizeof (uint32_t);

    // The soft switch section's bools before its annunciator byte.
    static constexpr size_t   kDisplaySwitches = 4;

    static constexpr Word     kMainRamEnd  = 0xBFFF;
    static constexpr uint64_t kSourceSeed  = 0x0123456789ABCDEFull;
    static constexpr uint64_t kTargetSeed  = 0xFEDCBA9876543210ull;
    static constexpr uint64_t kTriggerAt   = 0x0000000012345678ull;


    ////////////////////////////////////////////////////////////////////////////
    //
    //  MemoryRig
    //
    //  Main RAM, the MMU with its aux RAM and Cxxx router, the language card
    //  and the //e soft-switch bank on one bus, wired to each other, with RAM
    //  seeded from a seed so two rigs differ in every byte.
    //
    ////////////////////////////////////////////////////////////////////////////

    struct MemoryRig
    {
        MemoryBus              bus;
        RamDevice              mainRam  { 0x0000, kMainRamEnd };
        Apple2eMmu             mmu;
        LanguageCard           lc       { bus };
        Apple2eSoftSwitchBank  ssw      { &bus };
        uint64_t               cycle    = 0;

        explicit MemoryRig (uint64_t seed)
        {
            Prng     prng (seed);
            HRESULT  hr   = S_OK;



            mainRam.PowerCycle (prng);
            lc.PowerCycle      (prng);
            mmu.OnPowerCycle   (prng);

            hr = mmu.Initialize (&bus, &mainRam, nullptr, nullptr, &lc, &ssw);
            Assert::AreEqual (S_OK, hr);

            mmu.SetLanguageCard   (&lc);
            lc.SetMmu             (&mmu);
            ssw.SetMmu            (&mmu);
            ssw.SetLanguageCard   (&lc);
            ssw.SetCpuCycleSource (&cycle);
        }

        // Every saved field away from its power-on value.
        void SetEveryField()
        {
            static constexpr Word  kSetSwitches[] =
            {
                0xC050,     // graphics
                0xC053,     // mixed
                0xC055,     // page 2
                0xC057,     // hires
                0xC059,     // AN0 on
                0xC05D,     // AN2 on
                0xC00D,     // 80 columns
                0xC00F,     // alternate character set
                0xC05E,     // double hires
            };

            int  axis = 0;



            mmu.SetRamRd     (true);
            mmu.SetRamWrt    (true);
            mmu.SetAltZp     (true);
            mmu.Set80Store   (true);
            mmu.SetIntCxRom  (true);
            mmu.SetSlotC3Rom (true);
            mmu.SetIntC8Rom  (true);

            // Bank 1, read RAM, two odd reads arm and enable writes.
            lc.Read (0xC08B);
            lc.Read (0xC08B);

            for (Word address : kSetSwitches)
            {
                ssw.Read (address);
            }

            cycle = kTriggerAt;
            ssw.Read (0xC070);

            for (axis = 0; axis < 4; axis++)
            {
                ssw.SetPaddle (axis, static_cast<Byte> (0x10 + axis));
            }
        }

        // Every language-card RAM byte, main and aux, bank 1 and bank 2,
        // read through ReadRam. Leaves the switches changed.
        std::vector<Byte> ReadAllLcRam()
        {
            static constexpr Word  kReadBank[] = { 0xC08B, 0xC083 };
            static constexpr bool  kAltZp[]    = { false, true };

            std::vector<Byte>  bytes;
            uint32_t           address = 0;



            for (bool altZp : kAltZp)
            {
                mmu.SetAltZp (altZp);

                for (Word readBank : kReadBank)
                {
                    lc.Read (readBank);

                    for (address = 0xD000; address <= 0xFFFF; address++)
                    {
                        bytes.push_back (lc.ReadRam (static_cast<Word> (address)));
                    }
                }
            }

            return bytes;
        }

        // The parts in save and load order: RAM, MMU, language card, soft
        // switches, or that list backward. Each part re-derives what it
        // shares with the others, so either order must give the same machine.
        std::vector<IMachineState *> GetParts (bool backward)
        {
            std::vector<IMachineState *>  parts = { &mainRam, &mmu, &lc, &ssw };



            if (backward)
            {
                std::reverse (parts.begin(), parts.end());
            }

            return parts;
        }

        std::vector<Byte> Save (bool backward = false)
        {
            StateWriter  writer;
            HRESULT      hr = S_OK;



            for (IMachineState * part : GetParts (backward))
            {
                hr = part->SaveState (writer);
                Assert::AreEqual (S_OK, hr);
            }

            return writer.GetBytes();
        }

        void Load (const std::vector<Byte> & bytes, bool backward = false)
        {
            StateReader  reader (bytes);
            HRESULT      hr = S_OK;



            for (IMachineState * part : GetParts (backward))
            {
                hr = part->LoadState (reader);
                Assert::AreEqual (S_OK, hr);
            }

            Assert::IsTrue (reader.IsAtEnd());
        }

        // A fixed access script through the bus page tables and the switches.
        // Returns every byte it read, then the state it ends in.
        std::vector<Byte> Run()
        {
            static constexpr Word  kProbes[] = { 0x0010, 0x0150, 0x0400, 0x0800, 0x2000, 0x4000, 0xBF00 };

            std::vector<Byte>  trace;
            std::vector<Byte>  after;
            Word               address = 0;



            for (Word probe : kProbes)
            {
                trace.push_back (bus.ReadByte (probe));
                bus.WriteByte   (probe, static_cast<Byte> (probe ^ 0x5A));
            }

            trace.push_back (lc.ReadRam (0xD000));
            trace.push_back (lc.ReadRam (0xE123));
            lc.WriteRam     (0xD000, 0x77);
            trace.push_back (bus.ReadByte (0xD000));

            mmu.SetAltZp  (false);
            mmu.SetRamRd  (false);
            ssw.Read      (0xC054);
            lc.Read       (0xC083);

            for (Word probe : kProbes)
            {
                trace.push_back (bus.ReadByte (probe));
            }

            trace.push_back (lc.ReadRam (0xD000));
            trace.push_back (bus.ReadByte (0xD000));

            cycle += 0x200;

            for (address = 0xC064; address <= 0xC067; address++)
            {
                trace.push_back (ssw.Read (address));
            }

            after = Save();
            trace.insert (trace.end(), after.begin(), after.end());

            return trace;
        }
    };


    static void AssertSameState (MemoryRig & expected, MemoryRig & actual)
    {
        int  mainDiff = memcmp (expected.mainRam.GetData(), actual.mainRam.GetData(), kMainRamEnd + 1);
        int  auxDiff  = memcmp (expected.mmu.GetAuxBuffer(), actual.mmu.GetAuxBuffer(), 0x10000);
        int  axis     = 0;
        int  index    = 0;



        Assert::AreEqual (0, mainDiff, L"main RAM");

        Assert::AreEqual (expected.mmu.GetRamRd(),     actual.mmu.GetRamRd(),     L"RAMRD");
        Assert::AreEqual (expected.mmu.GetRamWrt(),    actual.mmu.GetRamWrt(),    L"RAMWRT");
        Assert::AreEqual (expected.mmu.GetAltZp(),     actual.mmu.GetAltZp(),     L"ALTZP");
        Assert::AreEqual (expected.mmu.Get80Store(),   actual.mmu.Get80Store(),   L"80STORE");
        Assert::AreEqual (expected.mmu.GetIntCxRom(),  actual.mmu.GetIntCxRom(),  L"INTCXROM");
        Assert::AreEqual (expected.mmu.GetSlotC3Rom(), actual.mmu.GetSlotC3Rom(), L"SLOTC3ROM");
        Assert::AreEqual (expected.mmu.GetIntC8Rom(),  actual.mmu.GetIntC8Rom(),  L"INTC8ROM");
        Assert::AreEqual (0,                           auxDiff,                   L"aux RAM");

        Assert::AreEqual (expected.lc.IsReadRam(),        actual.lc.IsReadRam(),        L"LC read RAM");
        Assert::AreEqual (expected.lc.IsWriteRam(),       actual.lc.IsWriteRam(),       L"LC write RAM");
        Assert::AreEqual (expected.lc.IsBank2(),          actual.lc.IsBank2(),          L"LC bank 2");
        Assert::AreEqual (expected.lc.GetPreWriteCount(), actual.lc.GetPreWriteCount(), L"LC pre-write count");

        Assert::AreEqual (expected.ssw.IsGraphicsMode(),        actual.ssw.IsGraphicsMode(),        L"graphics");
        Assert::AreEqual (expected.ssw.IsMixedMode(),           actual.ssw.IsMixedMode(),           L"mixed");
        Assert::AreEqual (expected.ssw.IsPage2(),               actual.ssw.IsPage2(),               L"page 2");
        Assert::AreEqual (expected.ssw.IsHiresMode(),           actual.ssw.IsHiresMode(),           L"hires");
        Assert::AreEqual (expected.ssw.Is80ColMode(),           actual.ssw.Is80ColMode(),           L"80 columns");
        Assert::AreEqual (expected.ssw.IsDoubleHiRes(),         actual.ssw.IsDoubleHiRes(),         L"double hires");
        Assert::AreEqual (expected.ssw.IsAltCharSet(),          actual.ssw.IsAltCharSet(),          L"alternate character set");
        Assert::IsTrue   (expected.ssw.GetPaddleTimers() == actual.ssw.GetPaddleTimers(),           L"paddle timers");

        for (index = 0; index < AppleSoftSwitchBank::kAnnunciatorCount; index++)
        {
            Assert::AreEqual (expected.ssw.IsAnnunciatorOn (index), actual.ssw.IsAnnunciatorOn (index), L"annunciator");
        }

        for (axis = 0; axis < 4; axis++)
        {
            Assert::AreEqual (expected.ssw.GetPaddle (axis), actual.ssw.GetPaddle (axis), L"paddle position");
        }

        // Last, since reading every bank flips the switches.
        Assert::IsTrue (expected.ReadAllLcRam() == actual.ReadAllLcRam(), L"LC RAM");
    }


    static std::vector<Byte> SaveOne (const IMachineState & part)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = part.SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        return writer.GetBytes();
    }


    // Alternate characters on every line, then graphics from line 100 down.
    static void MakeSplit (ScanlineSwitchTable & table)
    {
        constexpr uint32_t  kSplit      = 100 * VideoTiming::kCyclesPerScanline;
        constexpr uint32_t  kDisplayEnd = VideoTiming::kVblankStartCycle;



        table.Reset    (ScanlineSwitchTable::kAltCharSet);
        table.Advance  (0, 0);
        table.SetState (ScanlineSwitchTable::kGraphics, kSplit, kSplit);
        table.Advance  (kDisplayEnd, kDisplayEnd);
    }


    static void CheckUniform (const ScanlineSwitchTable & table, int expected)
    {
        Assert::IsTrue   (table.IsUniform());
        Assert::AreEqual (expected, static_cast<int> (table.GetLineState (0)));
        Assert::AreEqual (expected, static_cast<int> (table.GetCurrentState()));
    }


    // The //e bank's first layout, with graphics, hires and 80 columns on.
    static void WriteVersionOne (StateWriter & writer)
    {
        constexpr int  kAxes = 4;
        HRESULT        hr    = S_OK;



        writer.BeginSection (Apple2eSoftSwitchBank::kStateTag, 1);
        writer.BeginSection (AppleSoftSwitchBank::kStateTag, 1);
        writer.WriteBool    (true);         // graphics
        writer.WriteBool    (false);        // mixed
        writer.WriteBool    (false);        // page 2
        writer.WriteBool    (true);         // hires
        writer.WriteByte    (0);            // annunciators

        hr = writer.EndSection();
        Assert::AreEqual (S_OK, hr);

        writer.WriteBool   (true);          // 80 columns
        writer.WriteBool   (false);         // double hires
        writer.WriteBool   (false);         // alternate character set
        writer.WriteUInt64 (0);             // paddle trigger cycle

        for (int axis = 0; axis < kAxes; axis++)
        {
            writer.WriteByte (Apple2eSoftSwitchBank::s_knPaddleCenter);
        }

        hr = writer.EndSection();
        Assert::AreEqual (S_OK, hr);
    }


    static HRESULT LoadOne (IMachineState & part, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);



        return part.LoadState (reader);
    }


    // A 16K $C000-$FFFF image whose $C100 and $D000 bytes are both marker.
    static std::vector<Byte> MakeRomBank (Byte marker)
    {
        std::vector<Byte>  image (0x4000, 0x00);



        image[0x0100] = marker;
        image[0x1000] = marker;

        return image;
    }


    TEST_CLASS (MemoryStateTests)
    {
    public:
        TEST_METHOD (RoundTripsEveryField)
        {
            auto               source = std::make_unique<MemoryRig> (kSourceSeed);   // heap: a rig overflows the frame (C6262)
            auto               target = std::make_unique<MemoryRig> (kTargetSeed);
            std::vector<Byte>  bytes;



            source->SetEveryField();
            bytes = source->Save();

            target->Load (bytes);

            AssertSameState (*source, *target);
        }

        TEST_METHOD (AnOldSectionDropsTheClocksJournaledTimes)
        {
            static constexpr size_t  kAuxRamBytes = 0x10000;
            static constexpr Word    kClockPage   = 0xC300;
            static constexpr Word    kReadAddress = 0xC304;
            static constexpr Byte    kRomByte     = 0xA4;
            static constexpr int     kBitCount    = 64;
            static constexpr int     kYearShift   = 56;
            static constexpr int     kSwitchCount = 7;
            static constexpr Byte    kPattern[8]  = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };

            auto                     rig      = std::make_unique<MemoryRig> (kTargetSeed);
            NoSlotClock            * clock    = nullptr;
            HostInputGate            gate;
            InputRecord              stale;
            StateWriter              writer;
            std::vector<Byte>        auxRam   (kAuxRamBytes, 0);
            uint64_t                 bits     = 0;
            HRESULT                  hr       = S_OK;



            rig->mmu.EnableNoSlotClock();
            clock = rig->mmu.GetNoSlotClock();
            clock->SetTimeSource    ([] { HostTime t; t.year = 2026; t.month = 12; t.day = 9; return t; });
            clock->SetHostInputGate (&gate);

            stale.kind = InputKind::ClockRead;
            stale.data = 0;
            (void) clock->ApplyInput (stale);

            //  A section from before the clock was saved.
            writer.BeginSection (Apple2eMmu::kStateTag, 1);

            for (int i = 0; i < kSwitchCount; i++)
            {
                writer.WriteBool (false);
            }

            writer.WriteBytes (auxRam.data(), auxRam.size());
            hr = writer.EndSection();
            Assert::AreEqual (S_OK, hr);

            hr = LoadOne (rig->mmu, writer.GetBytes());
            Assert::AreEqual (S_OK, hr);

            gate.Hold();

            for (int i = 0; i < kBitCount; i++)
            {
                clock->OnInternalRomAccess ((Word) (kClockPage | ((kPattern[i / 8] >> (i % 8)) & 1)), kRomByte);
            }

            for (int i = 0; i < kBitCount; i++)
            {
                bits |= (uint64_t) (clock->OnInternalRomAccess (kReadAddress, kRomByte) & 1) << i;
            }

            gate.Release();

            Assert::AreEqual ((Byte) 0x26, (Byte) (bits >> kYearShift), L"the host's year, not the queued 2000");
        }


        TEST_METHOD (RunAfterLoadMatchesRunAfterSave)
        {
            auto               source = std::make_unique<MemoryRig> (kSourceSeed);   // heap: a rig overflows the frame (C6262)
            auto               fresh  = std::make_unique<MemoryRig> (kTargetSeed);
            std::vector<Byte>  bytes;
            std::vector<Byte>  first;
            std::vector<Byte>  again;
            std::vector<Byte>  elsewhere;



            source->SetEveryField();
            bytes = source->Save();
            first = source->Run();

            source->Load (bytes);
            again = source->Run();

            //  A paddle timer runs against the machine's cycle count.
            fresh->cycle = kTriggerAt;
            fresh->Load (bytes);
            elsewhere = fresh->Run();

            Assert::IsTrue (first == again,     L"same rig after load");
            Assert::IsTrue (first == elsewhere, L"fresh rig after load");
        }


        TEST_METHOD (RunAfterBackwardLoadMatchesRunAfterSave)
        {
            auto               source = std::make_unique<MemoryRig> (kSourceSeed);   // heap: a rig overflows the frame (C6262)
            auto               fresh  = std::make_unique<MemoryRig> (kTargetSeed);
            std::vector<Byte>  bytes;
            std::vector<Byte>  first;
            std::vector<Byte>  elsewhere;



            source->SetEveryField();
            bytes = source->Save (true);
            first = source->Run();

            fresh->cycle = kTriggerAt;
            fresh->Load (bytes, true);
            elsewhere = fresh->Run();

            Assert::IsTrue (first == elsewhere, L"fresh rig after backward load");
        }


        TEST_METHOD (RamOtherRangeFails)
        {
            RamDevice          saved  (0x0000, 0xBFFF);
            RamDevice          loaded (0x0000, 0x7FFF);
            std::vector<Byte>  bytes  = SaveOne (saved);
            HRESULT            hr     = S_OK;



            hr = LoadOne (loaded, bytes);
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (SoftSwitchBadAnnunciatorFails)
        {
            AppleSoftSwitchBank  ssw;
            std::vector<Byte>    bytes = SaveOne (ssw);
            HRESULT              hr    = S_OK;



            bytes[kHeaderSize + kDisplaySwitches] = 1 << AppleSoftSwitchBank::kAnnunciatorCount;

            hr = LoadOne (ssw, bytes);
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (SoftSwitchScanlineTableRoundTrips)
        {
            Apple2eSoftSwitchBank  source;
            Apple2eSoftSwitchBank  target;
            ScanlineSwitchTable    sourceTable;
            ScanlineSwitchTable    targetTable;
            HRESULT                hr = S_OK;



            source.AttachScanlineTable (&sourceTable, nullptr);
            target.AttachScanlineTable (&targetTable, nullptr);
            MakeSplit (sourceTable);

            hr = LoadOne (target, SaveOne (source));

            Assert::AreEqual (S_OK, hr);
            Assert::IsFalse  (targetTable.IsUniform());
            Assert::AreEqual (sourceTable.GetSignature(), targetTable.GetSignature());
        }


        TEST_METHOD (SoftSwitchScanlineTableIsDroppedWithNoneAttached)
        {
            AppleSoftSwitchBank  source;
            AppleSoftSwitchBank  target;
            ScanlineSwitchTable  table;
            HRESULT              hr = S_OK;



            source.AttachScanlineTable (&table, nullptr);
            source.Read (0xC050);

            hr = LoadOne (target, SaveOne (source));

            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue   (target.IsGraphicsMode());
        }


        TEST_METHOD (SoftSwitchStateWithNoTableGivesEveryLineTheLoadedSwitches)
        {
            Apple2eSoftSwitchBank  source;
            Apple2eSoftSwitchBank  target;
            ScanlineSwitchTable    table;
            HRESULT                hr = S_OK;



            source.Read  (0xC050);
            source.Write (0xC00D, 0);

            target.AttachScanlineTable (&table, nullptr);
            MakeSplit (table);

            hr = LoadOne (target, SaveOne (source));

            Assert::AreEqual (S_OK, hr);
            CheckUniform (table, ScanlineSwitchTable::kGraphics | ScanlineSwitchTable::k80Col);
        }


        TEST_METHOD (SoftSwitchVersionOneGivesEveryLineTheLoadedSwitches)
        {
            Apple2eSoftSwitchBank  target;
            ScanlineSwitchTable    table;
            StateWriter            writer;
            HRESULT                hr = S_OK;



            target.AttachScanlineTable (&table, nullptr);
            MakeSplit (table);

            WriteVersionOne (writer);

            hr = LoadOne (target, writer.GetBytes());

            Assert::AreEqual (S_OK, hr);
            CheckUniform (table, ScanlineSwitchTable::kGraphics | ScanlineSwitchTable::kHires | ScanlineSwitchTable::k80Col);
        }


        TEST_METHOD (LanguageCardBadFlagsFail)
        {
            MemoryBus          bus;
            LanguageCard       lc     (bus);
            std::vector<Byte>  bytes  = SaveOne (lc);
            HRESULT            hr     = S_OK;



            bytes[kHeaderSize] = 0x08;

            hr = LoadOne (lc, bytes);
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (LanguageCardBadPreWriteCountFails)
        {
            MemoryBus          bus;
            LanguageCard       lc     (bus);
            std::vector<Byte>  bytes  = SaveOne (lc);
            HRESULT            hr     = S_OK;



            bytes[kHeaderSize + sizeof (Word)] = 3;

            hr = LoadOne (lc, bytes);
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (RomBankRoundTripsAndReapplies)
        {
            auto               sourceBus  = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
            Apple2eMmu         sourceMmu;
            LanguageCard       sourceLc   (*sourceBus);
            Apple2cRomBank     source     (sourceLc, sourceMmu);
            auto               targetBus  = std::make_unique<MemoryBus>();
            Apple2eMmu         targetMmu;
            LanguageCard       targetLc   (*targetBus);
            Apple2cRomBank     target     (targetLc, targetMmu);
            Byte               cxxx       = 0;
            HRESULT            hr         = S_OK;



            source.SetBankImages (MakeRomBank (0xA0), MakeRomBank (0xB1));
            target.SetBankImages (MakeRomBank (0xA0), MakeRomBank (0xB1));
            source.ToggleRomBank();

            hr = LoadOne (target, SaveOne (source));
            Assert::AreEqual (S_OK, hr);

            targetMmu.SetIntCxRom (true);
            Assert::IsTrue (targetMmu.GetCxxxRouter()->TryPeek (0xC100, cxxx));

            Assert::AreEqual<int>  (1,    target.GetCurrentBank());
            Assert::AreEqual<Byte> (0xB1, targetLc.ReadRom (0xD000));
            Assert::AreEqual<Byte> (0xB1, cxxx);
        }


        TEST_METHOD (RomBankPastSecondFails)
        {
            MemoryBus          bus;
            Apple2eMmu         mmu;
            LanguageCard       lc      (bus);
            Apple2cRomBank     romBank (lc, mmu);
            std::vector<Byte>  bytes   = SaveOne (romBank);
            HRESULT            hr      = S_OK;



            bytes.back() = 2;

            hr = LoadOne (romBank, bytes);
            Assert::AreEqual (kInvalidData, hr);
        }
    };
}
