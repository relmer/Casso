#include "Pch.h"

#include "Debugger/Reverse/SnapshotCompressor.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "FakeDiskFileIo.h"
#include "HResultAssert.h"
#include "Shell/MachineStateFile.h"
#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskStateTimingTests
//
//  The time to pack and unpack a hard disk's image for a machine state file,
//  and to save the whole state. The times are for a Release build: each one
//  is written to the test output, and one image's pack on the thread that
//  saves the state has a limit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HardDiskStateTimingTests)
{
public:

    static constexpr size_t  kBlockBytes   = 512;
    static constexpr size_t  kImageBlocks  = 65535;
    static constexpr int     kScsiSlot     = 7;
    static constexpr double  kPackLimitMs  = 2000.0;

    TEST_METHOD (PackAndUnpackCostIsMeasured)
    {
        TimeImages (L"blank image",          MakeBlankImage(), 1);
        TimeImages (L"incompressible image", MakeNoiseImage(), 1);
        TimeImages (L"blank images",          MakeBlankImage(), AppleScsiCard::kTargets);
        TimeImages (L"incompressible images", MakeNoiseImage(), AppleScsiCard::kTargets);
    }


    TEST_METHOD (WholeSaveCostIsMeasured)
    {
        TimeSave (L"blank image",           MakeBlankImage(), 1);
        TimeSave (L"incompressible image",  MakeNoiseImage(), 1);
        TimeSave (L"blank images",          MakeBlankImage(), AppleScsiCard::kTargets);
        TimeSave (L"incompressible images", MakeNoiseImage(), AppleScsiCard::kTargets);
    }


private:

    using Clock = std::chrono::steady_clock;


    static double GetElapsedMs (Clock::time_point start)
    {
        return std::chrono::duration<double, std::milli> (Clock::now() - start).count();
    }


    static std::vector<Byte> MakeBlankImage()
    {
        return std::vector<Byte> (kImageBlocks * kBlockBytes, 0);
    }


    //  Bytes from a generator with a fixed seed, which MSZIP can't pack.
    static std::vector<Byte> MakeNoiseImage()
    {
        constexpr uint64_t  kSeed  = 0xCA550001;
        std::vector<Byte>   image (kImageBlocks * kBlockBytes, 0);
        std::mt19937_64     random (kSeed);
        uint64_t            word   = 0;



        for (size_t at = 0; at < image.size(); at += sizeof (word))
        {
            word = random();
            memcpy (image.data() + at, &word, sizeof (word));
        }

        return image;
    }


    static void TimeImages (const wchar_t * what, const std::vector<Byte> & image, int count)
    {
        SnapshotCompressor  compressor (COMPRESS_ALGORITHM_MSZIP);
        std::vector<Byte>   packed;
        std::vector<Byte>   unpacked;
        double              packMs   = 0.0;
        double              unpackMs = 0.0;
        Clock::time_point   start;
        HRESULT             hr       = S_OK;



        for (int i = 0; i < count; i++)
        {
            start   = Clock::now();
            hr      = compressor.Compress (image.data(), image.size(), packed);
            packMs += GetElapsedMs (start);
            AssertSucceeded (hr, L"Compress");

            start     = Clock::now();
            hr        = compressor.Decompress (packed, image.size(), unpacked);
            unpackMs += GetElapsedMs (start);
            AssertSucceeded (hr, L"Decompress");
        }

        Assert::IsTrue (unpacked == image, L"the image unpacks to the same bytes");

        Logger::WriteMessage (std::format (L"{} x {}: pack {:.0f} ms, unpack {:.0f} ms, {} bytes packed each\n",
                                           count, what, packMs, unpackMs, packed.size()).c_str());

#ifdef NDEBUG
        Assert::IsTrue (packMs / count < kPackLimitMs, L"one image packs within the limit");
#endif
    }


    //  The first save, and a second one with no write between. The file is
    //  written to the temporary folder, as the program writes its state.
    static void TimeSave (const wchar_t * what, const std::vector<Byte> & image, int count)
    {
        FakeDiskFileIo          io;
        TestMachine::BlockCard  card;
        std::filesystem::path   path    = std::filesystem::temp_directory_path() / std::format ("casso-state-timing-{}.cassostate", GetCurrentProcessId());
        std::vector<Byte>       bytes;
        MachineStateError       error;
        double                  buildMs = 0.0;
        double                  againMs = 0.0;
        double                  writeMs = 0.0;
        double                  parseMs = 0.0;
        MachineStateContents    contents;
        std::error_code         ec;
        Clock::time_point       start;
        HRESULT                 hr      = S_OK;



        card.slot   = kScsiSlot;
        card.device = kpszAppleScsiCardDevice;
        card.ports.assign (static_cast<size_t> (count), PortConfig {});

        for (int i = 0; i < count; i++)
        {
            std::string  imagePath = std::format ("C:\\Disks\\disk{}.hdv", i);



            io.files[imagePath]                         = image;
            io.stamps[imagePath]                        = FileStamp { image.size(), 1 };
            card.ports[static_cast<size_t> (i)].device = kpszHd20scDevice;
            card.ports[static_cast<size_t> (i)].image  = imagePath;
        }

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);

        start   = Clock::now();
        hr      = MachineStateFile::Build (machine, bytes, error);
        buildMs = GetElapsedMs (start);
        AssertSucceeded (hr, L"Build");

        start   = Clock::now();
        hr      = MachineStateFile::Build (machine, bytes, error);
        againMs = GetElapsedMs (start);
        AssertSucceeded (hr, L"Build with no write since the last one");

        start   = Clock::now();
        hr      = DiskFileCommit::WriteFileAtomically (path.string(), bytes);
        writeMs = GetElapsedMs (start);
        std::filesystem::remove (path, ec);
        AssertSucceeded (hr, L"WriteFileAtomically");

        start   = Clock::now();
        hr      = MachineStateFile::Parse (bytes, contents, error);
        parseMs = GetElapsedMs (start);
        AssertSucceeded (hr, L"Parse");

        Logger::WriteMessage (std::format (L"{} x {}: build {:.0f} ms, build again {:.0f} ms, write {:.0f} ms, parse {:.0f} ms, {} bytes\n",
                                           count, what, buildMs, againMs, writeMs, parseMs, bytes.size()).c_str());
    }
};





