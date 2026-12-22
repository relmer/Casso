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
//  A rate needs only some of the disk: kTracks tracks of a 5.25-inch disk and
//  kRuns runs of blocks of an 800K volume, without the first of each. The
//  first runs of a block read are trials of each stride (BlockStrideTuner), so
//  they aren't measured either. The disks' bytes are pseudo-random, so no
//  packet is shortened by the protocol's runs.
//
//  Each figure is a line of the test's output, which
//  scripts/LinkThroughput.ps1 puts in the table:
//
//      THROUGHPUT|machine|transport|speed|operation|multiple of 1 MHz|result|the figures
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkGuestThroughputTests)
{
public:

    static constexpr int     kTracks         = 9;
    static constexpr int     kRuns           = 8;
    static constexpr Byte    kRunBlocks      = 32;      // as a whole device's transfer
    static constexpr size_t  kDiskBytes      = 143'360;
    static constexpr size_t  kBlockBytes     = 512;
    static constexpr size_t  kFirstDataBlock = 64;
    static constexpr Byte    kVolumeNumber   = 254;

    //  The least and the most a 1 MHz Apple's rate can be, in KB/s: past the
    //  most, the line is over 115,200 baud, and under the least, a transfer
    //  had a wait that isn't the drive's.
    static constexpr double  kLeastRate = 1.5;
    static constexpr double  kMostRate  = 11.25;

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
    static LinkThroughput  Measure (VirtualTimeRig & rig, const char * machineName, const char * operation, int first, int steps, bool isWrite, const Work & work)
    {
        LinkThroughput  figures;
        double          rate    = 0.0;
        bool            isDone  = false;
        auto            run     = rig.session->RunSiderReport ([&figures, &work, first, steps] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> &, const std::function<bool()> &)
        {
            HRESULT  hr = S_OK;



            for (int step = 0; step < steps; step++)
            {
                if (step == first)
                {
                    host.StartThroughput (VirtualTimeRig::kBaud);
                }

                hr = work (host, step);
                CHR (hr);
            }

            figures = host.GetThroughput();

        Error:
            return hr;
        });



        isDone = rig.Await (run);
        Assert::IsTrue (isDone, TextEncoding::NarrowToWide (std::format ("{} {}: {:08X} {}{}", machineName, operation, (uint32_t) run->result, run->message, rig.Describe (0))).c_str());

        rate = isWrite ? figures.GetSentRate() : figures.GetReceivedRate();
        Logger::WriteMessage (std::format ("THROUGHPUT|Casso {}|Serial, 115,200 baud|Guest time|{}|1.0|ok|{}\n", machineName, operation, figures.Describe()).c_str());
        Assert::IsTrue (rate > kLeastRate && rate < kMostRate, std::format (L"{:.2f} KB/s", rate).c_str());

        return figures;
    }

    //  The tracks and the blocks written and read, and what is read compared
    //  with what was written.
    static void  RunMachine (const char * machineId, const char * machineName)
    {
        static constexpr size_t  kTrackBytes = NibbleFormat::kSectorsPerTrack * 256;

        VirtualTimeRig::Options  options;
        std::vector<Byte>        disk    = MakeRandom (kDiskBytes, 1);
        std::vector<Byte>        blocks  = MakeRandom ((size_t) kRunBlocks * kBlockBytes * kRuns, 2);
        std::vector<Byte>        sectors (NibbleFormat::kSectorsPerTrack);
        CassoLinkBlockDevice     device;
        bool                     isListed = false;



        options.machineId  = machineId;
        options.disk       = MakeRandom (kDiskBytes, 4);
        options.volume     = MakeVolume();
        options.skipsPolls = std::string (machineId) != "Apple2cPlus";   // a poll takes less time at the //c Plus's fast speed
        std::iota (sectors.begin(), sectors.end(), (Byte) 0);

        VirtualTimeRig  rig (std::move (options));

        Assert::IsTrue (rig.isReady, TextEncoding::NarrowToWide (rig.Describe (0)).c_str());

        Measure (rig, machineName, "Write 5.25 disk", 1, kTracks, true, [&disk] (CassoLinkHost & host, int track)
        {
            CassoLinkStatus  status;
            HRESULT          hr = host.WriteTrack (1, (Byte) track, kVolumeNumber, std::span<const Byte> (disk).subspan (track * kTrackBytes, kTrackBytes), status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });

        Measure (rig, machineName, "Read 5.25 disk", 1, kTracks, false, [&disk, &sectors] (CassoLinkHost & host, int track)
        {
            CassoLinkStatus    status;
            std::vector<Byte>  data;
            bool               isSame = false;
            HRESULT            hr     = host.ReadSectors (1, (Byte) track, sectors, data, status);



            CHR (hr);
            isSame = std::ranges::equal (data, std::span<const Byte> (disk).subspan (track * kTrackBytes, kTrackBytes));
            CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_CRC));

        Error:
            return hr;
        });

        isListed = rig.Await (rig.session->ListBlockDevices()) && !rig.session->GetBlockDevices().empty();
        Assert::IsTrue (isListed, TextEncoding::NarrowToWide ("the 800K volume is listed" + rig.Describe (0)).c_str());
        device = rig.session->GetBlockDevices().front();

        Measure (rig, machineName, "Write 800K blocks", 1, kRuns, true, [&blocks, &device] (CassoLinkHost & host, int run)
        {
            static constexpr size_t  kRunBytes = (size_t) kRunBlocks * kBlockBytes;

            CassoLinkStatus  status;
            HRESULT          hr = host.WriteBlocks (device, (uint32_t) (kFirstDataBlock + run * kRunBlocks), std::span<const Byte> (blocks).subspan (run * kRunBytes, kRunBytes), false, status);



            CHR (hr);
            hr = CassoLinkSession::FromStatusError (status.error);
            CHR (hr);

        Error:
            return hr;
        });

        Measure (rig, machineName, "Read 800K blocks", BlockStrideTuner::kMaxStride, kRuns, false, [&blocks, &device] (CassoLinkHost & host, int run)
        {
            static constexpr size_t  kRunBytes = (size_t) kRunBlocks * kBlockBytes;

            CassoLinkStatus    status;
            std::vector<Byte>  data;
            bool               isSame = false;
            HRESULT            hr     = host.ReadBlocks (device, (uint32_t) (kFirstDataBlock + run * kRunBlocks), kRunBlocks, false, data, status);



            CHR (hr);
            isSame = std::ranges::equal (data, std::span<const Byte> (blocks).subspan (run * kRunBytes, kRunBytes));
            CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_CRC));

        Error:
            return hr;
        });
    }



    TEST_METHOD (Throughput_CassoApple2e)     { RunMachine ("Apple2eEnhanced", "//e"); }
    TEST_METHOD (Throughput_CassoApple2c)     { RunMachine ("Apple2c",         "//c"); }
    TEST_METHOD (Throughput_CassoApple2cPlus) { RunMachine ("Apple2cPlus",     "//c Plus"); }
};
