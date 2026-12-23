#include "Pch.h"

#include "EhmTestHelper.h"
#include "../UnitTest/DiskCheck/BootWorkerRig.h"
#include "CassoLink/FullSend/FullSendManifestFile.h"
#include "DiskCheck/GivenNames.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StockDiskBootScenarioTests
//
//  ExplorerBootWorker on an image in a real folder, which it reads, renames and
//  stores a thumbnail for. The disk has only a small program that fills a row
//  of the screen. ExplorerBootWorkerRunTests has the tests in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StockDiskBootScenarioTests)
{
public:
    //  A raw capture saved as a number, whose disk's fingerprint has the
    //  user's name for an earlier capture, is renamed to its number and that
    //  name, in the folder and in its manifest row. Its row has the sector
    //  read's unreadable sectors, and it counts as complete all the same.
    TEST_METHOD (ARawCapture_TakesTheNameGivenToItsFingerprint)
    {
        std::filesystem::path       root        = std::filesystem::temp_directory_path() / std::format (L"CassoBootGiven{}", ::GetCurrentProcessId());
        std::filesystem::path       image       = root / L"0031.dsk";
        std::string                 fingerprint = std::string (64, 'a');
        std::vector<Byte>           master      = BootWorkerRig::MakeBootDisk();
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
            ExplorerBootWorker  worker (store, BootWorkerRig::BuildFromFixtures);

            AssertSucceeded (given.Set (fingerprint, "Archon"));

            worker.SetLimits     (BootWorkerRig::MakeLimits());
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
