#include "Pch.h"

#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "CassoExplorer/Model/DiskImageBackup.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/ImageSectorsTarget.h"
#include "Core/TextEncoding.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaWriteTests
//
//  Writes to real disks through ImageSectorsTarget, on copies in the temp
//  directory. The size of a WOZ file isn't checked, since each save writes the
//  CASS chunk again for the changed tracks. The OnDemand_ prefix excludes a test from every run
//  whose filter doesn't contain OnDemand. As in GameDataTests, a test with
//  that prefix logs SKIPPED when its disk isn't in the test disks folder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaWriteTests)
{
public:

    static constexpr size_t  kSectorBytes  = 256;
    static constexpr size_t  kTrackSectors = 16;
    static constexpr size_t  kTrack        = 3;
    static constexpr size_t  kSector       = 5;
    static constexpr size_t  kByte         = 0x1C;
    static constexpr size_t  kEditedAt     = (kTrack * kTrackSectors + kSector) * kSectorBytes + kByte;


    TEST_METHOD_INITIALIZE (Initialize)
    {
        std::error_code  ec;

        m_folder = std::filesystem::temp_directory_path() / std::format (L"casso-ultima-write-{}-{}", GetCurrentProcessId(), GetTickCount64());
        std::filesystem::create_directories (m_folder, ec);
        Assert::IsFalse ((bool) ec);
    }


    TEST_METHOD_CLEANUP (Cleanup)
    {
        std::error_code  ec;

        std::filesystem::remove_all (m_folder, ec);
    }


    static std::chrono::local_seconds GetNow()
    {
        return std::chrono::local_days (std::chrono::year (2026) / 3 / 7);
    }


    //  The disk's bytes, or empty with SKIPPED in the log.
    static std::vector<Byte> FindDisk (const char * diskName)
    {
        std::vector<Byte>  disk = GuestSession::FindTestDisk (diskName);



        if (disk.empty())
        {
            Logger::WriteMessage (std::format ("SKIPPED: {} is not in the test disks folder\n", diskName).c_str());
        }

        return disk;
    }


    //  Complements one byte in the sectors of a copy of the disk. Returns the
    //  image file after the write.
    std::vector<Byte> AssertOnlyOneByteChanges (const std::vector<Byte> & disk, const char * diskName)
    {
        Win32DiskFileIo              io;
        DiskOperations               operations (io);
        std::string                  image      = TextEncoding::WideToNarrow ((m_folder / diskName).wstring());
        ImageSectorsTarget           target     (operations, image, GetNow);
        IRosterWriteTarget::Outcome  outcome;
        std::vector<Byte>            before;
        std::vector<Byte>            edited;
        std::vector<Byte>            after;
        std::vector<Byte>            written;
        std::vector<Byte>            backup;

        AssertSucceeded (io.WriteAllBytes (image, disk));
        AssertSucceeded (operations.ReadRawSectors (image, before).hr);
        Assert::IsTrue  (kEditedAt < before.size());

        edited            = before;
        edited[kEditedAt] = (Byte) ~edited[kEditedAt];

        Assert::IsTrue (target.IsSameFile (before));

        outcome = target.Write (edited);
        Assert::IsTrue (outcome.succeeded, outcome.message.c_str());

        AssertSucceeded  (operations.ReadRawSectors (image, after).hr);
        Assert::AreEqual (before.size(), after.size());
        Assert::IsTrue   (after == edited, L"every other byte of the sectors is as it was");
        Assert::IsFalse  (target.IsSameFile (before));

        AssertSucceeded (io.ReadAllBytes (DiskImageBackup::GetPath (image, GetNow()), backup));
        Assert::IsTrue  (backup == disk);

        AssertSucceeded (io.ReadAllBytes (image, written));

        return written;
    }


    //  The owner's Ultima III player disk. The characters in the party are on
    //  track 3, from sector 5.
    TEST_METHOD (OnDemand_UltimaIII_AWriteChangesOnlyItsByte)
    {
        constexpr const char  * kDiskName = "ultima3-player-owner.woz";
        std::vector<Byte>       disk      = FindDisk (kDiskName);



        if (!disk.empty())
        {
            AssertOnlyOneByteChanges (disk, kDiskName);
        }
    }


    //  No Ultima disk in the folder is a sector-order image, so this one is
    //  the owner's Wizardry I disk.
    TEST_METHOD (OnDemand_ASectorOrderImageStaysTheSameSize)
    {
        constexpr const char  * kDiskName = "wizardry-played.dsk";
        std::vector<Byte>       disk      = FindDisk (kDiskName);
        std::vector<Byte>       written;



        if (!disk.empty())
        {
            written = AssertOnlyOneByteChanges (disk, kDiskName);
            Assert::AreEqual (disk.size(), written.size());
        }
    }


private:
    std::filesystem::path  m_folder;
};
