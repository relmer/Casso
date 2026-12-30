#include "Pch.h"

#include "BootWorkerRig.h"
#include "../EmuTests/InspectorTrackBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "../Inspector/RepairFixtures.h"
#include "CassoExplorer/FullSendDialog.h"
#include "Devices/Disk/Inspector/Repair/DiskRepair.h"
#include "Devices/Disk/Inspector/Repair/FileSystemCheck.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Repair/RepairCopy.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBootWorkerRunTests
//
//  ExplorerBootWorker booting images in memory: the thumbnail and result it
//  stores, and the file-system check of each image a Full Send saves. A disk
//  with bookkeeping damage that boots has the verdict Bad in its manifest
//  row, the window and the activity line, and has a repaired copy with the
//  verdict OK. A CP/M data disk is not booted. A raw capture has no verdict
//  of damage. A copy-protected disk that boots has no standard file system
//  and counts as complete.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerBootWorkerRunTests)
{
public:

    //  The worker's busy function doesn't return until Open is called, so the
    //  images a test queues are all waiting when the first is taken. The
    //  destructor opens it for a test that fails first, as the worker's
    //  destructor joins the thread.
    class Gate
    {
    public:
        ~Gate() { Open(); }

        void  Open()
        {
            m_isOpen = true;
            m_isOpen.notify_all();
        }

        bool  WaitThenReportFree()
        {
            m_isOpen.wait (false);

            return false;
        }

    private:
        std::atomic<bool>  m_isOpen { false };
    };


    //  A DOS 3.3 disk that boots, with a sector a file uses marked free and
    //  an unused one marked used.
    static std::vector<Byte>  MakeDamagedDisk()
    {
        std::vector<Byte>  disk = RepairFixtures::MakeDos33Bitmap().damaged;



        BootWorkerRig::AddBootProgram (disk);

        return disk;
    }


    //  A WOZ with the boot program on track 0 and no DOS or ProDOS: every
    //  other track has sectors of zeros.
    static std::vector<Byte>  MakeProtectedDisk()
    {
        constexpr int   kTracks = 35;
        constexpr Byte  kVolume = 254;

        std::vector<Byte>               program = BootWorkerRig::MakeBootDisk();
        std::vector<Byte>               woz;
        std::vector<WozSyntheticTrack>  tracks (kTracks);



        for (int track = 0; track < kTracks; track++)
        {
            InspectorTrackBuilder  builder;

            builder.AppendStandardTrack (DiskFieldKind::Sixteen, kVolume, (Byte) track, [&program, track] (int sector, std::array<Byte, DiskFieldFormat::kSectorBytes> & bytes)
            {
                bytes.fill (0);

                if (track == 0 && sector == 0)
                {
                    std::copy_n (program.begin(), bytes.size(), bytes.begin());
                }
            });

            builder.PackBits (tracks[track].data);
            tracks[track].bitCount      = builder.GetCellCount();
            tracks[track].quarterTracks = { 4 * track, 4 * track + 1 };
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, woz));

        return woz;
    }


    //  A disk image: queued, booted and stored; a file that isn't a disk
    //  image has no report; and a path queued twice while it waits is booted
    //  once.
    TEST_METHOD (AQueuedImage_IsBooted_AndItsThumbnailStored)
    {
        BootWorkerRig                            rig;
        std::wstring                             image     = TextEncoding::NarrowToWide (BootWorkerRig::GetPath ("0001.dsk"));
        std::wstring                             other     = TextEncoding::NarrowToWide (BootWorkerRig::GetPath ("notes.txt"));
        std::vector<Byte>                        png;
        ThumbnailRecord                          record;
        bool                                     isUserSet = false;
        std::mutex                               lock;
        std::vector<ExplorerBootWorker::Result>  results;
        std::vector<size_t>                      counts;



        rig.AddImage ("0001.dsk",  BootWorkerRig::MakeBootDisk());
        rig.AddImage ("notes.txt", { 'n', 'o', 't', 'e', 's' });

        {
            ExplorerBootWorker  worker (rig.store, BootWorkerRig::BuildFromFixtures);
            Gate                gate;

            worker.SetLimits     (BootWorkerRig::MakeLimits());
            worker.SetManifestIo (&rig.io);
            worker.SetBusy       ([&gate]() { return gate.WaitThenReportFree(); });
            worker.SetOnCount    ([&lock, &counts, &worker]() { std::lock_guard  guard (lock); counts.push_back (worker.GetPending()); });
            worker.SetDone       ([&lock, &results] (const ExplorerBootWorker::Result & result)
            {
                std::lock_guard  guard (lock);

                results.push_back (result);
            });

            worker.Queue (image, "Apple //e enhanced", "Modem");
            worker.Queue (image, "Apple //e enhanced");
            worker.Queue (other, "");

            Assert::AreEqual ((size_t) 2, worker.GetPending(), L"A path waiting isn't queued twice");

            gate.Open();
            worker.WaitUntilIdle();
        }

        Assert::AreEqual ((size_t) 2, results.size());
        Assert::IsTrue   (!counts.empty() && counts.front() == 1 && counts.back() == 0, L"The count is reported as images are queued, and 0 once both are done");
        Assert::IsTrue   (results[0].hasReport && results[0].verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (results[0].reason).c_str());
        Assert::AreEqual (std::string ("Apple2eEnhanced"), results[0].machine);
        Assert::AreEqual (std::string ("Modem"), results[0].source);
        Assert::AreEqual (std::string ("0001.dsk booted on the enhanced Apple //e. No standard file system."), ExplorerBootWorker::Describe (results[0]));
        Assert::AreEqual (std::string ("notes.txt couldn't be read as a disk image, so it wasn't booted."), ExplorerBootWorker::Describe (results[1]));
        Assert::IsFalse  (results[1].hasReport, L"A file that isn't a disk image");

        AssertSucceeded (rig.store.Find (image, png, record, isUserSet));
        Assert::IsFalse  (png.empty(), L"The thumbnail is stored");
        Assert::AreEqual (std::string ("booted"), record.verdict);
    }


    //  A disk with no boot code has a result and no picture. One whose boot
    //  code prints a message has both, as does a program that crashes with a
    //  BRK at $801, the same address as an empty boot sector.
    TEST_METHOD (ADiskWithNoBootCode_HasNoThumbnail)
    {
        struct Case
        {
            const char         * file;
            std::vector<Byte>    program;
            const char         * verdict;
            const char         * reason;
            bool                 hasPicture;
        };

        const Case  cases[] =
        {
            { "empty.dsk", {}, "not-bootable", BootProbe::kpszNoBootSector, false },
            {
                "message.dsk",
                {
                    0x01,                    //  one sector to load
                    0x20, 0x58, 0xFC,        //  $801  JSR HOME
                    0xA2, 0x00,              //  $804  LDX #0
                    0xBD, 0x18, 0x08,        //  $806  LDA $0818,X
                    0xF0, 0x07,              //  $809  BEQ $812
                    0x9D, 0x00, 0x04,        //  $80B  STA $0400,X
                    0xE8,                    //  $80E  INX
                    0x4C, 0x06, 0x08,        //  $80F  JMP $0806
                    0xAD, 0xE8, 0xC0,        //  $812  LDA MOTOROFF
                    0x4C, 0x15, 0x08,        //  $815  JMP $0815
                    0xD4, 0xC8, 0xC9, 0xD3, 0xA0, 0xC9, 0xD3, 0xA0, 0xC1, 0xA0,                          //  "THIS IS A "
                    0xD0, 0xCC, 0xC1, 0xD9, 0xC5, 0xD2, 0xA0, 0xC4, 0xC9, 0xD3, 0xCB, 0x00,              //  "PLAYER DISK"
                },
                "not-bootable", "The disk is a data disk. Its boot code prompts for another disk.", true
            },
            {
                "crash.dsk",
                {
                    0x01,                    //  one sector to load
                    0xAD, 0xE8, 0xC0,        //  $801  LDA MOTOROFF
                    0xA9, 0x00,              //  $804  LDA #0
                    0x8D, 0x01, 0x08,        //  $806  STA $0801
                    0x4C, 0x01, 0x08,        //  $809  JMP $0801
                },
                "did-not-boot", "The machine stopped at the monitor prompt, usually indicating an error or crash.", true
            },
        };



        for (const Case & each : cases)
        {
            BootWorkerRig               rig;
            std::vector<Byte>           disk (NibbleFormat::kImageByteSize, 0);
            std::vector<Byte>           png;
            ThumbnailRecord             record;
            ExplorerBootWorker::Result  result;
            bool                        isUserSet = false;
            std::wstring                label     = TextEncoding::NarrowToWide (each.file);



            std::copy (each.program.begin(), each.program.end(), disk.begin());
            rig.AddImage (each.file, disk);

            result = rig.Check (each.file);

            AssertSucceeded (rig.store.Find (TextEncoding::NarrowToWide (BootWorkerRig::GetPath (each.file)), png, record, isUserSet));
            Assert::AreEqual (std::string (each.reason),  record.reason,  label.c_str());
            Assert::AreEqual (std::string (each.verdict), record.verdict, label.c_str());
            Assert::AreEqual (each.hasPicture, !png.empty(), label.c_str());
            Assert::IsTrue   (result.hasReport, label.c_str());
        }
    }


    //  A disk with no boot code and a saved game has the save's picture.
    TEST_METHOD (ASaveDiskWithNoBootCode_HasTheSaveForItsThumbnail)
    {
        BootWorkerRig      rig;
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  save;
        std::vector<Byte>  png;
        FilePayload        payload;
        ThumbnailRecord    record;
        bool               isUserSet = false;



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = WizardryScenarioBuilder::MakeScenario();
        payload.type  = PascalVolume::kKindData;
        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse ("SCENARIO.DATA"), payload, save));

        rig.AddImage ("save.dsk", save);
        rig.Check    ("save.dsk");

        AssertSucceeded (rig.store.Find (TextEncoding::NarrowToWide (BootWorkerRig::GetPath ("save.dsk")), png, record, isUserSet));
        Assert::AreEqual (std::string (BootProbe::kpszNoBootSector), record.reason);
        Assert::IsTrue   (record.isSavedGame);
        Assert::IsFalse  (png.empty());
    }


    TEST_METHOD (ADamagedDisk_ThatBoots_IsBad_AndItsRepairedCopyIsOk)
    {
        BootWorkerRig               rig;
        std::string                 path     = BootWorkerRig::GetPath ("0001.dsk");
        ExplorerBootWorker::Result  result;
        FullSendRow                 row;
        RepairPlan                  plan;
        DiskAnalysis                analysis;
        std::wstring                reason;
        std::string                 written;
        std::string                 line;



        rig.AddImage    ("0001.dsk", MakeDamagedDisk());
        rig.AddManifest ("0001.dsk", FullSendManifest::kStatusSent);

        result = rig.Check ("0001.dsk");
        line   = ExplorerBootWorker::Describe (result);
        row    = rig.ReadRow();

        Assert::IsTrue   (result.hasReport && result.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (result.reason).c_str());
        Assert::AreEqual (std::string (FullSendManifest::kCheckBad), result.fsCheck, TextEncoding::NarrowToWide (line).c_str());
        Assert::IsTrue   (result.isComplete, L"An image that boots isn't a failed capture, even with a bad file system");
        Assert::IsTrue   (line.find (" File system: Bad, ") != std::string::npos, TextEncoding::NarrowToWide (line).c_str());
        Assert::AreEqual (std::string (FullSendManifest::kCheckBad), row.fsCheck, L"The verdict is in the manifest");
        Assert::AreEqual (std::wstring (L"Sent, boots, file system bad"), FullSendPanel::DescribeStatus (row));
        Assert::IsTrue   (FullSendDialog::IsRepairOffered (row));

        //  The row's Repair disk image, as the inspector's repair writes it.
        AssertSucceeded (RepairCopy::PlanFile (rig.io, path, {}, plan, reason));
        Assert::IsTrue  (plan.canRepair, plan.reason.c_str());

        AssertSucceeded (RepairCopy::Write (rig.io, path, "", plan, written, reason));
        AssertSucceeded (RepairCopy::AnalyzeFile (rig.io, written, analysis, reason));
        Assert::IsTrue  (analysis.verdict == FileSystemVerdict::Ok, FileSystemCheck::FormatVerdict (analysis.verdict).c_str());
    }


    //  A CP/M data disk has nothing to boot, so no machine is built, and its
    //  result is stored with no thumbnail.
    TEST_METHOD (ACpmDataDisk_IsNotBootable_WithNoMachineBuilt)
    {
        BootWorkerRig               rig;
        int                         builds    = 0;
        ExplorerBootWorker          worker    (rig.store, [&builds] (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
        {
            builds++;

            return BootWorkerRig::BuildFromFixtures (machineId, outBuilt, outError);
        });
        std::wstring                path      = TextEncoding::NarrowToWide (BootWorkerRig::GetPath ("0001.dsk"));
        std::vector<Byte>           blank;
        std::vector<Byte>           disk;
        std::vector<Byte>           png;
        FilePayload                 payload;
        ThumbnailRecord             record;
        ExplorerBootWorker::Result  result;
        bool                        isUserSet = false;



        CpmVolume::WriteBlank (blank);
        payload.bytes.assign (128, 'A');
        AssertSucceeded (CpmVolume (blank).Write (FilePath::Parse ("NOTES.TXT"), payload, disk));

        rig.AddImage         ("0001.dsk", disk);
        rig.AddManifest      ("0001.dsk", FullSendManifest::kStatusSent);
        worker.SetLimits     (BootWorkerRig::MakeLimits());
        worker.SetManifestIo (&rig.io);

        result = worker.Check (path, "Apple //c (ROM 0)");

        Assert::AreEqual (0, builds, L"No machine is built");
        Assert::IsTrue   (result.hasReport);
        Assert::IsTrue   (result.verdict == BootVerdict::NotBootable);
        Assert::IsTrue   (result.isComplete, L"No failure sound");
        Assert::AreEqual (std::string (BootProbe::GetVerdictName (BootVerdict::NotBootable)), rig.ReadRow().boot);

        AssertSucceeded  (rig.store.Find (path, png, record, isUserSet));
        Assert::IsTrue   (png.empty());
        Assert::AreEqual (std::string (BootProbe::GetVerdictName (BootVerdict::NotBootable)), record.verdict);
        Assert::AreEqual (std::string ("The disk is a CP/M data disk, with no system on tracks 0 to 2."), record.reason);
    }

    //  The same damage on a raw capture, as a copy-protected disk's odd DOS
    //  bookkeeping is: the capture has no verdict of damage, and is
    //  complete.
    TEST_METHOD (ARawCapture_WithOddBookkeeping_HasNoVerdictOfDamage)
    {
        BootWorkerRig               rig;
        ExplorerBootWorker::Result  result;
        FullSendRow                 row;



        rig.AddImage    ("0001.dsk", MakeDamagedDisk());
        rig.AddManifest ("0001.dsk", FullSendManifest::kStatusRawCapture);

        result = rig.Check ("0001.dsk");
        row    = rig.ReadRow();

        Assert::IsTrue   (result.hasReport, L"The image was booted");
        Assert::AreEqual (std::string (FullSendManifest::kCheckNone), result.fsCheck);
        Assert::AreEqual (std::string (FullSendManifest::kCheckNone), row.fsCheck, L"The manifest has no verdict of damage");
        Assert::IsTrue   (result.isComplete, L"No failure sound");
        Assert::IsFalse  (FullSendDialog::IsRepairOffered (row));
    }


    TEST_METHOD (ACopyProtectedDisk_ThatBoots_HasNoStandardFileSystem_AndIsComplete)
    {
        BootWorkerRig               rig;
        ExplorerBootWorker::Result  result;
        FullSendRow                 row;
        std::string                 line;



        rig.AddImage    ("0001.woz", MakeProtectedDisk());
        rig.AddManifest ("0001.woz", FullSendManifest::kStatusRawCapture);

        result = rig.Check ("0001.woz");
        line   = ExplorerBootWorker::Describe (result);
        row    = rig.ReadRow();

        Assert::IsTrue   (result.hasReport && result.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (line).c_str());
        Assert::AreEqual (std::string (FullSendManifest::kCheckNone), result.fsCheck, TextEncoding::NarrowToWide (line).c_str());
        Assert::IsTrue   (result.isComplete, L"No standard file system isn't a failure, so success sounds");
        Assert::IsTrue   (line.ends_with (" No standard file system."), TextEncoding::NarrowToWide (line).c_str());
        Assert::AreEqual (std::string (FullSendManifest::kCheckNone), row.fsCheck);
        Assert::AreEqual (std::wstring (L"Raw capture, boots"), FullSendPanel::DescribeStatus (row), L"The missing file system isn't in the status");
        Assert::IsFalse  (FullSendDialog::IsRepairOffered (row));
    }
};
