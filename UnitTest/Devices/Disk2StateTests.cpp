#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskTrackSnapshot.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "EmuTests/FluxTestImages.h"

// Disk2Controller carries two DiskImage instances; per-test heap
// allocation would otherwise blow the C6262 stack-frame budget.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2StateTests
//
//  Save and load of the Disk II controller, its two drive engines and the
//  disk media, and the copy-on-write track snapshots keyframes use. Each
//  round trip sets every saved field to a value that differs between source
//  and target, so a field missing from either side fails the compare. The
//  run-ahead tests save, run the drive through reads and guest writes, load,
//  run the same accesses again, and require the same latch values and the
//  same disk bits.
//
////////////////////////////////////////////////////////////////////////////////

namespace Disk2State
{
    static constexpr HRESULT  kInvalidData = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    static constexpr int      kSlot        = 6;
    static constexpr Word     kPhases      = 0xC0E0;
    static constexpr Word     kMotorOn     = 0xC0E9;
    static constexpr Word     kQ6Low       = 0xC0EC;
    static constexpr Word     kQ6High      = 0xC0ED;
    static constexpr Word     kQ7Low       = 0xC0EE;
    static constexpr Word     kQ7High      = 0xC0EF;


    static std::vector<Byte> SavePart (const IMachineState & part)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = part.SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        return writer.GetBytes();
    }


    static std::vector<Byte> SaveWatcher (const Disk2AddressMarkWatcher & watcher)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = watcher.SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        return writer.GetBytes();
    }


    static std::vector<Byte> SaveRecord (const Disk2NibbleRecord & record)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = record.SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        return writer.GetBytes();
    }


    // Loads a blob into a part; on success the part must have consumed it all.
    static HRESULT LoadFrom (IMachineState & target, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);
        HRESULT      hr = S_OK;



        hr = target.LoadState (reader);

        if (SUCCEEDED (hr))
        {
            Assert::IsTrue (reader.IsAtEnd());
        }

        return hr;
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  StateProbeEngine
    //
    //  A drive engine with its state opened up. The bools take the seed's low
    //  four bits, so seeds whose low nibbles are complements differ in every
    //  field.
    //
    ////////////////////////////////////////////////////////////////////////////

    class StateProbeEngine : public Disk2NibbleEngine
    {
    public:
        void Fill (Byte seed)
        {
            constexpr int       kTrackBase  = 10;
            constexpr size_t    kBitBase    = 1000;
            constexpr uint32_t  kRngBase    = 0x13579000u;
            constexpr uint64_t  kCountBase  = 0x0000000100000000ull;
            constexpr Byte      kStateMask  = 0x0F;
            constexpr int       kClockMask  = 0x07;



            m_currentTrack  = kTrackBase + seed % kTrackBase;
            m_motorOn       = (seed & 0x01) != 0;
            m_writeMode     = (seed & 0x02) != 0;
            m_shiftLoadMode = (seed & 0x04) != 0;
            m_latchIsFresh  = (seed & 0x08) != 0;
            m_bitPos        = kBitBase + seed;
            m_lssState      = static_cast<uint8_t> (seed & kStateMask);
            m_lssClock      = seed & kClockMask;
            m_readLatch     = static_cast<uint8_t> (seed + 1);
            m_bus           = static_cast<uint8_t> (seed + 2);
            m_headWindow    = static_cast<uint8_t> (seed + 3);
            m_fakeBitState  = kRngBase + seed;
            m_readNibbles   = kCountBase + seed;
            m_writeNibbles  = kCountBase + seed + 4;

            // The flux fields, with no write held: a held write needs a flux
            // track on an attached disk.
            m_fluxNow              = kCountBase + seed + 5;
            m_fluxDue              = kCountBase + seed + 6;
            m_fluxLastPulse        = kCountBase + seed + 7;
            m_fluxRevUnits         = kCountBase + seed + 8;
            m_fluxCursor.nextIndex = kBitBase + seed + 9;
            m_fluxCursor.tick      = kCountBase + seed + 10;
            m_fluxPulseClock       = kCountBase + seed + 11;
            m_fluxPulseCount       = kCountBase + seed + 12;
            m_burstSlot            = seed % kTrackBase;
            m_burstStart       = kCountBase + seed + 13;
            m_burstBits.assign (seed % kTrackBase + 1, static_cast<uint8_t> (seed & 0x01));

            // A write under way, for the trim as it ends.
            m_trimCells = kBitBase + seed + 14;
            m_trimStart = 1.0 / (seed + 1);

            m_lastStep = (seed & 0x01) != 0 ? 1 : -1;
        }

        void SetFluxIndex (size_t index)
        {
            m_fluxCursor.nextIndex = index;
        }

        size_t  GetFluxIndex() const { return m_fluxCursor.nextIndex; }
        int     GetLastStep()  const { return m_lastStep;             }

        // Replaces an unfinished flux write's cells with count ones.
        void SetHeldCells (size_t count)
        {
            m_burstBits.assign (count, 1);
        }

        void SetBitPosition (size_t bitPos)
        {
            m_bitPos = bitPos;
        }

        void SetHeldStart (uint64_t start)
        {
            m_burstStart = start;
        }

        uint64_t GetHeldStart() const
        {
            return m_burstStart;
        }

        void AssertSameState (const StateProbeEngine & other) const
        {
            Assert::AreEqual (m_currentTrack,         other.m_currentTrack,         L"current track");
            Assert::AreEqual (m_motorOn,              other.m_motorOn,              L"motor on");
            Assert::AreEqual (m_writeMode,            other.m_writeMode,            L"write mode");
            Assert::AreEqual (m_shiftLoadMode,        other.m_shiftLoadMode,        L"shift/load mode");
            Assert::AreEqual (m_latchIsFresh,         other.m_latchIsFresh,         L"latch is fresh");
            Assert::AreEqual (m_bitPos,               other.m_bitPos,               L"bit position");
            Assert::AreEqual (m_lssState,             other.m_lssState,             L"LSS state");
            Assert::AreEqual (m_lssClock,             other.m_lssClock,             L"LSS clock");
            Assert::AreEqual (m_readLatch,            other.m_readLatch,            L"read latch");
            Assert::AreEqual (m_bus,                  other.m_bus,                  L"bus");
            Assert::AreEqual (m_headWindow,           other.m_headWindow,           L"head window");
            Assert::AreEqual (m_fakeBitState,         other.m_fakeBitState,         L"weak-bit generator");
            Assert::AreEqual (m_readNibbles,          other.m_readNibbles,          L"read nibbles");
            Assert::AreEqual (m_writeNibbles,         other.m_writeNibbles,         L"write nibbles");
            Assert::AreEqual (m_fluxNow,              other.m_fluxNow,              L"flux time");
            Assert::AreEqual (m_fluxDue,              other.m_fluxDue,              L"next flux transition");
            Assert::AreEqual (m_fluxLastPulse,        other.m_fluxLastPulse,        L"last flux pulse");
            Assert::AreEqual (m_fluxRevUnits,         other.m_fluxRevUnits,         L"flux revolution");
            Assert::AreEqual (m_fluxCursor.nextIndex, other.m_fluxCursor.nextIndex, L"flux cursor index");
            Assert::AreEqual (m_fluxCursor.tick,      other.m_fluxCursor.tick,      L"flux cursor tick");
            Assert::AreEqual (m_fluxPulseClock,       other.m_fluxPulseClock,       L"flux pulse clock");
            Assert::AreEqual (m_fluxPulseCount,       other.m_fluxPulseCount,       L"flux pulse count");
            Assert::AreEqual (m_burstSlot,            other.m_burstSlot,            L"held write slot");
            Assert::AreEqual (m_burstStart,       other.m_burstStart,       L"held write start");
            Assert::IsTrue   (m_burstBits ==          other.m_burstBits,            L"held write cells");
            Assert::AreEqual (m_trimCells,            other.m_trimCells,            L"cells written since the write began");
            Assert::AreEqual (m_trimStart,            other.m_trimStart,            L"angle the write began at");
            Assert::AreEqual (m_lastStep,             other.m_lastStep,             L"direction of the last step");
        }
    };


    ////////////////////////////////////////////////////////////////////////////
    //
    //  StateProbeController
    //
    //  The controller with each part filled from a seed through the part's
    //  restore methods. Its engines are filled by loading a blob saved from a
    //  filled StateProbeEngine, and compared by their saved blobs, which match
    //  exactly when every engine field does. The address-mark watcher is
    //  filled by feeding it nibbles and compared the same way.
    //
    ////////////////////////////////////////////////////////////////////////////

    class StateProbeController : public Disk2Controller
    {
    public:
        StateProbeController() : Disk2Controller (kSlot) {}

        void Fill (Byte seed)
        {
            constexpr Byte      kPhaseMask     = 0x0F;
            constexpr int       kPhaseIndex    = 0x03;
            constexpr int       kTrackBase     = 20;
            constexpr uint32_t  kSpindownBase  = 500000;
            constexpr uint32_t  kSpinupBase    = 100;
            constexpr uint32_t  kIdleBase      = 50;
            constexpr uint64_t  kSyncBase      = 0x0000ABCD00000000ull;
            StateProbeEngine    engine;
            HRESULT             hr             = S_OK;
            int                 drive          = 0;



            GetLines().Restore (static_cast<uint8_t> (seed & kPhaseMask),
                                seed & kPhaseIndex,
                                (seed & 0x01) != 0,
                                (seed & 0x02) != 0 ? 1 : 0,
                                (seed & 0x04) != 0,
                                (seed & 0x08) != 0);

            GetDrive (0).SetQuarterTrack (kTrackBase + seed % kTrackBase);
            GetDrive (1).SetQuarterTrack (kTrackBase + (seed + 7) % kTrackBase);
            GetCard().Restore (kSpindownBase + seed, kSpinupBase + seed);
            GetSignals().SetIdleWindow (kIdleBase + seed, (seed & 0x01) == 0);
            GetClock().SetLastSync (kSyncBase + seed);

            for (drive = 0; drive < kDriveCount; drive++)
            {
                engine.Fill (static_cast<Byte> (seed + drive * 0x10));

                hr = LoadFrom (GetDrive (drive).GetEngine(), SavePart (engine));
                Assert::AreEqual (S_OK, hr);
            }

            FillWatcher (seed);
            FillRecord (seed);
        }

        // Adds the seed's count of entries, each with fields from the seed, and
        // marks a disk change on one drive.
        void FillRecord (Byte seed)
        {
            Disk2NibbleRecord  & record = GetRecorder().GetNibbleRecord();
            int                  i      = 0;



            for (i = 0; i < seed + 3; i++)
            {
                record.Add (i & 1, static_cast<Byte> (seed + i), static_cast<Byte> (i & 0x0E), static_cast<Word> (seed * 0x100 + i));
            }

            record.NoteDiskChange (seed & 1);
        }

        // Steps the watcher to the seed's quarter track, counts the seed's
        // nibbles toward a stall, and opens a written data field.
        void FillWatcher (Byte seed)
        {
            Disk2AddressMarkWatcher  & watcher = GetRecorder().GetWatcher();
            Byte                       i       = 0;



            watcher.NoteHeadMoved (seed);

            for (i = 0; i < seed; i++)
            {
                watcher.ObserveNibble (0xFF);
            }

            watcher.ObserveWrittenNibble (Disk2AddressMarkWatcher::kAddrMarkPrologue0);
            watcher.ObserveWrittenNibble (Disk2AddressMarkWatcher::kAddrMarkPrologue1);
        }

        const Disk2AddressMarkWatcher & GetWatcher() const
        {
            return GetRecorder().GetWatcher();
        }

        std::vector<Byte> SaveEngine (int drive) const
        {
            return SavePart (GetDrive (drive).GetEngine());
        }

        void AssertSameState (const StateProbeController & other) const
        {
            const Disk2Lines          & lines      = GetLines();
            const Disk2Lines          & otherLines = other.GetLines();
            int                         drive      = 0;



            Assert::AreEqual (lines.GetPhases(),      otherLines.GetPhases(),      L"phases");
            Assert::AreEqual (lines.GetPhase(),       otherLines.GetPhase(),       L"phase");
            Assert::AreEqual (lines.IsMotorOn(),      otherLines.IsMotorOn(),      L"motor on");
            Assert::AreEqual (lines.GetActiveDrive(), otherLines.GetActiveDrive(), L"active drive");
            Assert::AreEqual (lines.IsQ6(),           otherLines.IsQ6(),           L"Q6");
            Assert::AreEqual (lines.IsQ7(),           otherLines.IsQ7(),           L"Q7");

            Assert::AreEqual (GetDrive (0).GetQuarterTrack(), other.GetDrive (0).GetQuarterTrack(), L"drive 1's quarter track");
            Assert::AreEqual (GetDrive (1).GetQuarterTrack(), other.GetDrive (1).GetQuarterTrack(), L"drive 2's quarter track");

            Assert::AreEqual (GetCard().GetMotorSpindownCycles(),  other.GetCard().GetMotorSpindownCycles(),  L"spindown cycles");
            Assert::AreEqual (GetCard().GetMotorSpinupRemaining(), other.GetCard().GetMotorSpinupRemaining(), L"spin-up remaining");

            Assert::AreEqual (GetSignals().IsBusySinceIdle(),    other.GetSignals().IsBusySinceIdle(),    L"busy since idle callback");
            Assert::AreEqual (GetSignals().GetCyclesSinceIdle(), other.GetSignals().GetCyclesSinceIdle(), L"cycles since idle callback");
            Assert::AreEqual (GetClock().GetLastSync(),          other.GetClock().GetLastSync(),          L"last CPU sync");

            for (drive = 0; drive < kDriveCount; drive++)
            {
                Assert::IsTrue (SaveEngine (drive) == other.SaveEngine (drive), L"engine state");
            }

            Assert::IsTrue (SaveWatcher (GetWatcher())                   == SaveWatcher (other.GetWatcher()),                   L"watcher state");
            Assert::IsTrue (SaveRecord  (GetRecorder().GetNibbleRecord()) == SaveRecord  (other.GetRecorder().GetNibbleRecord()), L"the recent nibbles");
        }
    };


    // A 140 KB DOS-order image whose bytes vary, nibblized into the disk.
    static void LoadTestDisk (DiskImage & disk)
    {
        constexpr size_t  kMultiplier = 31;
        std::vector<Byte> raw (DiskImage::kDos33ImageSize);
        size_t            i           = 0;



        for (i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> (i * kMultiplier + (i >> CHAR_BIT));
        }

        disk.LoadFromBytes (DiskFormat::Dsk, raw, "");
        Assert::IsTrue (disk.IsLoaded());
    }


    // A 35-track WOZ, each track 51,200 bits of a varied pattern, mapped at
    // 4N to 4N+3, loaded into the disk.
    static void LoadTestWoz (DiskImage & disk)
    {
        constexpr int                   kTracks    = 35;
        constexpr size_t                kTrackBits = 51200;
        std::vector<WozSyntheticTrack>  tracks (kTracks);
        std::vector<Byte>               woz;
        size_t                          i          = 0;
        int                             n          = 0;



        for (n = 0; n < kTracks; n++)
        {
            tracks[n].data.resize (kTrackBits / CHAR_BIT);

            for (i = 0; i < tracks[n].data.size(); i++)
            {
                tracks[n].data[i] = static_cast<Byte> (0x96 + i * 7 + n);
            }

            tracks[n].bitCount      = kTrackBits;
            tracks[n].quarterTracks = { 4 * n, 4 * n + 1, 4 * n + 2, 4 * n + 3 };
        }

        Assert::AreEqual (S_OK, WozLoader::BuildSyntheticV21 (tracks, woz));

        disk.LoadFromBytes (DiskFormat::Woz, woz, "test.woz");
        Assert::IsTrue (disk.IsLoaded());
    }


    // Steps the selected drive's head outward to `quarterTrack`, a half
    // track at a time. The motor must be on.
    static void StepTo (Disk2Controller & controller, int quarterTrack)
    {
        int  phase = 0;



        while (controller.GetLines().GetQuarterTrack() < quarterTrack)
        {
            phase = ((controller.GetLines().GetQuarterTrack() / 2) + 1) & 3;

            controller.Write (static_cast<Word> (0xC0E1 + phase * 2), 0x00);
            controller.Write (static_cast<Word> (0xC0E0 + phase * 2), 0x00);
        }
    }


    // Writes a run of bits into a track, starting at `start`.
    static void WriteRun (DiskImage & disk, int track, size_t start, size_t count, uint8_t bit)
    {
        size_t  i = 0;



        for (i = 0; i < count; i++)
        {
            disk.WriteBit (track, start + i, bit);
        }
    }


    // Compares every saved field of two disks.
    static void AssertSameMedia (const DiskImage & expected, const DiskImage & actual)
    {
        int  track = 0;



        Assert::AreEqual (expected.GetTrackCount(), actual.GetTrackCount(), L"track count");

        for (track = 0; track < expected.GetTrackCount(); track++)
        {
            Assert::AreEqual (expected.GetTrackBitCount (track), actual.GetTrackBitCount (track), L"track bit count");
            Assert::IsTrue   (expected.GetTrackBits (track) == actual.GetTrackBits (track),        L"track bits");
            Assert::IsTrue   (expected.GetTrackKind (track) == actual.GetTrackKind (track),        L"track kind");
            Assert::IsTrue   (expected.GetFluxTrack (track).GetBytes() == actual.GetFluxTrack (track).GetBytes(), L"flux bytes");
        }

        // The dirty flags say what the host file lacks, so a load does not
        // copy them; DiskDirtyFlagsFollowTheLoadedBits covers them.
        Assert::AreEqual (expected.IsImageWriteProtected(), actual.IsImageWriteProtected(), L"image write protect");
        Assert::AreEqual (expected.IsUserWriteProtected(),  actual.IsUserWriteProtected(),  L"user write protect");
        Assert::AreEqual (expected.GetWriteProtectInfo().readOnlyFile, actual.GetWriteProtectInfo().readOnlyFile, L"read-only file");
        Assert::AreEqual (expected.GetWriteProtectInfo().noPermission, actual.GetWriteProtectInfo().noPermission, L"no permission");
    }


    // Copies a disk's saved fields into another disk with the same medium.
    static void CopyMedia (const DiskImage & source, DiskImage & target)
    {
        std::vector<Byte>  bytes = SavePart (source);
        HRESULT            hr    = S_OK;



        hr = LoadFrom (target, bytes);
        Assert::AreEqual (S_OK, hr);
    }


    // Turns a track into the flux track its bits would be at nominal cells.
    static void MakeFluxTrack (DiskImage & disk, int track)
    {
        disk.SetFluxTrack (track, FluxTestImages::BitsToNominalFlux (disk.GetTrackBits (track), disk.GetTrackBitCount (track)));
        Assert::IsTrue (disk.GetTrackKind (track) == TrackKind::Flux);
    }


    // Puts the controller in write mode and writes `count` bytes.
    static void WriteBytes (Disk2Controller & controller, int count)
    {
        constexpr uint32_t  kByteCycles = 32;
        int                 i           = 0;



        for (i = 0; i < count; i++)
        {
            controller.Write (kQ7High, static_cast<Byte> (0x96 + i));
            controller.Tick (kByteCycles);
        }
    }


    // Runs `count` cells at the head, writing `bit` to each with isWriting.
    static void StepCells (Disk2NibbleEngine & engine, int count, bool isWriting, uint8_t bit)
    {
        int  i = 0;



        for (i = 0; i < count; i++)
        {
            engine.StepCell (isWriting, bit);
        }
    }


    // Writes `count` cells of ones at the head.
    static void WriteCells (Disk2NibbleEngine & engine, int count)
    {
        StepCells (engine, count, true, 1);
    }


    // Writes a whole turn of one bit at a quarter track.
    static void WriteTurn (Disk2NibbleEngine & engine, int position, uint8_t bit)
    {
        size_t  cells = 0;
        size_t  i     = 0;



        engine.SetCurrentTrack (position);
        engine.SetWriteMode    (true);

        cells = engine.GetCurrentTrackBits();

        for (i = 0; i < cells; i++)
        {
            engine.StepCell (true, bit);
        }

        engine.SetWriteMode (false);
    }


    // Finishes a write started before a save, then reads, returning every
    // latch value the CPU saw.
    static std::vector<Byte> FinishWriteAndRead (Disk2Controller & controller)
    {
        constexpr int       kWrites     = 100;
        constexpr int       kReads      = 3000;
        constexpr uint32_t  kReadCycles = 7;
        std::vector<Byte>   seen;
        int                 i           = 0;



        WriteBytes (controller, kWrites);

        seen.push_back (controller.Read (kQ7Low));
        seen.push_back (controller.Read (kQ6Low));

        for (i = 0; i < kReads; i++)
        {
            controller.Tick (kReadCycles);
            seen.push_back (controller.Read (kQ6Low));
        }

        return seen;
    }


    // Drives the controller through a fixed script of reads, a guest write,
    // and more reads, returning every latch value the CPU saw.
    static std::vector<Byte> RunScript (Disk2Controller & controller)
    {
        constexpr int       kReads      = 3000;
        constexpr int       kWrites     = 200;
        constexpr uint32_t  kReadCycles = 7;
        constexpr uint32_t  kByteCycles = 32;
        std::vector<Byte>   seen;
        int                 i           = 0;



        for (i = 0; i < kReads; i++)
        {
            controller.Tick (kReadCycles);
            seen.push_back (controller.Read (kQ6Low));
        }

        seen.push_back (controller.Read (kQ6High));
        seen.push_back (controller.Read (kQ7Low));

        for (i = 0; i < kWrites; i++)
        {
            controller.Write (kQ7High, static_cast<Byte> (0x96 + i));
            controller.Tick (kByteCycles);
        }

        seen.push_back (controller.Read (kQ7Low));
        seen.push_back (controller.Read (kQ6Low));

        for (i = 0; i < kReads; i++)
        {
            controller.Tick (kReadCycles);
            seen.push_back (controller.Read (kQ6Low));
        }

        return seen;
    }


    TEST_CLASS (Disk2StateTests)
    {
    public:
        TEST_METHOD (EngineRoundTripsEveryField)
        {
            constexpr Byte     kSeed       = 0x35;
            constexpr Byte     kTargetSeed = 0x4A;
            StateProbeEngine   source;
            StateProbeEngine   target;
            HRESULT            hr          = S_OK;



            source.Fill (kSeed);
            target.Fill (kTargetSeed);

            hr = LoadFrom (target, SavePart (source));
            Assert::AreEqual (S_OK, hr);

            source.AssertSameState (target);
        }


        TEST_METHOD (ControllerRoundTripsEveryField)
        {
            constexpr Byte                  kSeed       = 0x35;
            constexpr Byte                  kTargetSeed = 0x4A;
            auto                            source      = std::make_unique<StateProbeController>();
            auto                            target      = std::make_unique<StateProbeController>();
            HRESULT                         hr          = S_OK;



            source->Fill (kSeed);
            target->Fill (kTargetSeed);

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr);

            source->AssertSameState (*target);
        }


        //  A head at the outer stop, quarter track 158, saves and loads.
        TEST_METHOD (ControllerHeadAtTheOuterStopRoundTrips)
        {
            constexpr int  kOuterStopHalfTracks = 79;
            auto           source               = std::make_unique<Disk2Controller> (6);
            auto           target               = std::make_unique<Disk2Controller> (6);
            int            i                    = 0;
            int            phase                = 0;
            HRESULT        hr                   = S_OK;



            source->Write (0xC0E9, 0x00);      // motor on: the stepper works only then

            for (i = 0; i < kOuterStopHalfTracks; i++)
            {
                phase = ((source->GetLines().GetQuarterTrack() / 2) + 1) & 3;

                source->Write (static_cast<Word> (0xC0E1 + phase * 2), 0x00);
                source->Write (static_cast<Word> (0xC0E0 + phase * 2), 0x00);
            }

            Assert::AreEqual (158, source->GetLines().GetQuarterTrack(), L"the head is at the outer stop");

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr, L"the state loads");
            Assert::AreEqual (158, target->GetLines().GetQuarterTrack(), L"with the head at the outer stop");
        }


        //  A version 1 state has no watcher section: it loads, and the
        //  watcher starts at rest over the loaded head position.
        TEST_METHOD (ControllerVersionOneLoadsWithTheWatcherAtRest)
        {
            constexpr uint16_t        kVersionOne   = 1;
            constexpr Byte            kQuarterTrack = 24;
            constexpr Byte            kTargetSeed   = 0x4A;
            auto                      target        = std::make_unique<StateProbeController>();
            Disk2NibbleEngine         engine;
            Disk2AddressMarkWatcher   expected;
            StateWriter               writer;
            HRESULT                   hr            = S_OK;
            int                       drive         = 0;



            target->Fill (kTargetSeed);

            writer.BeginSection (Disk2Controller::kStateTag, kVersionOne);
            writer.WriteByte    (0);                // phases
            writer.WriteByte    (0);                // phase
            writer.WriteByte    (kQuarterTrack);
            writer.WriteBool    (false);            // motor on
            writer.WriteUInt32  (0);                // spin-down cycles
            writer.WriteUInt32  (0);                // spin-up remaining
            writer.WriteByte    (0);                // active drive
            writer.WriteBool    (false);            // Q6
            writer.WriteBool    (false);            // Q7
            writer.WriteBool    (false);            // IWM mode
            writer.WriteByte    (0);                // IWM mode register
            writer.WriteUInt32  (0);                // cycles since idle callback
            writer.WriteBool    (false);            // busy since idle callback
            writer.WriteUInt64  (0);                // last CPU sync

            for (drive = 0; drive < Disk2Controller::kDriveCount; drive++)
            {
                hr = engine.SaveState (writer);
                Assert::AreEqual (S_OK, hr);
            }

            hr = writer.EndSection();
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*target, writer.GetBytes());
            Assert::AreEqual (S_OK, hr);

            expected.NoteHeadMoved (kQuarterTrack);
            Assert::IsTrue (SaveWatcher (expected) == SaveWatcher (target->GetWatcher()), L"watcher at rest");
        }


        //  Before version 3 one head position served both drives: each drive
        //  takes it, and the drive not selected has its engine moved there.
        TEST_METHOD (ControllerVersionsBeforeThreeLoadBothHeadsAtTheOnePosition)
        {
            constexpr Byte  kQuarterTrack = 24;
            constexpr Byte  kTargetSeed   = 0x4A;



            for (uint16_t version : { (uint16_t) 1, (uint16_t) 2 })
            {
                for (Byte activeDrive : { (Byte) 0, (Byte) 1 })
                {
                    auto     target = std::make_unique<StateProbeController>();
                    HRESULT  hr     = S_OK;



                    target->Fill (kTargetSeed);

                    hr = LoadFrom (*target, MakeOldState (version, kQuarterTrack, activeDrive));
                    Assert::AreEqual (S_OK, hr);

                    Assert::AreEqual ((int) kQuarterTrack, target->GetDrive (0).GetQuarterTrack(), L"drive 1's head");
                    Assert::AreEqual ((int) kQuarterTrack, target->GetDrive (1).GetQuarterTrack(), L"drive 2's head");
                    Assert::AreEqual ((int) kQuarterTrack, target->GetDrive (activeDrive ^ 1).GetEngine().GetCurrentTrack(), L"the other drive's engine");
                    Assert::AreEqual ((uint64_t) 0,        target->GetRecorder().GetNibbleRecord().GetCount(), L"no recent nibbles");
                }
            }
        }


        //  A state of an earlier version, with every field but the head and
        //  the drive select at rest, and the watcher's section from version 2.
        static std::vector<Byte> MakeOldState (uint16_t version, Byte quarterTrack, Byte activeDrive)
        {
            constexpr uint16_t        kFirstWithWatcher = 2;
            Disk2NibbleEngine         engine;
            Disk2AddressMarkWatcher   watcher;
            StateWriter               writer;
            HRESULT                   hr                = S_OK;
            int                       drive             = 0;



            writer.BeginSection (Disk2Controller::kStateTag, version);
            writer.WriteByte    (0);                // phases
            writer.WriteByte    (0);                // phase
            writer.WriteByte    (quarterTrack);
            writer.WriteBool    (false);            // motor on
            writer.WriteUInt32  (0);                // spin-down cycles
            writer.WriteUInt32  (0);                // spin-up remaining
            writer.WriteByte    (activeDrive);
            writer.WriteBool    (false);            // Q6
            writer.WriteBool    (false);            // Q7
            writer.WriteBool    (false);            // IWM mode
            writer.WriteByte    (0);                // IWM mode register
            writer.WriteUInt32  (0);                // cycles since idle callback
            writer.WriteBool    (false);            // busy since idle callback
            writer.WriteUInt64  (0);                // last CPU sync

            for (drive = 0; drive < Disk2Controller::kDriveCount; drive++)
            {
                hr = engine.SaveState (writer);
                Assert::AreEqual (S_OK, hr);
            }

            if (version >= kFirstWithWatcher)
            {
                hr = watcher.SaveState (writer);
                Assert::AreEqual (S_OK, hr);
            }

            hr = writer.EndSection();
            Assert::AreEqual (S_OK, hr);

            return writer.GetBytes();
        }


        TEST_METHOD (ControllerWithOtherIwmWiringFails)
        {
            auto     source = std::make_unique<Disk2Controller> (kSlot);
            auto     target = std::make_unique<Disk2Controller> (kSlot);
            HRESULT  hr     = S_OK;



            source->SetIwmMode (true);

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (EngineBitCursorPastTrackFails)
        {
            constexpr size_t   kPastEnd = 0x7FFFFFFF;
            auto               disk     = std::make_unique<DiskImage>();
            StateProbeEngine   source;
            StateProbeEngine   target;
            HRESULT            hr       = S_OK;



            LoadTestDisk (*disk);
            target.SetDiskImage (disk.get());

            // No disk on the source, so its cursor is unchecked when saved;
            // the target's track is far shorter than the cursor.
            source.Fill (0);
            source.SetBitPosition (kPastEnd);

            hr = LoadFrom (target, SavePart (source));
            Assert::AreEqual (kInvalidData, hr);
        }

        TEST_METHOD (DiskRoundTripsEveryField)
        {
            constexpr int       kWrittenTrack = 3;
            constexpr int       kResizedTrack = 7;
            constexpr size_t    kResizedBits  = 50000;
            constexpr size_t    kRunStart     = 100;
            constexpr size_t    kRunLength    = 64;
            auto                source        = std::make_unique<DiskImage>();
            auto                target        = std::make_unique<DiskImage>();
            HRESULT             hr            = S_OK;



            LoadTestDisk (*source);
            LoadTestDisk (*target);

            // Source: guest writes on one track, a track of another length,
            // and both write-protect flags set. Target: a different track
            // dirty and no flags, so every field differs.
            WriteRun (*source, kWrittenTrack, kRunStart, kRunLength, 1);
            source->ResizeTrack (kResizedTrack, kResizedBits);
            source->SetImageWriteProtected (true);
            source->SetUserWriteProtected  (true);
            source->SetFileWriteProtect    (true, true);

            WriteRun (*target, kResizedTrack, kRunStart, kRunLength, 0);
            target->ClearDirty();

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr);

            AssertSameMedia (*source, *target);
        }


        //  A version 4 state has no host file protection, so after its load
        //  the disk has the file's present protection.
        TEST_METHOD (AfterAnOlderDiskStateTheFilesPresentProtectionApplies)
        {
            constexpr size_t    kVersionOffset = 4;
            constexpr size_t    kSizeOffset    = 6;
            constexpr size_t    kAdded         = 2 + DiskImage::kDefaultTrackCount;
            auto                source         = std::make_unique<DiskImage>();
            auto                target         = std::make_unique<DiskImage>();
            std::vector<Byte>   state;
            uint32_t            size           = 0;
            HRESULT             hr             = S_OK;



            LoadTestDisk (*source);
            LoadTestDisk (*target);
            target->SetFileWriteProtect (true, false);

            state = SavePart (*source);
            state.resize (state.size() - kAdded);
            state[kVersionOffset] = 4;

            memcpy (&size, &state[kSizeOffset], sizeof (size));
            size -= (uint32_t) kAdded;
            memcpy (&state[kSizeOffset], &size, sizeof (size));

            hr = LoadFrom (*target, state);
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue (target->GetWriteProtectInfo().readOnlyFile);
        }


        //  A flux track's kind and bytes are saved, so a load puts back a
        //  guest write spliced into one and turns a track that became flux
        //  since the save back into bits.
        TEST_METHOD (DiskRoundTripsFluxTracks)
        {
            constexpr int       kFluxTrack  = 2;
            constexpr int       kOtherTrack = 4;
            constexpr uint64_t  kSpliceTick = 5000;
            constexpr size_t    kSpliceBits = 64;
            auto                source      = std::make_unique<DiskImage>();
            auto                target      = std::make_unique<DiskImage>();
            std::vector<Byte>   unspliced;
            HRESULT             hr          = S_OK;



            LoadTestDisk (*source);
            LoadTestDisk (*target);

            MakeFluxTrack (*source, kFluxTrack);
            unspliced = source->GetFluxTrack (kFluxTrack).GetBytes();
            source->SpliceFluxBulk (kFluxTrack, kSpliceTick * FluxTrack::kCellDenominator, std::vector<uint8_t> (kSpliceBits, 1));
            Assert::IsFalse (source->GetFluxTrack (kFluxTrack).GetBytes() == unspliced, L"the splice changed the flux");

            MakeFluxTrack (*target, kOtherTrack);
            target->ClearDirty();

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr);

            AssertSameMedia (*source, *target);
            Assert::IsTrue (target->IsTrackDirty (kFluxTrack),  L"the load changed this track to flux");
            Assert::IsTrue (target->IsTrackDirty (kOtherTrack), L"and this one back to bits");
        }


        //  A write over the end of the turn moves the start of the turn into
        //  the track's bytes. The state has how far.
        TEST_METHOD (DiskRoundTripsAFluxTracksIndexTick)
        {
            constexpr int       kFluxTrack   = 2;
            constexpr uint64_t  kTicksBefore = 1000;
            constexpr size_t    kZeroCells   = 48;
            constexpr size_t    kOnes        = 16;
            auto                source       = std::make_unique<DiskImage>();
            auto                target       = std::make_unique<DiskImage>();
            std::vector<uint8_t>  cells (kZeroCells, 0);
            uint64_t            start        = 0;
            HRESULT             hr           = S_OK;



            LoadTestDisk (*source);
            LoadTestDisk (*target);
            MakeFluxTrack (*source, kFluxTrack);

            cells.resize (kZeroCells + kOnes, 1);
            start = source->GetFluxTrack (kFluxTrack).GetRevolutionTicks() - kTicksBefore;
            source->SpliceFluxBulk (kFluxTrack, start * FluxTrack::kCellDenominator, cells);
            Assert::AreNotEqual ((uint64_t) 0, source->GetFluxTrack (kFluxTrack).GetIndexTick(), L"the turn starts inside the first gap");

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr);

            AssertSameMedia (*source, *target);
            Assert::AreEqual (source->GetFluxTrack (kFluxTrack).GetIndexTick(), target->GetFluxTrack (kFluxTrack).GetIndexTick());
        }


        TEST_METHOD (EngineLoadsAnEarlierVersionsWriteStart)
        {
            constexpr size_t    kVersionOffset = 4;
            constexpr Byte      kTickVersion   = 6;
            constexpr uint64_t  kStartTick     = 5000;
            auto                disk           = std::make_unique<DiskImage>();
            StateProbeEngine    source;
            StateProbeEngine    target;
            std::vector<Byte>   state;
            HRESULT             hr             = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            source.SetDiskImage (disk.get());
            source.SetMotorOn   (true);
            WriteCells (source, 1);
            source.SetHeldStart (kStartTick);

            state                 = SavePart (source);
            state[kVersionOffset] = kTickVersion;

            target.SetDiskImage (disk.get());
            hr = LoadFrom (target, state);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (kStartTick * FluxTrack::kCellDenominator, target.GetHeldStart(), L"the start in 1/45-tick units");
        }


        //  Saved in the middle of a guest write to a flux track, the drive
        //  runs the same from the load: the flux timeline and the write held
        //  for the track are part of the state.
        TEST_METHOD (FluxDriveRunsTheSameAfterLoadMidWrite)
        {
            constexpr int       kWritesBeforeSave = 100;
            auto                controller        = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk              = controller->GetDrive (0).GetDisk();
            std::vector<Byte>   savedDisk;
            std::vector<Byte>   savedController;
            std::vector<Byte>   firstRun;
            std::vector<Byte>   secondRun;
            std::vector<Byte>   firstMedia;
            std::vector<Byte>   secondMedia;
            HRESULT             hr                = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            controller->Read (kMotorOn);
            RunScript (*controller);

            controller->Read (kQ6High);
            controller->Read (kQ7Low);
            WriteBytes (*controller, kWritesBeforeSave);

            Assert::IsTrue (controller->GetDrive (0).GetEngine().IsOnFluxTrack(), L"the head is over the flux track");

            savedDisk       = SavePart (*disk);
            savedController = SavePart (*controller);

            firstRun   = FinishWriteAndRead (*controller);
            firstMedia = SavePart (*disk);

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*controller, savedController);
            Assert::AreEqual (S_OK, hr);

            secondRun   = FinishWriteAndRead (*controller);
            secondMedia = SavePart (*disk);

            Assert::IsFalse (firstMedia == savedDisk,   L"the write after the save reached the disk");
            Assert::IsTrue  (firstRun   == secondRun,   L"latch values after load");
            Assert::IsTrue  (firstMedia == secondMedia, L"disk flux after load");
        }


        //  Saved in the middle of a write between two tracks, the drive trims
        //  the same stretch from the tracks beside it as the write ends.
        TEST_METHOD (HalfTrackWriteTrimsTheSameAfterLoadMidWrite)
        {
            constexpr int       kHalfTrack        = 10;
            constexpr int       kTrackBeside      = 2;
            constexpr int       kCellsBeforeSave  = 4000;
            constexpr int       kCellsAfterSave   = 1000;
            auto                disk              = std::make_unique<DiskImage>();
            Disk2NibbleEngine   engine;
            std::vector<Byte>   savedDisk;
            std::vector<Byte>   savedEngine;
            std::vector<Byte>   besideAtSave;
            std::vector<Byte>   firstMedia;
            HRESULT             hr                = S_OK;



            LoadTestDisk (*disk);

            engine.SetDiskImage    (disk.get());
            engine.SetMotorOn      (true);
            engine.SetCurrentTrack (kHalfTrack);
            engine.SetWriteMode    (true);

            WriteCells (engine, kCellsBeforeSave);

            savedDisk    = SavePart (*disk);
            savedEngine  = SavePart (engine);
            besideAtSave = disk->GetTrackBits (kTrackBeside);

            WriteCells (engine, kCellsAfterSave);
            engine.SetWriteMode (false);
            firstMedia = SavePart (*disk);

            Assert::IsFalse (disk->GetTrackBits (kTrackBeside) == besideAtSave, L"the write trimmed the track beside it");

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (engine, savedEngine);
            Assert::AreEqual (S_OK, hr);

            WriteCells (engine, kCellsAfterSave);
            engine.SetWriteMode (false);

            Assert::IsTrue (firstMedia == SavePart (*disk), L"the same bits are trimmed after a load");
        }


        //  A head that came down to an erased track reads the one it stopped
        //  short on, and so does a drive loaded from a state saved there.
        TEST_METHOD (AnErasedTrackReadsTheSameAfterLoad)
        {
            constexpr int       kFrom       = 28;
            constexpr int       kWide       = 22;
            constexpr int       kErased     = 20;
            constexpr int       kReadCells  = 2000;
            auto                disk        = std::make_unique<DiskImage>();
            auto                loadedDisk  = std::make_unique<DiskImage>();
            Disk2NibbleEngine   engine;
            Disk2NibbleEngine   loaded;
            HRESULT             hr          = S_OK;
            int                 cell        = 0;



            LoadTestDisk (*disk);
            LoadTestDisk (*loadedDisk);

            engine.SetDiskImage (disk.get());
            engine.SetMotorOn   (true);

            for (int position : { 18, 20, 22, 24, 26 })
            {
                WriteTurn (engine, position, 0);
            }

            WriteTurn (engine, kWide, 1);

            engine.SetCurrentTrack (kFrom);
            engine.SetCurrentTrack (kErased);

            Assert::AreEqual    (disk->ResolveQuarterTrack (kWide),   engine.GetSlot(), L"the head reads the wide track");
            Assert::AreNotEqual (disk->ResolveQuarterTrack (kErased), engine.GetSlot());

            loaded.SetDiskImage (loadedDisk.get());

            hr = LoadFrom (*loadedDisk, SavePart (*disk));
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (loaded, SavePart (engine));
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (engine.GetSlot(), loaded.GetSlot());

            for (cell = 0; cell < kReadCells; cell++)
            {
                Assert::AreEqual (engine.StepCell (false, 0), loaded.StepCell (false, 0));
            }

            // Up and back down, which finds the slot again from the disk.
            loaded.SetCurrentTrack (kFrom);
            loaded.SetCurrentTrack (kErased);
            Assert::AreEqual (engine.GetSlot(), loaded.GetSlot(), L"after a step on the loaded disk");
        }


        //  A write erases a flux track, and as it ends the head reads the track
        //  a quarter track away, which it came from. A drive loaded from a state
        //  saved there reads the same.
        TEST_METHOD (AnErasedFluxTrackReadsTheTrackBesideItAfterAWriteEnds)
        {
            constexpr int       kFrom       = 28;
            constexpr int       kBeside     = 21;
            constexpr int       kErased     = 20;
            constexpr int       kLastTrack  = 34;
            constexpr int       kWriteCells = 52000;    // over a turn
            constexpr int       kReadCells  = 2000;
            auto                disk        = std::make_unique<DiskImage>();
            auto                loadedDisk  = std::make_unique<DiskImage>();
            Disk2NibbleEngine   engine;
            Disk2NibbleEngine   loaded;
            HRESULT             hr          = S_OK;
            int                 besideSlot  = 0;
            int                 quarter     = 0;
            int                 cell        = 0;



            LoadTestDisk (*disk);
            LoadTestDisk (*loadedDisk);

            // The last track's data is a quarter track from the erased one.
            besideSlot = disk->ResolveWholeTrack (kLastTrack);

            for (quarter = kFrom; quarter < DiskImage::kQuarterTrackCount; quarter++)
            {
                if (disk->ResolveQuarterTrack (quarter) == besideSlot)
                {
                    disk->SetQuarterTrackSlot (quarter, -1);
                }
            }

            disk->SetQuarterTrackSlot (kBeside, besideSlot);
            MakeFluxTrack             (*disk, disk->ResolveQuarterTrack (kErased));

            engine.SetDiskImage    (disk.get());
            engine.SetMotorOn      (true);
            engine.SetCurrentTrack (kFrom);
            engine.SetCurrentTrack (kErased);
            Assert::AreEqual       (disk->ResolveQuarterTrack (kErased), engine.GetSlot());

            engine.SetWriteMode    (true);
            StepCells              (engine, kWriteCells, true, 0);
            engine.SetWriteMode    (false);
            Assert::AreEqual       (besideSlot, engine.GetSlot(), L"the head reads the track beside it");

            loaded.SetDiskImage (loadedDisk.get());

            hr = LoadFrom (*loadedDisk, SavePart (*disk));
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (loaded, SavePart (engine));
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (engine.GetSlot(), loaded.GetSlot());

            for (cell = 0; cell < kReadCells; cell++)
            {
                Assert::AreEqual (engine.StepCell (false, 0), loaded.StepCell (false, 0));
            }
        }

        //  The end of a write splices a flux track, which moves flux time to a
        //  whole tick. A state saved right after it already has that time.
        TEST_METHOD (FluxDriveRunsTheSameAfterLoadAsAWriteEnds)
        {
            constexpr int       kWrites         = 100;
            constexpr int       kReads          = 3000;
            constexpr uint32_t  kReadCycles     = 7;
            auto                controller      = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk            = controller->GetDrive (0).GetDisk();
            std::vector<Byte>   savedDisk;
            std::vector<Byte>   savedController;
            std::vector<Byte>   firstRun;
            HRESULT             hr              = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            controller->Read (kMotorOn);
            RunScript  (*controller);
            WriteBytes (*controller, kWrites);
            controller->Read (kQ7Low);

            savedDisk       = SavePart (*disk);
            savedController = SavePart (*controller);

            controller->Tick (kReads * kReadCycles);
            firstRun = SavePart (*controller);

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*controller, savedController);
            Assert::AreEqual (S_OK, hr);

            controller->Tick (kReads * kReadCycles);

            Assert::IsTrue (firstRun == SavePart (*controller), L"the drive's state after the same run");
        }


        //  A program that stops with write mode on writes turn after turn. A
        //  state saved then has at most a turn of cells for the track, loads,
        //  and the write ends the same after the load.
        TEST_METHOD (FluxDriveLoadsAfterAWriteOfManyTurns)
        {
            constexpr int       kTurnsOfCells   = 160000;
            constexpr int       kCellsAfterSave = 1000;
            constexpr size_t    kMostStateBytes = 60000;
            auto                disk            = std::make_unique<DiskImage>();
            Disk2NibbleEngine   engine;
            std::vector<Byte>   savedDisk;
            std::vector<Byte>   savedEngine;
            std::vector<Byte>   firstMedia;
            HRESULT             hr              = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            engine.SetDiskImage (disk.get());
            engine.SetMotorOn   (true);

            WriteCells (engine, kTurnsOfCells);

            savedDisk   = SavePart (*disk);
            savedEngine = SavePart (engine);
            Assert::IsTrue (savedEngine.size() < kMostStateBytes, L"at most one turn of cells");

            WriteCells (engine, kCellsAfterSave);
            engine.SetWriteMode (false);
            firstMedia = SavePart (*disk);

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (engine, savedEngine);
            Assert::AreEqual (S_OK, hr);

            WriteCells (engine, kCellsAfterSave);
            engine.SetWriteMode (false);

            Assert::IsTrue (firstMedia == SavePart (*disk), L"disk flux after load");
        }


        //  Earlier versions saved every cell of such a write, more than a
        //  second of them. That state loads.
        TEST_METHOD (FluxDriveLoadsAnEarlierVersionsWriteOfManyTurns)
        {
            constexpr size_t    kSavedCells = 0x100000 + 1000;
            auto                disk        = std::make_unique<DiskImage>();
            StateProbeEngine    source;
            StateProbeEngine    target;
            HRESULT             hr          = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            source.SetDiskImage (disk.get());
            source.SetMotorOn   (true);
            WriteCells (source, 1);
            source.SetHeldCells (kSavedCells);

            target.SetDiskImage (disk.get());
            hr = LoadFrom (target, SavePart (source));
            Assert::AreEqual (S_OK, hr);
        }


        //  A flush in the middle of a write to a flux track, as when the disk's
        //  file is saved, puts the write in the track. The track then has fewer
        //  transitions than the head had passed. A state saved then loads, and
        //  the drive runs the same.
        TEST_METHOD (FluxDriveRunsTheSameAfterLoadPastAFlushMidWrite)
        {
            constexpr int       kCellsBeforeFlush = 40000;
            constexpr int       kCellsAfterSave   = 60000;
            auto                disk              = std::make_unique<DiskImage>();
            Disk2NibbleEngine   engine;
            std::vector<Byte>   savedDisk;
            std::vector<Byte>   savedEngine;
            std::vector<Byte>   firstRun;
            HRESULT             hr                = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);

            engine.SetDiskImage (disk.get());
            engine.SetMotorOn   (true);

            StepCells (engine, kCellsBeforeFlush, true, 0);
            disk->CommitPendingWrite();

            savedDisk   = SavePart (*disk);
            savedEngine = SavePart (engine);

            StepCells (engine, kCellsAfterSave, false, 0);
            firstRun = SavePart (engine);

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (engine, savedEngine);
            Assert::AreEqual (S_OK, hr);

            StepCells (engine, kCellsAfterSave, false, 0);

            Assert::IsTrue (firstRun == SavePart (engine), L"the drive's state after the same run");
        }

        //  An earlier version could save a place past the end of the track. That
        //  state loads with the head at the same angle of the track.
        TEST_METHOD (FluxDriveLoadsAPlacePastTheEndOfItsTrack)
        {
            constexpr int       kCells  = 5000;
            auto                disk    = std::make_unique<DiskImage>();
            StateProbeEngine    source;
            StateProbeEngine    target;
            std::vector<Byte>   settled;
            size_t              pastEnd = 0;
            HRESULT             hr      = S_OK;



            LoadTestDisk (*disk);
            MakeFluxTrack (*disk, 0);
            pastEnd = disk->GetFluxTrack (0).GetBytes().size() + 1;

            source.SetDiskImage (disk.get());
            source.SetMotorOn   (true);
            StepCells (source, kCells, false, 0);
            source.SetFluxIndex (pastEnd);

            target.SetDiskImage (disk.get());
            hr = LoadFrom (target, SavePart (source));
            Assert::AreEqual (S_OK, hr);

            settled = SavePart (target);
            hr = LoadFrom (source, settled);
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue   (settled == SavePart (source), L"the head is at a place on the track");
        }

        //  The same, for a head on an erased track that reads the flux track
        //  beside it. It reads that track after the load too, and the direction
        //  of the last step is the saved one.
        TEST_METHOD (AHeadBesideAFluxTrackLoadsAPlacePastItsEnd)
        {
            constexpr int       kFrom       = 28;
            constexpr int       kWide       = 22;
            constexpr int       kErased     = 20;
            auto                disk        = std::make_unique<DiskImage>();
            StateProbeEngine    source;
            StateProbeEngine    target;
            size_t              pastEnd     = 0;
            int                 wideSlot    = 0;
            HRESULT             hr          = S_OK;



            LoadTestDisk (*disk);

            source.SetDiskImage (disk.get());
            source.SetMotorOn   (true);

            for (int position : { 18, 20, 22, 24, 26 })
            {
                WriteTurn (source, position, 0);
            }

            WriteTurn (source, kWide, 1);
            source.SetCurrentTrack (kFrom);

            wideSlot = disk->ResolveQuarterTrack (kWide);
            MakeFluxTrack (*disk, wideSlot);
            pastEnd  = disk->GetFluxTrack (wideSlot).GetBytes().size() + 1;

            source.SetCurrentTrack (kErased);
            Assert::AreEqual (wideSlot, source.GetSlot(), L"the head reads the wide track");
            source.SetFluxIndex (pastEnd);

            target.SetDiskImage (disk.get());
            hr = LoadFrom (target, SavePart (source));
            Assert::AreEqual (S_OK, hr);

            Assert::AreEqual (wideSlot,             target.GetSlot());
            Assert::AreEqual (source.GetLastStep(), target.GetLastStep());
            Assert::IsTrue   (target.GetFluxIndex() < pastEnd, L"the head is at a place on the track");
        }

        //  An IWM's write ends at the first cell after Q7 goes low. A state
        //  saved before that cell has a trim due, and the tracks beside the
        //  write are trimmed the same after a load.
        TEST_METHOD (NeighborTrimIsTheSameAfterLoadAsA2cWriteEnds)
        {
            constexpr int         kPhaseOrder[]   = { 1, 2, 3, 0, 1 };
            constexpr int         kHalfTrack      = 10;
            constexpr int         kTracksBeside[] = { 2, 3 };
            constexpr int         kWrites         = 100;
            constexpr uint32_t    kByteCycles     = 32;
            constexpr uint32_t    kRunCycles      = 20000;
            auto                  controller      = std::make_unique<Disk2Controller> (kSlot);
            DiskImage           * disk            = controller->GetDrive (0).GetDisk();
            std::vector<Byte>     savedDisk;
            std::vector<Byte>     savedController;
            std::vector<Byte>     firstMedia;
            std::vector<Byte>     atSave[2];
            HRESULT               hr              = S_OK;
            int                   i               = 0;



            LoadTestDisk (*disk);
            controller->SetIwmMode (true);
            controller->Read (kMotorOn);

            for (int phase : kPhaseOrder)
            {
                controller->Read (static_cast<Word> (kPhases + phase * 2 + 1));
                controller->Read (static_cast<Word> (kPhases + phase * 2));
            }

            Assert::AreEqual (kHalfTrack, controller->GetDrive (0).GetEngine().GetCurrentTrack(), L"the head is between two tracks");

            controller->Read  (kQ6High);
            controller->Read  (kQ7Low);
            controller->Write (kQ7High, 0xFF);

            for (i = 0; i < kWrites; i++)
            {
                controller->Write (kQ6High, static_cast<Byte> (0x96 + i));
                controller->Read  (kQ6Low);
                controller->Tick  (kByteCycles);
            }

            controller->Read (kQ7Low);

            savedDisk       = SavePart (*disk);
            savedController = SavePart (*controller);

            for (i = 0; i < 2; i++)
            {
                atSave[i] = disk->GetTrackBits (kTracksBeside[i]);
            }

            controller->Tick (kRunCycles);
            firstMedia = SavePart (*disk);

            for (i = 0; i < 2; i++)
            {
                Assert::IsFalse (disk->GetTrackBits (kTracksBeside[i]) == atSave[i], L"the trim came after the save");
            }

            hr = LoadFrom (*disk, savedDisk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*controller, savedController);
            Assert::AreEqual (S_OK, hr);

            for (i = 0; i < 2; i++)
            {
                Assert::IsTrue (disk->GetTrackBits (kTracksBeside[i]) == atSave[i], L"the load has the tracks as they were at the save");
            }

            controller->Tick (kRunCycles);

            Assert::IsTrue (firstMedia == SavePart (*disk), L"the same bits are trimmed after a load");
        }


        //  A sharing save copies a track again only when its generation moved,
        //  so a trim has to move it.
        TEST_METHOD (SharedSaveAfterATrimMatchesThePlainOne)
        {
            constexpr int       kHalfTrack = 10;
            constexpr double    kStart     = 0.5;
            constexpr double    kShare     = 0.25;
            auto                disk       = std::make_unique<DiskImage>();
            StateWriter         before;
            StateWriter         after;
            std::vector<Byte>   flat;
            HRESULT             hr         = S_OK;



            LoadTestDisk (*disk);
            (void) disk->PrepareQuarterTrackWrite (kHalfTrack, Disk2NibbleEngine::kUnformattedTrackBits);

            before.SetSharing (true);
            after.SetSharing  (true);

            hr = disk->SaveState (before);
            Assert::AreEqual (S_OK, hr);

            disk->TrimNeighborBands (kHalfTrack, kStart, kShare);

            hr = disk->SaveState (after);
            Assert::AreEqual (S_OK, hr);

            StateWriter::Flatten (after.GetBytes(), after.TakeSegments(), flat);

            Assert::IsTrue (flat == SavePart (*disk), L"the shared save has the trimmed tracks");
        }


        //  A load marks dirty every track whose bits it changes, since the host
        //  file holds what the disk held before it, and clears no flag.
        TEST_METHOD (DiskDirtyFlagsFollowTheLoadedBits)
        {
            constexpr int       kWrittenTrack = 3;
            constexpr int       kTargetTrack  = 7;
            constexpr int       kCleanTrack   = 11;
            constexpr size_t    kRunStart     = 100;
            constexpr size_t    kRunLength    = 64;
            auto                source        = std::make_unique<DiskImage>();
            auto                target        = std::make_unique<DiskImage>();
            HRESULT             hr            = S_OK;



            LoadTestDisk (*source);
            LoadTestDisk (*target);

            WriteRun (*source, kWrittenTrack, kRunStart, kRunLength, 1);
            source->ClearDirty();

            WriteRun (*target, kTargetTrack, kRunStart, kRunLength, 0);

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (S_OK, hr);

            Assert::IsTrue  (target->IsTrackDirty (kWrittenTrack), L"the load changed this track's bits");
            Assert::IsTrue  (target->IsTrackDirty (kTargetTrack),  L"a dirty flag is never cleared by a load");
            Assert::IsFalse (target->IsTrackDirty (kCleanTrack),   L"a track the load left alone stays clean");
            Assert::IsTrue  (target->IsDirty());
        }


        TEST_METHOD (DiskLoadIntoEmptyDriveFails)
        {
            auto     source = std::make_unique<DiskImage>();
            auto     target = std::make_unique<DiskImage>();
            HRESULT  hr     = S_OK;



            LoadTestDisk (*source);

            hr = LoadFrom (*target, SavePart (*source));
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (SnapshotSharesUnchangedTracks)
        {
            constexpr int       kWrittenTrack = 5;
            auto                disk          = std::make_unique<DiskImage>();
            DiskTrackSnapshot   first;
            DiskTrackSnapshot   second;
            int                 track         = 0;



            LoadTestDisk (*disk);

            first.Capture (*disk, nullptr);
            WriteRun (*disk, kWrittenTrack, 0, 8, 1);
            second.Capture (*disk, &first);

            for (track = 0; track < disk->GetTrackCount(); track++)
            {
                Assert::AreEqual (track != kWrittenTrack, second.IsTrackSharedWith (track, first));
            }
        }


        TEST_METHOD (SnapshotRestoresEveryField)
        {
            constexpr int       kWrittenTrack = 5;
            constexpr int       kResizedTrack = 9;
            constexpr size_t    kResizedBits  = 40000;
            auto                disk          = std::make_unique<DiskImage>();
            auto                expected      = std::make_unique<DiskImage>();
            DiskTrackSnapshot   snapshot;
            DiskTrackSnapshot   after;
            HRESULT             hr            = S_OK;
            int                 track         = 0;



            LoadTestDisk (*disk);
            LoadTestDisk (*expected);
            WriteRun (*disk, 2, 0, 8, 1);
            CopyMedia (*disk, *expected);

            snapshot.Capture (*disk, nullptr);

            // Change every field the snapshot holds.
            WriteRun (*disk, kWrittenTrack, 0, 64, 1);
            disk->ResizeTrack (kResizedTrack, kResizedBits);
            disk->ClearDirty();
            disk->SetImageWriteProtected (true);
            disk->SetUserWriteProtected  (true);
            disk->SetFileWriteProtect    (true, true);

            hr = snapshot.Restore (*disk);
            Assert::AreEqual (S_OK, hr);

            AssertSameMedia (*expected, *disk);

            // Restored tracks take back their generation, so the next
            // keyframe shares them all again.
            after.Capture (*disk, &snapshot);

            for (track = 0; track < disk->GetTrackCount(); track++)
            {
                Assert::IsTrue (after.IsTrackSharedWith (track, snapshot));
            }
        }


        TEST_METHOD (SnapshotIntoEmptyDriveFails)
        {
            auto                disk  = std::make_unique<DiskImage>();
            auto                empty = std::make_unique<DiskImage>();
            DiskTrackSnapshot   snapshot;
            HRESULT             hr    = S_OK;



            LoadTestDisk (*disk);
            snapshot.Capture (*disk, nullptr);

            hr = snapshot.Restore (*empty);
            Assert::AreEqual (kInvalidData, hr);
        }


        TEST_METHOD (ControllerAndDiskRunTheSameAfterLoad)
        {
            auto                controller = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk       = controller->GetDrive (0).GetDisk();
            DiskTrackSnapshot   snapshot;
            std::vector<Byte>   saved;
            std::vector<Byte>   firstRun;
            std::vector<Byte>   secondRun;
            std::vector<Byte>   firstMedia;
            std::vector<Byte>   secondMedia;
            HRESULT             hr         = S_OK;



            LoadTestDisk (*disk);

            controller->Read (kMotorOn);
            RunScript (*controller);

            snapshot.Capture (*disk, nullptr);
            saved = SavePart (*controller);

            firstRun   = RunScript (*controller);
            firstMedia = SavePart (*disk);

            hr = snapshot.Restore (*disk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*controller, saved);
            Assert::AreEqual (S_OK, hr);

            secondRun   = RunScript (*controller);
            secondMedia = SavePart (*disk);

            Assert::IsTrue (controller->GetDrive (0).GetEngine().GetWriteNibbles() > 0, L"the script wrote to the disk");
            Assert::IsTrue (firstRun   == secondRun,   L"latch values after load");
            Assert::IsTrue (firstMedia == secondMedia, L"disk bits after load");
        }


        //  A step back across the first write to a blank track puts the track
        //  back to no data, and the disk is dirty, because the file differs.
        TEST_METHOD (DiskStepBackAcrossTheFirstWriteToABlankTrack)
        {
            constexpr int       kTrack36   = 4 * 36;
            auto                controller = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk       = controller->GetDrive (0).GetDisk();
            std::vector<Byte>   saved;
            HRESULT             hr         = S_OK;



            LoadTestWoz (*disk);

            controller->Read (kMotorOn);
            StepTo (*controller, kTrack36);

            saved = SavePart (*disk);

            controller->Read (kQ6High);
            WriteBytes (*controller, 10);

            Assert::IsTrue (disk->ResolveQuarterTrack (kTrack36) >= 0, L"the guest's write created track 36");

            disk->ClearDirty();

            hr = LoadFrom (*disk, saved);
            Assert::AreEqual (S_OK, hr, L"the state from before the write loads");

            Assert::AreEqual (-1, disk->ResolveQuarterTrack (kTrack36), L"track 36 has no data again");
            Assert::IsTrue   (disk->IsDirty(), L"and the disk is dirty");
        }


        //  From a keyframe taken before a track is created, the controller
        //  and the disk run the same again, the creation included.
        TEST_METHOD (ControllerAndDiskRunTheSameAcrossATrackCreation)
        {
            constexpr int       kTrack36   = 4 * 36;
            auto                controller = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk       = controller->GetDrive (0).GetDisk();
            DiskTrackSnapshot   snapshot;
            std::vector<Byte>   saved;
            std::vector<Byte>   before;
            std::vector<Byte>   firstRun;
            std::vector<Byte>   secondRun;
            std::vector<Byte>   firstMedia;
            std::vector<Byte>   secondMedia;
            HRESULT             hr         = S_OK;



            LoadTestWoz (*disk);

            controller->Read (kMotorOn);
            StepTo (*controller, kTrack36);

            snapshot.Capture (*disk, nullptr);
            saved  = SavePart (*controller);
            before = SavePart (*disk);

            firstRun   = RunScript (*controller);
            firstMedia = SavePart (*disk);

            hr = snapshot.Restore (*disk);
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (*controller, saved);
            Assert::AreEqual (S_OK, hr);

            secondRun   = RunScript (*controller);
            secondMedia = SavePart (*disk);

            Assert::IsFalse (firstMedia == before,      L"the script created track 36");
            Assert::IsTrue  (firstRun   == secondRun,   L"latch values after load");
            Assert::IsTrue  (firstMedia == secondMedia, L"disk bits after load");
        }


        //  A snapshot restored over a created track takes it back to no data,
        //  and the engine looks the slot up again, so the next write creates
        //  the track again and lands.
        TEST_METHOD (SnapshotRestoreAcrossATrackCreation_RefreshesTheEngine)
        {
            constexpr int       kTrack36   = 4 * 36;
            auto                controller = std::make_unique<Disk2Controller> (kSlot);
            DiskImage         * disk       = controller->GetDrive (0).GetDisk();
            DiskTrackSnapshot   snapshot;
            HRESULT             hr         = S_OK;



            LoadTestWoz (*disk);

            controller->Read (kMotorOn);
            StepTo (*controller, kTrack36);

            snapshot.Capture (*disk, nullptr);

            controller->Read (kQ6High);
            WriteBytes (*controller, 10);
            Assert::IsTrue (disk->ResolveQuarterTrack (kTrack36) >= 0, L"the write created track 36");

            hr = snapshot.Restore (*disk);
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (-1, disk->ResolveQuarterTrack (kTrack36), L"the restore took it back to no data");

            WriteBytes (*controller, 10);
            Assert::IsTrue (disk->ResolveQuarterTrack (kTrack36) >= 0, L"and the next write creates it again");
        }
    };
}
