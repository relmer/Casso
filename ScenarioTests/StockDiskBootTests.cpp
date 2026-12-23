#include "Pch.h"

#include "EhmTestHelper.h"
#include "TestMachine.h"
#include "CassoExplorer/ExplorerBootWorker.h"
#include "CassoLink/FullSend/FullSendManifestFile.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootProbe.h"
#include "DiskCheck/GivenNames.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StockDiskBootScenarioTests
//
//  ExplorerBootWorker on images in a real folder, which it reads, renames and
//  stores a thumbnail for. Each disk has only a small program that fills a row
//  of the screen.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StockDiskBootScenarioTests)
{
public:

    static HRESULT  BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    //  The screen changes, the drive stops, and the program reads the
    //  keyboard, which is a boot to BootProbe.
    static std::vector<Byte>  MakeBootDisk()
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                    //  one sector to load
            0x20, 0x58, 0xFC,        //  $801  JSR HOME
            0xA9, 0xC1,              //  $804  LDA #'A'
            0xA2, 0x27,              //  $806  LDX #39
            0x9D, 0x00, 0x04,        //  $808  STA $0400,X
            0xCA,                    //  $80B  DEX
            0x10, 0xFA,              //  $80C  BPL $808
            0xAD, 0xE8, 0xC0,        //  $80E  LDA MOTOROFF
            0xAD, 0x00, 0xC0,        //  $811  LDA KBD
            0x4C, 0x11, 0x08,        //  $814  JMP $0811
        };

        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);



        std::copy (std::begin (kProgram), std::end (kProgram), disk.begin());

        return disk;
    }


    //  The program is at its end in the first few slices, so these limits are
    //  shorter than an operating system needs.
    static BootProbe::Limits  MakeLimits()
    {
        BootProbe::Limits  limits;



        limits.sliceCycles   = 100'000;
        limits.settledSlices = 2;
        limits.bootedSlices  = 1;

        return limits;
    }


    //  A disk image as a file: queued, booted and stored; a file that
    //  isn't a disk image has no report; and a path queued twice while it
    //  waits is booted once.
    TEST_METHOD (AQueuedImage_IsBooted_AndItsThumbnailStored)
    {
        std::filesystem::path             root  = std::filesystem::temp_directory_path() / std::format (L"CassoBootWorker{}", ::GetCurrentProcessId());
        std::filesystem::path             image = root / L"0001.dsk";
        std::filesystem::path             other = root / L"notes.txt";
        std::vector<Byte>                        master    = MakeBootDisk();
        std::vector<Byte>                        png;
        ThumbnailRecord                          record;
        bool                                     isUserSet = false;
        std::mutex                               lock;
        std::vector<ExplorerBootWorker::Result>  results;
        std::atomic<bool>                        isBusy    { true };
        std::vector<size_t>                      counts;



        std::filesystem::remove_all (root);
        std::filesystem::create_directories (root);

        {
            std::ofstream  out (image, std::ios::binary);

            out.write ((const char *) master.data(), (std::streamsize) master.size());
        }

        {
            std::ofstream  out (other, std::ios::binary);

            out << "not a disk";
        }

        {
            ThumbnailStore      store (root / L"cache");
            ExplorerBootWorker  worker (store, BuildFromFixtures);

            worker.SetLimits (MakeLimits());
            worker.SetBusy ([&isBusy]() { return isBusy.load(); });
            worker.SetOnCount ([&lock, &counts, &worker]() { std::lock_guard  guard (lock); counts.push_back (worker.GetPending()); });
            worker.SetDone ([&lock, &results] (const ExplorerBootWorker::Result & result)
            {
                std::lock_guard  guard (lock);

                results.push_back (result);
            });

            worker.Queue (image.wstring(), "Apple //e enhanced", "Modem");
            worker.Queue (image.wstring(), "Apple //e enhanced");
            worker.Queue (other.wstring(), "");

            Assert::AreEqual ((size_t) 2, worker.GetPending(), L"A path waiting isn't queued twice");

            isBusy = false;
            worker.WaitUntilIdle();

            Assert::AreEqual ((size_t) 2, results.size());
            Assert::IsTrue (!counts.empty() && counts.front() == 1 && counts.back() == 0, L"The count is reported as images are queued, and 0 once both are done");
            Assert::IsTrue (results[0].hasReport && results[0].verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (results[0].reason).c_str());
            Assert::AreEqual (std::string ("Apple2eEnhanced"), results[0].machine);
            Assert::AreEqual (std::string ("Modem"), results[0].source);
            Assert::AreEqual (std::string ("0001.dsk booted on the enhanced Apple //e."), ExplorerBootWorker::Describe (results[0]));
            Assert::AreEqual (std::string ("notes.txt couldn't be read as a disk image, so it wasn't booted."), ExplorerBootWorker::Describe (results[1]));
            Assert::IsFalse (results[1].hasReport, L"A file that isn't a disk image");

            AssertSucceeded (store.Find (image, png, record, isUserSet));
            Assert::IsFalse (png.empty(), L"The thumbnail is stored");
            Assert::AreEqual (std::string ("booted"), record.verdict);
        }

        std::filesystem::remove_all (root);
    }



    //  A raw capture saved as a number, whose disk's fingerprint has the
    //  user's name for an earlier capture, is renamed to its number and that
    //  name, in the folder and in its manifest row. Its row has the sector
    //  read's unreadable sectors, and it counts as complete all the same.
    TEST_METHOD (ARawCapture_TakesTheNameGivenToItsFingerprint)
    {
        std::filesystem::path       root        = std::filesystem::temp_directory_path() / std::format (L"CassoBootGiven{}", ::GetCurrentProcessId());
        std::filesystem::path       image       = root / L"0031.dsk";
        std::string                 fingerprint = std::string (64, 'a');
        std::vector<Byte>           master      = MakeBootDisk();
        FullSendManifest            manifest;
        FullSendRow                 row;
        std::vector<Byte>           text;
        Win32DiskFileIo             io;
        ExplorerBootWorker::Result  result;
        std::string                 found;
        bool                        isRaw       = false;



        std::filesystem::remove_all (root);
        std::filesystem::create_directories (root);

        {
            std::ofstream  out (image, std::ios::binary);

            out.write ((const char *) master.data(), (std::streamsize) master.size());
        }

        row.sequence    = 31;
        row.file        = "0031.dsk";
        row.fingerprint = fingerprint;
        row.hash        = std::string (64, 'b');
        row.time        = "2026-11-14T10:00:00";
        row.status      = FullSendManifest::kStatusRawCapture;
        row.unreadable  = 496;
        manifest.Add (row);
        text = manifest.Format();

        {
            std::ofstream  out (root / FullSendManifest::kFileName, std::ios::binary);

            out.write ((const char *) text.data(), (std::streamsize) text.size());
        }

        {
            ThumbnailStore      store (root / L"cache");
            GivenNames          given (root / L"cache");
            ExplorerBootWorker  worker (store, BuildFromFixtures);

            AssertSucceeded (given.Set (fingerprint, "Archon"));

            worker.SetLimits     (MakeLimits());
            worker.SetManifestIo (&io);
            worker.SetGivenNames (&given);

            result = worker.Check (image.wstring(), "Apple //e enhanced");
        }

        Assert::AreEqual (std::string ("0031.dsk"), result.renamedFrom);
        Assert::IsTrue (result.isComplete, L"A raw capture has every track");
        Assert::IsTrue (std::filesystem::exists (root / L"0031 Archon.dsk"), L"Renamed in the folder");

        AssertSucceeded (FullSendManifestFile::FindFingerprint (io, root.string(), "0031 Archon.dsk", found, isRaw));
        Assert::AreEqual (fingerprint, found, L"Renamed in the manifest");

        std::filesystem::remove_all (root);
    }
};
