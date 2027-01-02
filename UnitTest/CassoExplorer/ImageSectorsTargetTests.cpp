#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/ImageSectorsTarget.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSectorsTargetTests
//
//  The images are in a FakeDiskFileIo, and the time is fixed. The disk has no
//  file system, like the disks of some games.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ImageSectorsTargetTests)
{
public:

    static constexpr const char  * kImage       = "C:\\Disks\\Player.dsk";
    static constexpr const char  * kBackup      = "C:\\Disks\\Player backup 2026-03-07 090502.dsk";
    static constexpr size_t        kSectorBytes = 256;
    static constexpr size_t        kEditedAt    = 0x3512;


    //  March 7, 2026, 9:05:02 AM.
    static std::chrono::local_seconds GetNow()
    {
        return std::chrono::local_days (std::chrono::year (2026) / 3 / 7) + std::chrono::hours (9) + std::chrono::minutes (5) + std::chrono::seconds (2);
    }


    //  Puts a disk in `io` and returns its sectors.
    static std::vector<Byte> SeedDisk (FakeDiskFileIo & io)
    {
        std::vector<Byte>  sectors (NibbleFormat::kImageByteSize);

        for (size_t i = 0; i < sectors.size(); i++)
        {
            sectors[i] = (Byte) ((i / kSectorBytes) * 3 + i);
        }

        io.files[kImage]  = sectors;
        io.stamps[kImage] = FileStamp { sectors.size(), 100 };

        return sectors;
    }


    static std::vector<Byte> MakeEdited (const std::vector<Byte> & sectors, size_t at)
    {
        std::vector<Byte>  edited = sectors;

        edited[at] = (Byte) ~edited[at];

        return edited;
    }


    //  Every thirteenth sector of 560 is in every track and at each of the 16
    //  places in one, and includes the disk's first and last sectors.
    TEST_METHOD (AChangeInAnyTrackIsADifferentFile)
    {
        constexpr size_t    kStep      = 13 * kSectorBytes;
        FakeDiskFileIo      io;
        DiskOperations      operations (io);
        ImageSectorsTarget  target     (operations, kImage, GetNow);
        std::vector<Byte>   sectors    = SeedDisk (io);

        Assert::IsTrue (target.IsSameFile (sectors));

        for (size_t at = 0; at < sectors.size(); at += kStep)
        {
            size_t  changedAt = at + (at / kSectorBytes) % kSectorBytes;

            io.files[kImage][changedAt] ^= 1;
            Assert::IsFalse (target.IsSameFile (sectors), std::format (L"byte {:#x}", changedAt).c_str());
            io.files[kImage][changedAt] ^= 1;
        }

        Assert::IsTrue   (target.IsSameFile (sectors));
        Assert::AreEqual (0, io.writeCount);
    }


    TEST_METHOD (ABufferOfAnotherSizeIsADifferentFile)
    {
        FakeDiskFileIo      io;
        DiskOperations      operations (io);
        ImageSectorsTarget  target     (operations, kImage, GetNow);
        std::vector<Byte>   sectors    = SeedDisk (io);

        Assert::IsFalse (target.IsSameFile (std::span<const Byte> (sectors).first (sectors.size() - kSectorBytes)));
        Assert::IsFalse (target.IsSameFile (std::span<const Byte>()));
    }


    TEST_METHOD (AnImageThatCannotBeReadIsADifferentFile)
    {
        FakeDiskFileIo      io;
        DiskOperations      operations (io);
        ImageSectorsTarget  target     (operations, kImage, GetNow);

        Assert::IsFalse (target.IsSameFile (std::span<const Byte>()));
    }


    TEST_METHOD (TheBackupIsSavedBeforeTheFirstWrite)
    {
        FakeDiskFileIo               io;
        DiskOperations               operations (io);
        ImageSectorsTarget           target     (operations, kImage, GetNow);
        std::vector<Byte>            sectors    = SeedDisk (io);
        std::vector<Byte>            edited     = MakeEdited (sectors, kEditedAt);
        IRosterWriteTarget::Outcome  outcome    = target.Write (edited);

        Assert::IsTrue   (outcome.succeeded, outcome.message.c_str());
        Assert::IsTrue   (io.files[kImage]  == edited);
        Assert::IsTrue   (io.files[kBackup] == sectors);
        Assert::AreEqual (std::string (kBackup), io.writtenPaths.front());
        Assert::IsTrue   (io.HasNoTemporaryFiles());
    }


    TEST_METHOD (TheBackupIsSavedOnce)
    {
        FakeDiskFileIo      io;
        DiskOperations      operations (io);
        int                 timesRead  = 0;
        ImageSectorsTarget  target     (operations, kImage, [&timesRead] () { return GetNow() + std::chrono::seconds (timesRead++); });
        std::vector<Byte>   sectors    = SeedDisk (io);
        std::vector<Byte>   edited     = MakeEdited (sectors, kEditedAt);
        std::vector<Byte>   again      = MakeEdited (edited, kEditedAt + kSectorBytes);

        Assert::IsTrue (target.Write (edited).succeeded);
        Assert::IsTrue (target.Write (again).succeeded);

        Assert::IsTrue   (io.files[kImage]  == again);
        Assert::IsTrue   (io.files[kBackup] == sectors, L"the backup is the disk from before the first write");
        Assert::AreEqual ((size_t) 2, io.files.size());
        Assert::AreEqual (1, timesRead);
    }


    TEST_METHOD (NothingIsWrittenAfterAFailedBackup)
    {
        FakeDiskFileIo               io;
        DiskOperations               operations (io);
        ImageSectorsTarget           target     (operations, kImage, GetNow);
        std::vector<Byte>            sectors    = SeedDisk (io);
        std::vector<Byte>            edited     = MakeEdited (sectors, kEditedAt);
        IRosterWriteTarget::Outcome  outcome;

        io.failNextWrite  = true;
        io.nextWriteError = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);

        outcome = target.Write (edited);

        Assert::IsFalse  (outcome.succeeded);
        Assert::IsTrue   (outcome.message.find (L"backup copy") != std::wstring::npos);
        Assert::IsTrue   (outcome.message.find (L"0x80070070") != std::wstring::npos);
        Assert::AreEqual (1, io.writeCount);
        Assert::AreEqual (0, io.replaceCount);
        Assert::IsTrue   (io.files[kImage] == sectors);

        //  The next write saves the backup that failed.
        Assert::IsTrue (target.Write (edited).succeeded);
        Assert::IsTrue (io.files[kBackup] == sectors);
        Assert::IsTrue (io.files[kImage]  == edited);
    }


    TEST_METHOD (AFailedWriteReportsTheReasonAndLeavesTheImage)
    {
        FakeDiskFileIo               io;
        DiskOperations               operations (io);
        ImageSectorsTarget           target     (operations, kImage, GetNow);
        std::vector<Byte>            sectors    = SeedDisk (io);
        std::vector<Byte>            edited     = MakeEdited (sectors, kEditedAt);
        IRosterWriteTarget::Outcome  outcome;

        io.failNextReplace  = true;
        io.nextReplaceError = HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);

        outcome = target.Write (edited);

        Assert::IsFalse (outcome.succeeded);
        Assert::IsTrue  (outcome.message.find (L"is write-protected") != std::wstring::npos);
        Assert::IsTrue  (io.files[kImage] == sectors);
        Assert::IsTrue  (io.HasNoTemporaryFiles());
    }
};
