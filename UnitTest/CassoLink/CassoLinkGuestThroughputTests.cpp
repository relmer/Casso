#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkThroughput.h"
#include "Core/Prng.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkGuestThroughputTests
//
//  The link's KB/s each way and its line-busy share on Casso's Apples, in
//  guest time: the bytes on the line over the Apple's seconds at 1 MHz, with
//  the PC and the Apple on one virtual clock (VirtualTimeRig). The PC takes
//  no time, so the figures are the Apple's, the drives', and the line's, and
//  are the same on every run.
//
//  Each operation of a machine is a test, on a rig its tests share.
//  A test moves a short sample, enough to find a wait that isn't the drive's.
//  With CASSO_LINK_THROUGHPUT_FULL set, as scripts/LinkThroughput.ps1 does, the
//  sample is kFullSample, for the figures in the table. The first of its steps
//  aren't measured: the drive starts, and the first runs of blocks are trials
//  of each order (BlockOrderTuner). The disks' bytes are pseudo-random,
//  so no packet is shortened by the protocol's runs.
//
//  Each figure is a line of the test's output, which
//  the script puts in the table:
//
//      THROUGHPUT|machine|transport|speed|operation|multiple of 1 MHz|result|the figures
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkGuestThroughputTests)
{
public:

    //  How much an operation's test moves.
    struct Sample
    {
        int   tracks     = 0;
        int   runs       = 0;
        Byte  runBlocks  = 0;      // the most, as a request ends on a track or a side
        int   firstTrack = 0;      // the first step measured
        int   firstWrite = 0;
        int   firstRead  = 0;
    };

    static constexpr Sample  kFullSample     = { 9, BlockOrderTuner::kTrialRuns + 6, 32, 1, BlockOrderTuner::kTrialRuns, BlockOrderTuner::kTrialRuns };
    static constexpr Sample  kShortSample    = { 1, 1, 3, 0, 0, 0 };
    static constexpr size_t  kDiskBytes      = 143'360;
    static constexpr size_t  kBlockBytes     = 512;
    static constexpr size_t  kFirstDataBlock = 72;
    static constexpr size_t  kFirstWritten   = 512;     // the blocks a write moves, apart from those read
    static constexpr Byte    kVolumeNumber   = 254;

    //  The least and the most an Apple's rate can be at 115,200 baud, in KB/s:
    //  past the most, the line is faster than its speed, and under the least, a
    //  transfer had a wait that isn't the drive's.
    static constexpr double  kLeastRate = 1.0;
    static constexpr double  kMostRate  = 11.25;

    //  The most over an Uthernet II, which has no speed of its line: a disk's.
    static constexpr double  kMostNetRate = 39.0;

    //  A request's blocks.
    struct Run
    {
        uint32_t  first = 0;
        Byte      count = 0;
    };

    struct Machine
    {
        const char  * id   = nullptr;
        const char  * name = nullptr;
        DWORD         baud = VirtualTimeRig::kBaud;      // or 0 for an Uthernet II
    };

    static constexpr Machine  kIIe         = { "Apple2eEnhanced", "//e" };
    static constexpr Machine  kIIc         = { "Apple2c",         "//c" };
    static constexpr Machine  kIIcPlus     = { "Apple2cPlus",     "//c Plus" };
    static constexpr Machine  kGsParts     = { "Apple2eGs",       "// Franken-GS" };     // on a PC whose port is no faster
    static constexpr Machine  kGsPartsFast = { "Apple2eGs",       "// Franken-GS", LinkProgram::kIIgsBaud };
    static constexpr Machine  kIIeNet      = { "Apple2eEnhanced", "//e",           0 };
    static constexpr Machine  kGsPartsNet  = { "Apple2eGs",       "// Franken-GS", 0 };

    using Work = std::function<HRESULT (CassoLinkHost & host, int step)>;

    static std::vector<Byte>  MakeRandom (size_t size, uint64_t seed)
    {
        std::vector<Byte>  bytes (size);
        Prng               random (seed);



        for (Byte & each : bytes)
        {
            each = random.NextByte();
        }

        return bytes;
    }

    //  An 800K ProDOS volume whose free blocks are pseudo-random.
    static std::vector<Byte>  MakeVolume()
    {
        std::vector<Byte>  volume (BlockBootBuilder::k800KBlocks * kBlockBytes, 0);
        std::vector<Byte>  data = MakeRandom (volume.size() - kFirstDataBlock * kBlockBytes, 3);



        AssertSucceeded (ProDosSkeleton::Write (volume, "SPEEDTEST"));
        std::copy (data.begin(), data.end(), volume.begin() + kFirstDataBlock * kBlockBytes);
        return volume;
    }

    //  Runs `work` for each step from 0, with the line's bytes and the Apple's
    //  time counted from step `first`.
    static LinkThroughput  Measure (VirtualTimeRig & rig, const Machine & machine, const char * operation, int first, int steps, bool isWrite, const Work & work)
    {
        LinkThroughput  figures;
        std::string     transport = machine.baud != 0 ? std::format ("Serial, {},{:03} baud", machine.baud / 1000, machine.baud % 1000) : "Uthernet II";
        double          most      = machine.baud != 0 ? kMostRate * machine.baud / VirtualTimeRig::kBaud : kMostNetRate;
        double          rate      = 0.0;
        bool            isDone    = false;
        auto            run       = rig.session->RunSiderReport ([&figures, &work, &machine, first, steps] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> &, const std::function<bool()> &)
        {
            HRESULT  hr = S_OK;



            for (int step = 0; step < steps; step++)
            {
                if (step == first)
                {
                    host.StartThroughput (machine.baud);
                }

                hr = work (host, step);
                CHR (hr);
            }

            figures = host.GetThroughput();

        Error:
            return hr;
        });



        isDone = rig.Await (run);
        Assert::IsTrue (isDone, TextEncoding::NarrowToWide (std::format ("{} {}: {:08X} {}{}", machine.name, operation, (uint32_t) run->result, run->message, rig.Describe (0))).c_str());

        rate = isWrite ? figures.GetSentRate() : figures.GetReceivedRate();
        Logger::WriteMessage (std::format ("THROUGHPUT|Casso {}|{}|Guest time|{}|1.0|ok|{}\n", machine.name, transport, operation, figures.Describe()).c_str());
        Assert::IsTrue (rate > kLeastRate && rate < most, std::format (L"{:.2f} KB/s", rate).c_str());

        return figures;
    }

    static const Sample &  GetSample()
    {
        static const bool  s_isFull = GetEnvironmentVariableW (L"CASSO_LINK_THROUGHPUT_FULL", nullptr, 0) != 0;



        return s_isFull ? kFullSample : kShortSample;
    }

    static std::map<std::string, std::unique_ptr<VirtualTimeRig>> &  GetRigs()
    {
        static std::map<std::string, std::unique_ptr<VirtualTimeRig>>  s_rigs;



        return s_rigs;
    }

    //  The machine's rig for a drive, started the first time. The block
    //  module's memory is a track write's as well, so the two drives have
    //  separate rigs. Each has its drive used once, as the first use is slower.
    static VirtualTimeRig &  GetRig (const Machine & machine, bool isBlocks)
    {
        std::unique_ptr<VirtualTimeRig>  & rig      = GetRigs()[std::format ("{} {} {}", machine.id, machine.baud, isBlocks ? "blocks" : "tracks")];
        bool                               isListed = false;



        if (rig == nullptr)
        {
            VirtualTimeRig::Options  options;

            options.machineId  = machine.id;
            options.disk       = MakeRandom (kDiskBytes, 4);
            options.mostBaud   = machine.baud;
            options.medium     = machine.baud != 0 ? VirtualTimeRig::Medium::Serial : VirtualTimeRig::Medium::Network;

            if (isBlocks || options.machineId == kIIcPlus.id)               // which must have a volume
            {
                options.volumes = { MakeVolume() };
            }

            rig = std::make_unique<VirtualTimeRig> (std::move (options));
            Assert::IsTrue (rig->isReady, TextEncoding::NarrowToWide (rig->Describe (0)).c_str());

            if (isBlocks)
            {
                isListed = rig->Await (rig->session->ListBlockDevices()) && !rig->session->GetBlockDevices().empty();
                Assert::IsTrue (isListed, TextEncoding::NarrowToWide ("the 800K volume is listed" + rig->Describe (0)).c_str());
            }

            rig->Await (rig->session->RunSiderReport ([&rig, isBlocks] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> &, const std::function<bool()> &)
            {
                const Byte         kFirst[] = { 0 };
                CassoLinkStatus    status;
                std::vector<Byte>  data;



                return isBlocks ? host.ReadBlocks (rig->session->GetBlockDevices().front(), 0, 1, false, data, status) : host.ReadSectors (1, 0, kFirst, data, status);
            }));
        }

        return *rig;
    }

    static void  RunWriteTracks (const Machine & machine)
    {
        static constexpr size_t  kTrackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        const Sample       & sample = GetSample();
        VirtualTimeRig     & rig    = GetRig (machine, false);
        std::vector<Byte>    disk   = MakeRandom (sample.tracks * kTrackBytes, 1);



        Measure (rig, machine, "Write 5.25 disk", sample.firstTrack, sample.tracks, true, [&disk] (CassoLinkHost & host, int track)
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.WriteTrack (1, (Byte) track, kVolumeNumber, std::span<const Byte> (disk).subspan (track * kTrackBytes, kTrackBytes), status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });

        for (int track = 0; track < sample.tracks; track++)
        {
            std::vector<Byte>  sectors (NibbleFormat::kSectorsPerTrack);



            std::iota (sectors.begin(), sectors.end(), (Byte) 0);
            Assert::IsTrue (std::ranges::equal (VirtualTimeRig::GetSectors (rig.ReadMachineDisk(), track, sectors), std::span<const Byte> (disk).subspan (track * kTrackBytes, kTrackBytes)),
                            std::format (L"track {} on the disk", track).c_str());
        }
    }

    static void  RunReadTracks (const Machine & machine)
    {
        const Sample       & sample = GetSample();
        VirtualTimeRig     & rig    = GetRig (machine, false);
        std::vector<Byte>    sectors (NibbleFormat::kSectorsPerTrack);



        std::iota (sectors.begin(), sectors.end(), (Byte) 0);

        Measure (rig, machine, "Read 5.25 disk", sample.firstTrack, sample.tracks, false, [&rig, &sectors, &sample] (CassoLinkHost & host, int step)
        {
            CassoLinkStatus    status;
            std::vector<Byte>  data;
            bool               isSame = false;
            int                track  = sample.tracks + step;      // past those a write moves
            HRESULT            hr     = host.ReadSectors (1, (Byte) track, sectors, data, status);



            CHR (hr);
            isSame = data == VirtualTimeRig::GetSectors (rig.options.disk, track, sectors);
            CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_CRC));

        Error:
            return hr;
        });
    }

    //  The requests of a whole device's transfer that starts at first.
    static std::vector<Run>  MakeRuns (const CassoLinkBlockDevice & device, uint32_t first, const Sample & sample)
    {
        std::vector<Run>  runs;



        for (int run = 0; run < sample.runs; run++)
        {
            runs.push_back ({ first, device.GetRunCount (first, sample.runBlocks) });
            first += runs.back().count;
        }

        return runs;
    }

    static void  RunWriteBlocks (const Machine & machine)
    {
        const Sample           & sample = GetSample();
        VirtualTimeRig         & rig    = GetRig (machine, true);
        CassoLinkBlockDevice     device = rig.session->GetBlockDevices().front();
        std::vector<Run>         runs   = MakeRuns (device, kFirstWritten, sample);
        std::vector<Byte>        blocks = MakeRandom ((size_t) sample.runs * sample.runBlocks * kBlockBytes, 2);



        Measure (rig, machine, "Write 800K blocks", sample.firstWrite, sample.runs, true, [&blocks, &device, &runs] (CassoLinkHost & host, int run)
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.WriteBlocks (device, runs[run].first, std::span<const Byte> (blocks).subspan ((runs[run].first - kFirstWritten) * kBlockBytes, runs[run].count * kBlockBytes), false, status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });
    }

    static void  RunReadBlocks (const Machine & machine)
    {
        const Sample           & sample = GetSample();
        VirtualTimeRig         & rig    = GetRig (machine, true);
        CassoLinkBlockDevice     device = rig.session->GetBlockDevices().front();
        std::vector<Run>         runs   = MakeRuns (device, kFirstDataBlock, sample);



        Measure (rig, machine, "Read 800K blocks", sample.firstRead, sample.runs, false, [&rig, &device, &runs] (CassoLinkHost & host, int run)
        {
            CassoLinkStatus    status;
            std::vector<Byte>  data;
            bool               isSame = false;
            HRESULT            hr     = host.ReadBlocks (device, runs[run].first, runs[run].count, false, data, status);



            CHR (hr);
            isSame = std::ranges::equal (data, std::span<const Byte> (rig.options.volumes.front()).subspan (runs[run].first * kBlockBytes, runs[run].count * kBlockBytes));
            CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_CRC));

        Error:
            return hr;
        });
    }



    //  The rigs are started here, so no test's time has a start in it.
    TEST_CLASS_INITIALIZE (StartRigs)
    {
        for (const Machine & machine : { kIIe, kIIc, kIIcPlus, kGsParts, kGsPartsFast, kIIeNet, kGsPartsNet })
        {
            GetRig (machine, false);
            GetRig (machine, true);
        }
    }

    TEST_CLASS_CLEANUP (StopRigs) { GetRigs().clear(); }



    TEST_METHOD (Throughput_WriteTracks_CassoApple2e)       { RunWriteTracks (kIIe); }
    TEST_METHOD (Throughput_WriteTracks_CassoApple2c)       { RunWriteTracks (kIIc); }
    TEST_METHOD (Throughput_WriteTracks_CassoApple2eGs)     { RunWriteTracks (kGsParts); }
    TEST_METHOD (Throughput_WriteTracks_At230400)           { RunWriteTracks (kGsPartsFast); }
    TEST_METHOD (Throughput_WriteTracks_CassoApple2cPlus)   { RunWriteTracks (kIIcPlus); }
    TEST_METHOD (Throughput_ReadTracks_CassoApple2e)        { RunReadTracks (kIIe); }
    TEST_METHOD (Throughput_ReadTracks_CassoApple2c)        { RunReadTracks (kIIc); }
    TEST_METHOD (Throughput_ReadTracks_CassoApple2eGs)      { RunReadTracks (kGsParts); }
    TEST_METHOD (Throughput_ReadTracks_At230400)            { RunReadTracks (kGsPartsFast); }
    TEST_METHOD (Throughput_ReadTracks_CassoApple2cPlus)    { RunReadTracks (kIIcPlus); }
    TEST_METHOD (Throughput_WriteBlocks_CassoApple2e)       { RunWriteBlocks (kIIe); }
    TEST_METHOD (Throughput_WriteBlocks_CassoApple2c)       { RunWriteBlocks (kIIc); }
    TEST_METHOD (Throughput_WriteBlocks_CassoApple2eGs)     { RunWriteBlocks (kGsParts); }
    TEST_METHOD (Throughput_WriteBlocks_At230400)           { RunWriteBlocks (kGsPartsFast); }
    TEST_METHOD (Throughput_WriteBlocks_CassoApple2cPlus)   { RunWriteBlocks (kIIcPlus); }
    TEST_METHOD (Throughput_ReadBlocks_CassoApple2e)        { RunReadBlocks (kIIe); }
    TEST_METHOD (Throughput_ReadBlocks_CassoApple2c)        { RunReadBlocks (kIIc); }
    TEST_METHOD (Throughput_ReadBlocks_CassoApple2eGs)      { RunReadBlocks (kGsParts); }
    TEST_METHOD (Throughput_ReadBlocks_At230400)            { RunReadBlocks (kGsPartsFast); }
    TEST_METHOD (Throughput_ReadBlocks_CassoApple2cPlus)    { RunReadBlocks (kIIcPlus); }
    TEST_METHOD (Throughput_WriteTracks_Uthernet_Apple2e)   { RunWriteTracks (kIIeNet); }
    TEST_METHOD (Throughput_WriteTracks_Uthernet_Apple2eGs) { RunWriteTracks (kGsPartsNet); }
    TEST_METHOD (Throughput_ReadTracks_Uthernet_Apple2e)    { RunReadTracks (kIIeNet); }
    TEST_METHOD (Throughput_ReadTracks_Uthernet_Apple2eGs)  { RunReadTracks (kGsPartsNet); }
    TEST_METHOD (Throughput_WriteBlocks_Uthernet_Apple2e)   { RunWriteBlocks (kIIeNet); }
    TEST_METHOD (Throughput_WriteBlocks_Uthernet_Apple2eGs) { RunWriteBlocks (kGsPartsNet); }
    TEST_METHOD (Throughput_ReadBlocks_Uthernet_Apple2e)    { RunReadBlocks (kIIeNet); }
    TEST_METHOD (Throughput_ReadBlocks_Uthernet_Apple2eGs)  { RunReadBlocks (kGsPartsNet); }
};
