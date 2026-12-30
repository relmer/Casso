#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "CaptureTestTracks.h"
#include "PlacedProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteModuleTests
//
//  The raw write and 13-sector modules on an emulated //c: tracks written
//  over the link, compared bit for bit with the emulated drive's disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RawWriteModuleTests)
{
public:

    static constexpr int  kRingLow   = 20;   // 5
    static constexpr int  kRingHigh  = 22;   // 5.5
    static constexpr int  kRingAbove = 24;   // 6


    //  The assembler's cache has the program and the module, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (bytes));
        AssertSucceeded (LinkProgram::BuildRawWriteModule (bytes));
    }


    //  A source track of `cells` bits: a run of sync bytes, then nibbles that
    //  differ with a short run of sync bytes every few hundred, turned to
    //  start `turned` cells in.
    static std::vector<uint8_t>  MakeSourceTrack (size_t cells, size_t turned, uint32_t seed)
    {
        static constexpr size_t  kSeamSyncs = 20;
        static constexpr size_t  kRunSyncs  = 6;
        static constexpr size_t  kRunEvery  = 400;
        static constexpr size_t  kSyncCells = 10;
        static constexpr Byte    kTop       = 0x96;

        std::vector<uint8_t>  bits;
        size_t                byte = 0;



        while (bits.size() + kSyncCells <= cells)
        {
            bool  isSync = byte < kSeamSyncs || byte % kRunEvery < kRunSyncs;
            Byte  value  = 0xFF;

            if (!isSync)
            {
                seed  = seed * 1103515245 + 12345;
                value = (Byte) (kTop | (seed >> 16));
                value = value == 0xFF ? (Byte) 0xFE : value;
            }

            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }

            if (isSync)
            {
                bits.insert (bits.end(), RawWriteStream::kSyncZeros, 0);
            }

            byte++;
        }

        std::rotate (bits.begin(), bits.begin() + (ptrdiff_t) turned, bits.end());

        return bits;
    }


    //  A 13-sector disk's first two tracks written over the link by Write
    //  nibble track: the emulated drive's disk decodes to their sectors, and
    //  read back over the link, it has them too. The rest of the disk is
    //  written and read the same way, so both are stopped there.
    TEST_METHOD (ThirteenSectorTracks_AreWrittenAndReadBack_OverTheLink)
    {
        static constexpr int      kTracks  = 2;
        static constexpr size_t   kBytes   = kTracks * ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;
        static constexpr HRESULT  kStopped = HRESULT_FROM_WIN32 (ERROR_CANCELLED);

        PlacedProgramRig    rig;
        std::vector<Byte>   module;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize);
        std::vector<Byte>   onDisk;
        std::vector<Byte>   read;
        SectorDecodeReport  diskReport;
        SectorDecodeReport  readReport;
        CassoLinkStatus     status;
        int                 written    = 0;
        int                 tracksRead = 0;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 7 + at / 256);
        }

        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
        Assert::AreEqual (kStopped, CassoLinkThirteenSector::WriteDisk (*rig.host, 1, sectors, nullptr, [&written] () { return written++ == kTracks; }, status));
        Assert::AreEqual ((Byte) 0, status.error);

        ThirteenSectorCodec::Denibblize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), onDisk, diskReport);
        Assert::IsTrue (std::equal (sectors.begin(), sectors.begin() + kBytes, onDisk.begin()), L"The drive's disk has the sectors written");

        Assert::AreEqual (kStopped, CassoLinkThirteenSector::ReadDisk (*rig.host, 1, nullptr, [&tracksRead] () { return tracksRead++ == kTracks; }, read, readReport, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (std::equal (sectors.begin(), sectors.begin() + kBytes, read.begin()), L"The sectors read back over the link");
    }


    //  A track with two sectors that have no data field, as on a track DOS
    //  3.2's INIT formatted: the two are zeros in the read, and the track is
    //  whole, and the read stops after it. The first two whole data fields in the stream are each self-sync
    //  bytes of the same bits, as a longer track would overwrite its start.
    TEST_METHOD (SectorsWithNoDataField_ReadAsZeros_OverTheLink)
    {
        static constexpr int     kTrack        = 0;
        static constexpr size_t  kFieldNibbles = 3 + CassoLinkCodec::kThirteenField + 3;
        static constexpr size_t  kBytes        = ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;

        PlacedProgramRig    rig;
        std::vector<Byte>   module;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize);
        std::vector<Byte>   expected;
        std::vector<Byte>   stream;
        std::vector<Byte>   read;
        DiskImage           image;
        SectorDecodeReport  report;
        CassoLinkStatus     status;
        int                 blanked    = 0;
        int                 tracksRead = 0;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 5 + at / 256 + 1);
        }

        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        AssertSucceeded (ThirteenSectorCodec::Nibblize (sectors, CassoLinkThirteenSector::kVolume, image));
        CassoLinkThirteenSector::MakeStream (image, image.ResolveWholeTrack (kTrack), stream);

        expected.assign (sectors.begin(), sectors.begin() + kBytes);

        for (size_t at = 0; at + 9 < stream.size() && blanked < 2; at++)
        {
            Byte  sector = 0;
            bool  erased = false;

            if (stream[at] != 0xD5 || stream[at + 1] != 0xAA || stream[at + 2] != 0xB5)
            {
                continue;
            }

            sector = DiskFieldFormat::Decode44 (stream[at + 7], stream[at + 8]);

            for (size_t data = at + 9; !erased && data + kFieldNibbles <= stream.size(); data++)
            {
                if (stream[data] == 0xD5 && stream[data + 1] == 0xAA && stream[data + 2] == 0xAD)
                {
                    stream.erase  (stream.begin() + (ptrdiff_t) data, stream.begin() + (ptrdiff_t) (data + kFieldNibbles));
                    stream.insert (stream.begin() + (ptrdiff_t) data, kFieldNibbles * 8 / 10, (Byte) 0);
                    erased = true;
                }
            }

            if (!erased)
            {
                continue;
            }

            std::fill_n (expected.begin() + (ptrdiff_t) ((kTrack * ThirteenSectorCodec::kSectorsPerTrack + sector) * ThirteenSectorCodec::kSectorByteSize),
                         ThirteenSectorCodec::kSectorByteSize, (Byte) 0);
            blanked++;
        }

        Assert::AreEqual (2, blanked);

        AssertSucceeded (rig.host->WriteNibbleTrack (1, (Byte) kTrack, stream, status));
        Assert::AreEqual ((Byte) 0, status.error);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), CassoLinkThirteenSector::ReadDisk (*rig.host, 1, nullptr, [&tracksRead] () { return tracksRead++ > kTrack; }, read, report, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (std::equal (expected.begin(), expected.end(), read.begin()), L"The sectors with no data field are zeros");
        Assert::AreEqual ((int) TrackDecodeOutcome::Complete, (int) report.GetOutcome (kTrack));
    }


    //  Bits written raw over the link at a whole and a half track: nibbles,
    //  9- and 10-bit sync bytes and a run of zero bits longer than a byte's
    //  seven come back from the emulated drive bit for bit as the module
    //  writes them, a weak-bit run with its flux changes.
    TEST_METHOD (ARawTrack_IsWrittenBitForBit_OverTheLink)
    {
        static constexpr size_t  kBytes = 5000;

        PlacedProgramRig      rig;
        std::vector<Byte>     module;
        std::vector<uint8_t>  bits;
        RawWriteStream        stream;
        CassoLinkStatus       status;
        uint32_t              seed = 99;



        for (size_t i = 0; i < kBytes; i++)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            seed  = seed * 1103515245 + 12345;
            value = (Byte) (0x80 | (seed >> 16));
            zeros = (i % 50 == 0) ? 2 : (i % 77 == 0) ? 1 : (i == 2500) ? 30 : 0;

            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }

            bits.insert (bits.end(), zeros, 0);
        }

        //  The stream starts at its longest sync run, so the bits compared
        //  are the stream's.
        RawWriteStream::FromBits (bits, stream);
        bits.clear();
        stream.ToWrittenBits (bits);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));

        Assert::IsTrue (module.size() <= 0x500, std::format (L"The module is {} bytes, past its buffers", module.size()).c_str());
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        //  The half track is first, as the emulated drive starts one it first
        //  writes as a copy of the track beside it.
        for (int position : { 22, 20 })
        {
            AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) position, stream, CassoLinkHost::GetTrackPercents ((Byte) (position / 4)), status));
            Assert::AreEqual ((Byte) 0, status.error);
            Assert::IsTrue (PlacedProgramRig::FindBits (bits, PlacedProgramRig::GetTrackBits (rig, position)) >= 0, std::format (L"Position {}'s bits", position).c_str());
        }
    }


    //  A read or a write between two half tracks ends with the arm on the
    //  half track the program has it on, so the next step down starts from the
    //  phase below it, not from the one opposite, which pulls neither way. The
    //  arm was then two tracks from where the next writes were meant to be.
    TEST_METHOD (AReadOrWriteOfAQuarterTrack_LeavesTheArmOnItsHalfTrack)
    {
        static constexpr size_t  kBytes   = 200;
        static constexpr int     kQuarter = 81;
        static constexpr int     kNext    = 40;

        for (bool isWrite : { false, true })
        {
            PlacedProgramRig   rig;
            std::vector<Byte>  module;
            std::vector<Byte>  bytes;
            RawWriteStream     stream;
            CassoLinkStatus    status;
            CaptureTiming      timing;
            std::wstring       label  = isWrite ? L"A write" : L"A read";
            Disk2Controller  & drive  = *rig.machine.GetRefs().diskController;



            stream.values.assign (kBytes, 0xFF);
            stream.zeros.assign  (kBytes, (Byte) RawWriteStream::kSyncZeros);
            rig.SetDriveRunning();

            if (isWrite)
            {
                AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
                AssertSucceeded (rig.host->EnsureModule (module));
                AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) kQuarter, stream, CassoLinkHost::GetTrackPercents ((Byte) (kQuarter / 4)), status));
            }
            else
            {
                AssertSucceeded (LinkProgram::BuildCaptureModule (module));
                AssertSucceeded (rig.host->EnsureModule (module));
                AssertSucceeded (rig.host->CaptureQuarterTrack (1, (Byte) kQuarter, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));
            }

            Assert::AreEqual ((Byte) 0, status.error, label.c_str());
            Assert::AreEqual (kQuarter - 1, drive.GetLines().GetQuarterTrack(), (label + L" ends on the half track").c_str());

            AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
            AssertSucceeded (rig.host->EnsureModule (module));
            AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) kNext, stream, CassoLinkHost::GetTrackPercents ((Byte) (kNext / 4)), status));
            Assert::AreEqual (kNext, drive.GetLines().GetQuarterTrack(), (label + L", and the write after it is on its track").c_str());
        }
    }


    //  The last track's write ends with the Apple's bar at 100%.
    TEST_METHOD (TheLastRawTrack_EndsWithTheBarAt100Percent)
    {
        static constexpr size_t  kBytes = 200;
        static constexpr Byte    kLast  = 34;

        PlacedProgramRig          rig;
        std::vector<Byte>         module;
        std::vector<std::string>  rows;
        std::string               screen;
        RawWriteStream            stream;
        CassoLinkStatus           status;



        stream.values.assign (kBytes, 0xFF);
        stream.zeros.assign  (kBytes, (Byte) RawWriteStream::kSyncZeros);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
        AssertSucceeded (rig.host->WriteRawTrack (1, kLast * 4, stream, CassoLinkHost::GetTrackPercents (kLast), status));
        Assert::AreEqual ((Byte) 0, status.error);
        rig.machine.GetRunner().RunCycles (100'000);

        rows = TextScreenScraper::Scrape (rig.machine);

        for (const std::string & row : rows)
        {
            screen += row + "\n";
        }

        Assert::IsTrue (screen.find ("100%") != std::string::npos, TextEncoding::NarrowToWide (screen).c_str());
    }


    //  Two arcs at one position and two a half track above, written over the
    //  link in one pass: each is on the emulated disk at its position, as far
    //  around the turn from the first as the pass has it. The turn between the
    //  lower position's arcs is what it was before, except beside an arc of
    //  the upper one. That stretch is blank, because a write erases the edge
    //  of the data a half track away. The arm is where the program has it
    //  after, so the next track written is at its position.
    TEST_METHOD (ArcsAHalfTrackApart_AreWrittenInOnePass_OverTheLink)
    {
        static constexpr size_t  kArcBytes  = 800;
        static constexpr size_t  kSyncs     = 8;
        static constexpr int     kLow       = 20;
        static constexpr int     kHigh      = 22;
        static constexpr int     kNext      = 24;
        static constexpr size_t  kTolerance = 2;
        static constexpr size_t  kMargin    = 300;

        static constexpr size_t  kPercents[] = { 10, 60, 35, 85 };

        PlacedProgramRig                   rig;
        std::vector<Byte>                  module;
        RawWriteArcPlan                    plan;
        RawWritePass                       pass;
        CassoLinkStatus                    status;
        std::vector<uint8_t>               before[2];
        std::vector<uint8_t>               after[2];
        std::vector<uint8_t>               bits;
        std::vector<ptrdiff_t>             found;
        size_t                             turn    = 0;
        size_t                             written = 0;
        size_t                             uncut   = 0;
        uint32_t                           seed    = 7;



        //  The program waits between arcs by counting cycles, so on a drive
        //  that turns slow an arc lands early.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        turn      = PlacedProgramRig::GetTrackBits (rig, kLow).size();
        before[0] = PlacedProgramRig::GetTrackBits (rig, kLow);
        before[1] = PlacedProgramRig::GetTrackBits (rig, kHigh);
        plan.turn = turn;

        for (size_t i = 0; i < std::size (kPercents); i++)
        {
            RawWriteArcPlan::Arc  arc;

            for (size_t each = 0; each < kArcBytes; each++)
            {
                seed = seed * 1103515245 + 12345;
                arc.stream.values.push_back (each < kSyncs ? (Byte) 0xFF : (Byte) (0x96 | (seed >> 16)));
                arc.stream.zeros.push_back  (each < kSyncs ? (Byte) 2 : (Byte) 0);
            }

            arc.position = i < 2 ? kLow : kHigh;
            arc.start    = turn * kPercents[i] / 100;
            arc.cells    = arc.stream.GetCellCount();
            plan.arcs.push_back (std::move (arc));
        }

        Assert::IsTrue (pass.Build (plan, turn), L"The pass is built");
        Assert::AreEqual (kLow, pass.position);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        Assert::IsTrue (module.size() <= 0x500, std::format (L"The module is {} bytes, past its buffers", module.size()).c_str());
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        AssertSucceeded (rig.host->WriteRawPass (1, pass, CassoLinkHost::GetTrackPercents ((Byte) (kLow / 4)), status));
        Assert::AreEqual ((Byte) 0, status.error);

        after[0] = PlacedProgramRig::GetTrackBits (rig, kLow);
        after[1] = PlacedProgramRig::GetTrackBits (rig, kHigh);

        for (const RawWritePassArc & arc : pass.arcs)
        {
            plan.arcs[arc.index].stream.ToBits (bits);
            found.push_back (PlacedProgramRig::FindBits (bits, after[arc.position == kLow ? 0 : 1]));

            Assert::IsTrue (found.back() >= 0, std::format (L"The arc at {}% is on the disk at position {}", kPercents[arc.index], arc.position).c_str());

            //  The emulated drive starts a half track it first writes as a
            //  copy of the track beside it, so the lower arcs are at both.
            if (arc.position == kHigh)
            {
                Assert::AreEqual ((ptrdiff_t) -1, PlacedProgramRig::FindBits (bits, after[0]), L"And not at the lower position");
            }
        }

        for (size_t i = 1; i < pass.arcs.size(); i++)
        {
            size_t  onDisk = ((size_t) found[i] + turn - (size_t) found[0] % turn) % turn;
            size_t  wanted = pass.arcs[i].cell % turn;
            size_t  apart  = (onDisk + turn - wanted) % turn;

            Assert::IsTrue (std::min (apart, turn - apart) <= kTolerance, std::format (L"Arc {} is {} cells after the first on the disk, and {} in the pass", i, onDisk, wanted).c_str());
        }

        //  The lower position is written only at its arcs, and the sync bytes
        //  around each. Beside an upper arc and its sync bytes, its cells are
        //  erased.
        for (size_t cell = 0; cell < turn; cell++)
        {
            bool  inArc     = false;
            bool  isBeside  = false;
            bool  isTrimmed = false;

            for (size_t i = 0; i < pass.arcs.size(); i++)
            {
                size_t  past     = (cell + turn + kMargin - (size_t) found[i] % turn) % turn;
                bool    isInSpan = past < pass.arcs[i].cells + 2 * kMargin;

                inArc     = inArc     || (pass.arcs[i].position == kLow  && isInSpan);
                isBeside  = isBeside  || (pass.arcs[i].position == kHigh && isInSpan && after[0][cell] == 0);
                isTrimmed = isTrimmed || (pass.arcs[i].position == kHigh && past >= kMargin && past < pass.arcs[i].cells + kMargin);
            }

            written += (!inArc && !isBeside && after[0][cell] != before[0][cell]) ? 1 : 0;
            uncut   += (isTrimmed && after[0][cell] != 0) ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 0, written, L"Cells written at the lower position outside its arcs");
        Assert::AreEqual ((size_t) 0, uncut,   L"Cells not erased at the lower position beside an upper arc");

        //  The next track is written at its position.
        plan.arcs[0].stream.ToBits (bits);

        AssertSucceeded (rig.host->WriteRawTrack (1, kNext, plan.arcs[0].stream, CassoLinkHost::GetTrackPercents ((Byte) (kNext / 4)), status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (PlacedProgramRig::FindBits (bits, PlacedProgramRig::GetTrackBits (rig, kNext)) >= 0, L"The next track's bits");
    }


    //  Two whole tracks written over the link, the second after a marker read
    //  from the first: the same bits of each source track are as far
    //  apart in angle on the emulated disk as in the source, to within a
    //  few cells, wherever each write starts.
    TEST_METHOD (WholeTracks_AreWrittenAtTheirSourceAngles_OverTheLink)
    {
        static constexpr size_t  kTracks             = 2;
        static constexpr int     kPositions[kTracks] = { 40, 44 };
        static constexpr size_t  kTurned[kTracks]    = { 0, 30000 };
        static constexpr size_t  kShorter            = 500;
        static constexpr size_t  kWindowAt           = 20000;
        static constexpr size_t  kWindow             = 256;
        static constexpr size_t  kTolerance          = 16;

        PlacedProgramRig                   rig;
        std::vector<Byte>                  module;
        CassoLinkStatus                    status;
        RawWritePass                       pass;
        RawWriteStream                     before;
        RawWriteFit                        fitBefore;
        std::vector<size_t>                found;
        std::vector<size_t>                source;
        size_t                             turn        = 0;
        size_t                             cells       = 0;
        size_t                             sourceCells = 0;



        //  The program waits by counting cycles, so the drive turns at the
        //  nominal cell.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        turn  = PlacedProgramRig::GetTrackBits (rig, kPositions[0]).size();
        cells = turn - kShorter;

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        for (size_t i = 0; i < kTracks; i++)
        {
            std::vector<uint8_t>  bits = MakeSourceTrack (cells, kTurned[i], (uint32_t) (11 + i));
            RawWriteStream        stream;
            RawWriteFit           fit;
            std::vector<uint8_t>  window;
            ptrdiff_t             at   = 0;

            RawWriteStream::FromBits (bits, stream);
            Assert::IsTrue (stream.FitToTurn (turn, fit), L"The track fits the turn");

            if (i == 0)
            {
                AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) kPositions[i], stream, CassoLinkHost::GetTrackPercents ((Byte) (kPositions[i] / 4)), status));
            }
            else
            {
                Assert::IsTrue (pass.TryBuildAligned (before, fitBefore, kPositions[i - 1], stream, fit, kPositions[i], turn), L"The track is built after a marker");
                AssertSucceeded (rig.host->WriteRawPass (1, pass, CassoLinkHost::GetTrackPercents ((Byte) (kPositions[i] / 4)), status));
                Assert::AreNotEqual (RawWritePass::kMarkerMissed, status.done, L"The marker was found");
            }

            Assert::AreEqual ((Byte) 0, status.error);

            //  The same source bits of each track, a window turned with it.
            source.push_back ((kWindowAt + bits.size() - kTurned[i]) % bits.size());
            window.assign (bits.begin() + (ptrdiff_t) source.back(), bits.begin() + (ptrdiff_t) (source.back() + kWindow));

            at = PlacedProgramRig::FindBits (window, PlacedProgramRig::GetTrackBits (rig, kPositions[i]));
            Assert::IsTrue (at >= 0, std::format (L"Track at {} has the window", kPositions[i]).c_str());
            found.push_back ((size_t) at % turn);

            before      = stream;
            fitBefore   = fit;
            sourceCells = bits.size();
        }

        for (size_t i = 1; i < kTracks; i++)
        {
            double  inSource = std::fmod ((double) source[i] / (double) sourceCells - (double) source[i - 1] / (double) sourceCells + 1.0, 1.0) * (double) turn;
            size_t  onDisk   = (found[i] + turn - found[i - 1]) % turn;
            double  apart    = std::fmod ((double) onDisk - inSource + 1.5 * (double) turn, (double) turn) - 0.5 * (double) turn;

            Logger::WriteMessage (std::format ("Track {} is {} cells after the one before on the disk, {:.1f} in the source: {:+.1f}\n", kPositions[i], onDisk, inSource, apart).c_str());
            Assert::IsTrue (std::abs (apart) <= (double) kTolerance, std::format (L"Track {} is {:+.1f} cells from its source angle", kPositions[i], apart).c_str());
        }
    }


    //  A bit track at one quarter-track position: runs of sync bytes, each
    //  followed by nibbles that differ with the seed.
    static WozSyntheticTrack MakeFatWozTrack (uint32_t seed, int quarterTrack)
    {
        static constexpr size_t  kSectors = 16;
        static constexpr size_t  kSyncs   = 20;
        static constexpr size_t  kNibbles = 340;

        std::vector<uint8_t>  bits;
        WozSyntheticTrack     track;



        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t sync = 0; sync < kSyncs; sync++)
            {
                AppendBits (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t nibble = 0; nibble < kNibbles; nibble++)
            {
                seed = seed * 1103515245 + 12345;
                AppendBits ((Byte) (0x96 | (seed >> 16)), 0, bits);
            }
        }

        track.data.assign ((bits.size() + RawWriteStream::kBitsPerByte - 1) / RawWriteStream::kBitsPerByte, 0);

        for (size_t at = 0; at < bits.size(); at++)
        {
            track.data[at / RawWriteStream::kBitsPerByte] |= (Byte) (bits[at] << (RawWriteStream::kBitsPerByte - 1 - at % RawWriteStream::kBitsPerByte));
        }

        track.bitCount      = bits.size();
        track.quarterTracks = { quarterTrack };

        return track;
    }


    static void AppendBits (Byte value, size_t zeros, std::vector<uint8_t> & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  The bits of a stream the drive has after its leading sync bytes, which
    //  the end of the write overlaps.
    static std::vector<uint8_t> GetBitsAfterSyncs (const RawWriteStream & stream)
    {
        std::vector<uint8_t>  bits;
        size_t                padding = 0;
        size_t                syncs   = 0;



        while (syncs < stream.values.size()
               && stream.values[syncs] == 0xFF
               && stream.zeros[syncs] >= 1
               && stream.zeros[syncs] <= RawWriteStream::kSyncZeros)
        {
            padding += RawWriteStream::kBitsPerByte + stream.zeros[syncs];
            syncs++;
        }

        stream.ToWrittenBits (bits);
        bits.erase (bits.begin(), bits.begin() + (ptrdiff_t) padding);

        return bits;
    }


    //  The steps of a fat-track write of a WOZ built in memory, with the ring
    //  (track 5) at 5 and 5.5, for a turn of the rig's disk.
    static void  BuildFatSteps (ProgramRig & rig, std::vector<FatTrackStep> & outSteps)
    {
        static constexpr int  kLow      = 0;
        static constexpr int  kHalf     = 18;
        static constexpr int  kHalfHigh = 24;

        std::vector<Byte>               file;
        std::vector<WozSyntheticTrack>  woz;
        std::vector<int>                rings = { kRingLow, kRingHigh };
        uint32_t                        seed  = 1;



        for (int position : { kLow, FatTrackWrite::kBelow, kHalf, FatTrackWrite::kRingTrack, kHalfHigh, FatTrackWrite::kAbove })
        {
            woz.push_back (MakeFatWozTrack (seed++, position));
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (woz, file));
        AssertSucceeded (FatTrackWrite::BuildSteps (file, rings, PlacedProgramRig::GetTrackBits (rig, 0).size(), outSteps));
    }


    //  The step of a kind at a position, written over the link.
    static const FatTrackStep &  WriteStep (ProgramRig & rig, const std::vector<FatTrackStep> & steps, FatTrackStep::Kind kind, int position)
    {
        auto             isStep = [kind, position] (const FatTrackStep & step) { return step.kind == kind && step.position == position; };
        auto             found  = std::find_if (steps.begin(), steps.end(), isStep);
        CassoLinkStatus  status;



        Assert::IsTrue (found != steps.end(), std::format (L"A step is at position {}", position).c_str());

        AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) position, found->stream, CassoLinkHost::GetStepPercents ((size_t) (found - steps.begin()), steps.size()), status));
        Assert::AreEqual ((Byte) 0, status.error);

        return *found;
    }


    static size_t  CountFlux (ProgramRig & rig, int position)
    {
        std::vector<uint8_t>  bits = PlacedProgramRig::GetTrackBits (rig, position);



        return (size_t) std::count (bits.begin(), bits.end(), (uint8_t) 1);
    }


    //  The rings of a fat-track write, at 5 and then 5.5. The emulated drive
    //  erases what is a half track to either side of a write, so only the last
    //  ring is on the disk. A real one erases 5 too, but 6 can survive.
    TEST_METHOD (AFatTracksLastRing_ErasesTheOneBesideIt)
    {
        static constexpr Byte  kElsewhere = 8;

        PlacedProgramRig           rig;
        std::vector<Byte>          module;
        std::vector<Byte>          data;
        std::vector<FatTrackStep>  steps;
        CassoLinkStatus            status;
        const Byte                 sector[] = { 0 };



        BuildFatSteps (rig, steps);
        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        WriteStep (rig, steps, FatTrackStep::Kind::Ring, kRingLow);

        const FatTrackStep  & last = WriteStep (rig, steps, FatTrackStep::Kind::Ring, kRingHigh);

        //  The emulated drive erases what is beside a written track when the
        //  write ends, as the arm moves off it, so a sector elsewhere is read.
        AssertSucceeded (rig.host->ReadSectors (1, kElsewhere, sector, data, status));

        Assert::AreEqual ((size_t) 0, CountFlux (rig, kRingLow), L"The ring at 5 has no flux after the write at 5.5");
        Assert::IsTrue (PlacedProgramRig::FindBits (GetBitsAfterSyncs (last.stream), PlacedProgramRig::GetTrackBits (rig, kRingHigh)) >= 0, L"The ring at 5.5 is on the disk");
    }


    //  A fat-track write's erase at 6, and then track 7: the erased position
    //  has no flux at all, and the track a full track away is on the disk.
    TEST_METHOD (AFatTracksErase_LeavesNoFlux_AndTheTrackBesideItIsWritten)
    {
        static constexpr int  kErased = 24;

        PlacedProgramRig           rig;
        std::vector<Byte>          module;
        std::vector<FatTrackStep>  steps;



        BuildFatSteps (rig, steps);
        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        Assert::AreNotEqual ((size_t) 0, CountFlux (rig, kErased), L"Position 6 has a track before the erase");

        WriteStep (rig, steps, FatTrackStep::Kind::Erase, kErased);

        const FatTrackStep  & track = WriteStep (rig, steps, FatTrackStep::Kind::Track, FatTrackWrite::kAbove);

        Assert::AreEqual ((size_t) 0, CountFlux (rig, kErased), L"Position 6 has no flux");
        Assert::IsTrue (PlacedProgramRig::FindBits (GetBitsAfterSyncs (track.stream), PlacedProgramRig::GetTrackBits (rig, FatTrackWrite::kAbove)) >= 0, L"Track 7 is on the disk");
    }


    //  The nibbles of a turn of the disk and a little more, as the drive's
    //  latch has them.
    static std::vector<Byte>  GetNibbles (const std::vector<uint8_t> & bits)
    {
        static constexpr size_t  kOverlap = 4096;
        static constexpr Byte    kReady   = 0x80;

        std::vector<Byte>  nibbles;
        Byte               latch = 0;



        for (size_t at = 0; at < bits.size() + kOverlap; at++)
        {
            latch = (Byte) ((latch << 1) | bits[at % bits.size()]);

            if ((latch & kReady) != 0)
            {
                nibbles.push_back (latch);
                latch = 0;
            }
        }

        return nibbles;
    }


    //  A raw image whose tracks 5 and 6 are one stream, as Archon's are,
    //  written in the raw write's order: the ring has every sector after the
    //  tracks beside it are written.
    //
    //  As on a real drive, the ring reads at 5 only from above, and at 6 only
    //  from below. A WOZ saved of the disk has it at both, and is planned as
    //  the same ring.
    TEST_METHOD (AFatTracksRing_HasEverySector_AfterTheTracksBesideIt)
    {
        static constexpr int  kSourceTrack = 9;
        static constexpr int  kFirst       = 19;    // 4.75
        static constexpr int  kLast        = 26;    // 6.5

        PlacedProgramRig                rig;
        std::vector<Byte>               module;
        std::vector<Byte>               file;
        std::vector<WozSyntheticTrack>  woz;
        std::vector<RawWriteTrack>      tracks;
        std::vector<RawWriteSkip>       skipped;
        std::vector<uint8_t>            source  = PlacedProgramRig::GetTrackBits (rig, kSourceTrack * DiskImage::kQuarterTracksPerWholeTrack);
        std::vector<uint8_t>            onDisk;
        std::vector<int>                wide;
        auto                            isRing  = [] (const RawWriteTrack & track) { return track.fatPart == FatTrackPart::Ring; };
        const DiskImage  * image    = nullptr;
        ptrdiff_t          ring     = 0;
        int                ringSlot = -1;
        int                tooLong  = -1;



        for (int position = kFirst; position <= kLast; position++)
        {
            wide.push_back (position);
        }

        woz.push_back (MakeFatWozTrack (1, FatTrackWrite::kBelow));
        woz.push_back (CaptureTestTracks::MakeTrack (source, wide));
        woz.push_back (MakeFatWozTrack (2, FatTrackWrite::kAbove));

        AssertSucceeded (WozLoader::BuildSyntheticV21 (woz, file));
        AssertSucceeded (RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong));

        ring = std::ranges::find_if (tracks, isRing) - tracks.begin();
        Assert::IsTrue (ring < (ptrdiff_t) tracks.size(), L"The raw write has a ring");

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        for (size_t at = 0; at < tracks.size(); at++)
        {
            RawWriteFit      fit;
            CassoLinkStatus  status;

            Assert::IsTrue (FatTrackWrite::FitTrack (tracks[at], source.size(), fit), std::format (L"Position {} fits", tracks[at].position).c_str());
            AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) tracks[at].position, tracks[at].stream, CassoLinkHost::GetStepPercents (at, tracks.size()), status));
            Assert::AreEqual ((Byte) 0, status.error);
        }

        onDisk = PlacedProgramRig::GetTrackBits (rig, kRingHigh);

        Assert::IsTrue   (PlacedProgramRig::FindBits (GetBitsAfterSyncs (tracks[(size_t) ring].stream), onDisk) >= 0, L"The ring is on the disk at 5.5");
        Assert::AreEqual (NibbleFormat::kSectorsPerTrack, FatTrackWrite::CountSectors (GetNibbles (onDisk)));

        image    = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        ringSlot = image->ResolveQuarterTrack (kRingHigh);

        Assert::AreEqual    (ringSlot, image->ResolveHeadSlot (kRingLow, -1),     L"5 from above");
        Assert::AreNotEqual (ringSlot, image->ResolveHeadSlot (kRingLow, 1),      L"5 from below");
        Assert::AreEqual    (ringSlot, image->ResolveHeadSlot (kRingAbove, 1),    L"6 from below");
        Assert::AreNotEqual (ringSlot, image->ResolveHeadSlot (kRingAbove, -1),   L"6 from above");

        AssertSucceeded (WozLoader::Serialize (*image, file));
        AssertSucceeded (RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong));

        ring = std::ranges::find_if (tracks, isRing) - tracks.begin();
        Assert::IsTrue   (ring < (ptrdiff_t) tracks.size(), L"The saved image has the ring");
        Assert::AreEqual (kRingHigh, tracks[(size_t) ring].position);
    }
};
