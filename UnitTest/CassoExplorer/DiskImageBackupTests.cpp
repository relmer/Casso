#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoExplorer/Model/DiskImageBackup.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageBackupTests
//
//  The images are in a FakeDiskFileIo, and the time is fixed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskImageBackupTests)
{
public:

    static constexpr const char  * kImage  = "C:\\Disks\\Player.DSK";
    static constexpr const char  * kBackup = "C:\\Disks\\Player backup 2026-03-07 090502.DSK";


    //  March 7, 2026, 9:05:02 AM.
    static std::chrono::local_seconds GetNow()
    {
        return std::chrono::local_days (std::chrono::year (2026) / 3 / 7) + std::chrono::hours (9) + std::chrono::minutes (5) + std::chrono::seconds (2);
    }


    TEST_METHOD (TheFileNameHasTheDateTheTimeAndTheExtension)
    {
        Assert::AreEqual (std::string (kBackup), DiskImageBackup::GetPath (kImage, GetNow()));
        Assert::AreEqual (std::string ("C:\\Disks\\Side 1.5 backup 2026-03-07 090502.woz"), DiskImageBackup::GetPath ("C:\\Disks\\Side 1.5.woz", GetNow()));
        Assert::AreEqual (std::string ("C:\\Disks\\Player backup 2026-03-07 090502"),       DiskImageBackup::GetPath ("C:\\Disks\\Player", GetNow()));
    }


    TEST_METHOD (TheBytesAreCopiedAndTheImageDoesNotChange)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  bytes = { 1, 2, 0x0A, 0xFF };

        io.files[kImage] = bytes;
        AssertSucceeded (DiskImageBackup::Save (io, kImage, GetNow()));

        Assert::AreEqual ((size_t) 2, io.files.size());
        Assert::IsTrue   (io.files[kBackup] == bytes);
        Assert::IsTrue   (io.files[kImage]  == bytes);
    }


    TEST_METHOD (AFailedReadWritesNothing)
    {
        FakeDiskFileIo  io;
        HRESULT         hr = S_OK;

        io.files[kImage] = { 1, 2, 3 };
        io.failNextRead  = true;

        hr = DiskImageBackup::Save (io, kImage, GetNow());

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION), hr);
        Assert::AreEqual (0, io.writeCount);
    }


    TEST_METHOD (AFailedWriteReturnsItsError)
    {
        FakeDiskFileIo  io;
        HRESULT         hr = S_OK;

        io.files[kImage]  = { 1, 2, 3 };
        io.failNextWrite  = true;
        io.nextWriteError = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);

        hr = DiskImageBackup::Save (io, kImage, GetNow());

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_DISK_FULL), hr);
        Assert::AreEqual (1, io.writeCount);
    }
};
