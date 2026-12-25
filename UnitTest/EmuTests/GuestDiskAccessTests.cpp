#include "Pch.h"

#include "GuestProgramRig.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Ui/DiskInspector/SectorAccess.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestDiskAccessTests
//
//  The sectors the drive marks as read and written while DOS 3.3 runs
//  CATALOG, SAVE and RUN, against the sectors in DOS's RWTS calls. The test
//  steps the CPU one instruction at a time and takes each call's track, sector
//  and command from the IOB at RWTS's entry.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestDiskAccessTests)
{
public:

    using SectorKey = std::pair<int, int>;


    //  The program stores the first signature byte, saves itself and runs the
    //  copy. The copy finds that byte in memory, stores the second, and ends.
    TEST_METHOD (CatalogSaveAndRun_MarkTheSectorsInRwtsCalls)
    {
        constexpr int       kSlot       = 6;
        constexpr int       kDrive      = 0;
        constexpr uint64_t  kStartSlice = 100ULL;

        TestMachine           machine ("Apple2e", TestMachine::Slots::DiskOnly);
        std::vector<Byte>     image   = GuestProgramRig::MakeDos33Disk();
        std::set<SectorKey>   tracedReads;
        std::set<SectorKey>   tracedWrites;
        std::set<SectorKey>   markedReads;
        std::set<SectorKey>   markedWrites;
        DiskAccessLog::Spans  readsBefore;
        DiskAnalysis          analysis;



        GuestProgramRig::WriteDos33Basic (image, "HELLO", "10 IF PEEK(768) = 90 THEN POKE 769,165: END\n"
                                                          "20 POKE 768,90\n"
                                                          "30 PRINT CHR$(4)\"CATALOG\"\n"
                                                          "40 PRINT CHR$(4)\"SAVE NEWPROG\"\n"
                                                          "50 PRINT CHR$(4)\"RUN NEWPROG\"\n");
        GuestProgramRig::StartDos33 (machine, image);
        GuestRun::RunUntil (machine, [&machine] () { return machine.GetMemoryBus().ReadByte (GuestProgramRig::kSignatureAddress) == GuestProgramRig::kSignatureFirst; },
                            GuestProgramRig::kBootCap, L"DOS runs the greeting", kStartSlice);

        const DiskAccessLog &  log = machine.GetRefs().diskController->GetDrive (kDrive).GetAccessLog();

        TraceRwts (machine, log, readsBefore, tracedReads, tracedWrites);

        Assert::IsFalse (tracedReads.empty(),  L"DOS read some sectors");
        Assert::IsFalse (tracedWrites.empty(), L"and wrote some");

        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (*machine.GetDiskStore().GetImage (kSlot, kDrive), 1, "access.dsk", 0, false), DecodeSettings::MakeStandard(), analysis);

        markedReads  = GetMarked (analysis, readsBefore, log.GetReads(),  false);
        markedWrites = GetMarked (analysis, {},          log.GetWrites(), true);

        Assert::AreEqual (Format (tracedReads),  Format (markedReads),  L"the sectors marked read are the ones RWTS read");
        Assert::AreEqual (Format (tracedWrites), Format (markedWrites), L"the sectors marked written are the ones RWTS wrote");
    }


private:

    //  Runs until the second signature byte is stored, adding each RWTS read
    //  and write as a whole track and DOS-order sector index. The log counts a
    //  sector as read at the first nibble the guest takes after it, so the
    //  greeting's last sector counts when CATALOG's first read starts, and
    //  `outBefore` is the log's reads at that point.
    static void  TraceRwts (TestMachine & machine, const DiskAccessLog & log, DiskAccessLog::Spans & outBefore, std::set<SectorKey> & outReads, std::set<SectorKey> & outWrites)
    {
        constexpr Word      kRwtsEntry    = 0xBD00;
        constexpr size_t    kIobTrack     = 0x04;
        constexpr size_t    kIobSector    = 0x05;
        constexpr size_t    kIobCommand   = 0x0C;
        constexpr Byte      kCommandRead  = 0x01;
        constexpr Byte      kCommandWrite = 0x02;
        constexpr uint32_t  kSignSteps    = 1'000;

        EmuCpu    & cpu        = *machine.GetCpu();
        uint64_t    cycles     = 0;
        uint32_t    steps      = 0;
        bool        isSigned   = false;
        bool        hasBefore  = false;
        uint64_t    generation = log.GetGeneration();



        while (!isSigned && cycles < GuestProgramRig::kBootCap)
        {
            if (cpu.GetPC() == kRwtsEntry)
            {
                std::vector<Byte>  iob = GuestSession::GuestBytesAt (machine, static_cast<Word> ((cpu.GetA() << 8) | cpu.GetY()), kIobCommand + 1);
                SectorKey          key = { iob[kIobTrack], iob[kIobSector] };

                if (iob[kIobCommand] == kCommandRead)
                {
                    outReads.insert (key);
                }
                else if (iob[kIobCommand] == kCommandWrite)
                {
                    outWrites.insert (key);
                }
            }

            cycles += machine.GetRunner().StepOne();
            steps++;

            if (!hasBefore && log.GetGeneration() != generation)
            {
                outBefore = log.GetReads();
                hasBefore = true;
            }

            if (steps % kSignSteps == 0)
            {
                isSigned = GuestProgramRig::HasSignature (machine);
            }
        }

        Assert::IsTrue (isSigned, L"the saved program ran");
    }


    //  The sectors whose count went up between the two logs, by whole track
    //  and DOS-order sector index, as the inspector counts them on the disk now.
    static std::set<SectorKey>  GetMarked (const DiskAnalysis & analysis, const DiskAccessLog::Spans & before, const DiskAccessLog::Spans & after, bool isWrite)
    {
        std::set<SectorKey>  marked;



        for (int track = 0; track * DiskImage::kQuarterTracksPerWholeTrack < DiskImage::kQuarterTrackCount; track++)
        {
            size_t  qt   = static_cast<size_t> (track * DiskImage::kQuarterTracksPerWholeTrack);
            int     slot = analysis.entries[qt].slot;

            if (slot < 0)
            {
                Assert::IsTrue (after[qt].empty(), L"no access on a track with no sectors");
                continue;
            }

            const TrackAnalysis &  analyzed = *analysis.tracks[static_cast<size_t> (slot)];
            vector<uint32_t>       was      = isWrite ? SectorAccess::CountWrites (analyzed, before[qt]) : SectorAccess::CountReads (analyzed, before[qt]);
            vector<uint32_t>       now      = isWrite ? SectorAccess::CountWrites (analyzed, after[qt])  : SectorAccess::CountReads (analyzed, after[qt]);

            for (size_t s = 0; s < analyzed.sectors.size(); s++)
            {
                if (now[s] > was[s])
                {
                    marked.insert ({ track, analyzed.sectors[s].dosOrderIndex });
                }
            }
        }

        return marked;
    }


    static std::wstring  Format (const std::set<SectorKey> & sectors)
    {
        std::wstring  text;



        for (const SectorKey & key : sectors)
        {
            text += std::format (L"T{}S{} ", key.first, key.second);
        }

        return text;
    }
};
