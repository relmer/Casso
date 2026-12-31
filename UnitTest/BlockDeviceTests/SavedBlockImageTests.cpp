#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/SavedImage.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedBlockImageTests
//
//  A block image saved whole in a machine state and put back: on its file when
//  the file has the disk's contents, and in memory when the file changed, is
//  gone, or can't be written.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedBlockImageTests)
{
public:

    static constexpr uint32_t      kBlocks    = 2000;
    static constexpr uint32_t      kMaxBlocks = 65535;
    static constexpr size_t        kBlock     = BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kPath      = "C:\\Disks\\Work.hdv";


    struct State
    {
        SavedImage         image;
        std::vector<Byte>  device;
    };


    TEST_METHOD (AnUntouchedFileIsUsedWithoutAWrite)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        HRESULT           hr    = S_OK;



        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        AssertSucceeded (media.Flush(), L"Flush");
        state = Save (media);

        Assert::IsFalse (state.image.hasUnflushedWrites);

        Restore (media, state);
        io.writeCount = 0;

        hr = media.ReturnSavedToFile (io, {}, state.image.hasUnflushedWrites);
        AssertSucceeded (hr, L"ReturnSavedToFile");

        Assert::IsFalse  (media.IsInMemoryCopy());
        Assert::AreEqual (0, io.writeCount);
        Assert::AreEqual<int> (0xAA, Read (media, 5));

        Write (media, 6, 0xBB);
        AssertSucceeded (media.Flush(), L"Flush");
        Assert::AreEqual<int> (0xBB, io.files[kPath][6 * kBlock], L"later writes go to the file");

        AssertSucceeded (Load (media, state.device), L"the same state loads again");
        Assert::AreEqual<int> (0xAA, Read (media, 5));
        Assert::AreEqual<int> (0,    Read (media, 6), L"and a block written after it has its content from before");
    }


    TEST_METHOD (UnflushedWritesGoToAnUntouchedFile)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        HRESULT           hr    = S_OK;



        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        AssertSucceeded (media.Flush(), L"Flush");
        Write   (media, 6, 0xBB);
        state = Save (media);

        Assert::IsTrue (state.image.hasUnflushedWrites);

        Restore (media, state);
        Assert::AreEqual<int> (0, io.files[kPath][6 * kBlock], L"the restore wrote nothing");
        io.writeCount = 0;

        hr = media.ReturnSavedToFile (io, {}, state.image.hasUnflushedWrites);
        AssertSucceeded (hr, L"ReturnSavedToFile");

        Assert::AreEqual<int> (0xAA, io.files[kPath][5 * kBlock]);
        Assert::AreEqual<int> (0xBB, io.files[kPath][6 * kBlock]);
        Assert::AreEqual (1, io.writeCount, L"only the block that wasn't in the file was written");
    }


    //  As when Casso flushes a disk after the exit saved the state.
    TEST_METHOD (AFileWithANewTimeAndTheDisksContentsIsUsed)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        HRESULT           hr    = S_OK;



        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 6, 0xBB);
        state = Save (media);
        AssertSucceeded (media.Flush(), L"Flush");
        io.stamps[kPath].modifiedUnix = 50;

        Restore (media, state);
        io.writeCount = 0;

        hr = media.ReturnSavedToFile (io, {}, state.image.hasUnflushedWrites);
        AssertSucceeded (hr, L"ReturnSavedToFile");

        Assert::IsFalse  (media.IsInMemoryCopy());
        Assert::AreEqual (0, io.writeCount);
    }


    TEST_METHOD (AChangedFileIsNotWritten)
    {
        FakeDiskFileIo     io;
        BlockDeviceMedia   media;
        State              state;
        std::vector<Byte>  changed;
        std::string        newPath;
        HRESULT            hr      = S_OK;



        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        state = Save (media);
        Restore (media, state);

        io.files[kPath][9 * kBlock]   = 0xCC;
        io.stamps[kPath].modifiedUnix = 50;
        changed                       = io.files[kPath];

        hr = media.ReturnSavedToFile (io, {}, state.image.hasUnflushedWrites);
        Assert::AreEqual (STG_E_NOTCURRENT, hr);

        Assert::IsTrue (media.IsInMemoryCopy());
        Assert::IsTrue (io.files[kPath] == changed, L"the other program's file is as it was");
        Assert::AreEqual<int> (0xAA, Read (media, 5));
        Assert::AreEqual<int> (0,    Read (media, 9), L"the drive has the state's disk");

        hr = media.SaveBesideFile (io, newPath);
        AssertSucceeded (hr, L"SaveBesideFile");

        Assert::IsTrue   (newPath.starts_with ("C:\\Disks\\Work.") && newPath.ends_with ("-01.hdv"), TextEncoding::Utf8ToWide (newPath).c_str());
        Assert::AreEqual (newPath, media.GetPath());
        Assert::AreEqual<int> (0xAA, io.files[newPath][5 * kBlock]);
        Assert::IsTrue   (io.files[kPath] == changed);
        AssertSucceeded  (Load (media, state.device), L"a state with the earlier path loads");
    }


    TEST_METHOD (WithItsFileGoneTheDiskIsInMemory)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        HRESULT           hr    = S_OK;



        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        state = Save (media);
        Restore (media, state);

        io.files.erase (kPath);
        io.stamps.erase (kPath);

        hr = media.ReturnSavedToFile (io, {}, state.image.hasUnflushedWrites);
        Assert::IsTrue (FAILED (hr) && hr != STG_E_NOTCURRENT);

        Assert::IsTrue (media.IsInMemoryCopy());
        Assert::IsTrue (io.files.empty(), L"no file is made");
        Assert::AreEqual<int> (0xAA, Read (media, 5));

        state = Save (media);
        Assert::IsTrue (state.image.hasUnflushedWrites, L"the state has the only copy");
    }


    TEST_METHOD (AReadOnlyFileIsUsedWriteProtected)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        WriteProtectInfo  readOnly;
        HRESULT           hr       = S_OK;



        readOnly.readOnlyFile = true;

        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        AssertSucceeded (media.Flush(), L"Flush");
        state = Save (media);
        Restore (media, state);

        hr = media.ReturnSavedToFile (io, readOnly, state.image.hasUnflushedWrites);
        AssertSucceeded (hr, L"ReturnSavedToFile");
        Assert::IsTrue (media.IsWriteProtected());
        Assert::IsFalse (media.IsInMemoryCopy());
    }


    TEST_METHOD (UnflushedWritesForAReadOnlyFileStayInMemory)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;
        WriteProtectInfo  readOnly;
        HRESULT           hr       = S_OK;



        readOnly.readOnlyFile = true;

        AddFile (io, kPath);
        Attach  (io, media);
        Write   (media, 5, 0xAA);
        state = Save (media);
        Restore (media, state);

        hr = media.ReturnSavedToFile (io, readOnly, state.image.hasUnflushedWrites);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), hr);
        Assert::IsTrue   (media.IsInMemoryCopy());
        Assert::AreEqual<int> (0xAA, Read (media, 5));
        Assert::AreEqual<int> (0,    io.files[kPath][5 * kBlock]);
    }


    //  The disk set aside and the state's disk have the same path.
    TEST_METHOD (AFailedLoadPutsTheDiskBackOnItsFile)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;



        AddFile (io, kPath);
        Attach  (io, media);
        state = Save (media);

        Write   (media, 7, 0x77);
        media.BeginRestore();
        Assert::IsFalse (media.IsAttached());

        Mount (media, state);
        Assert::AreEqual<int> (0, Read (media, 7));

        media.UndoRestore();

        Assert::AreEqual<int> (0x77, Read (media, 7));
        Assert::IsFalse  (media.IsInMemoryCopy());
        Assert::IsTrue   (media.HasPendingWrites());
        Assert::IsTrue   (BlockDeviceMedia::IsPathAttached (io, kPath));
        AssertSucceeded  (media.Flush(), L"Flush");
        Assert::AreEqual<int> (0x77, io.files[kPath][7 * kBlock]);

        AssertSucceeded  (media.Detach(), L"Detach");
        Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (io, kPath), L"and the path is released once");
    }


    //  The disk before the load is flushed by the caller, so a write that
    //  couldn't be flushed is dropped with it.
    TEST_METHOD (AfterALoadTheEarlierDiskIsReleasedWithoutAWrite)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;



        AddFile (io, kPath);
        Attach  (io, media);
        state = Save (media);
        Write   (media, 7, 0x77);

        media.BeginRestore();
        Mount (media, state);
        media.CommitRestore();

        Assert::AreEqual<int> (0, io.files[kPath][7 * kBlock]);
        Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (io, kPath));
    }


    TEST_METHOD (AnImageIsPackedOnce)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             first;
        State             second;
        State             third;



        AddFile (io, kPath);
        Attach  (io, media);
        first = Save (media);

        Write (media, 5, 0xAA);
        second = Save (media);
        Assert::IsTrue (first.image.image == second.image.image, L"a write doesn't change the image as attached");

        Restore (media, second);
        AssertSucceeded (media.ReturnSavedToFile (io, {}, true), L"ReturnSavedToFile");

        third = Save (media);
        Assert::IsTrue (second.image.image == third.image.image, L"nor does a load");
    }


    //  With the file changed by another program since the last save, the image
    //  and the identity in the state are of the same blocks.
    TEST_METHOD (AStateSavedAfterTheFileChangedLoads)
    {
        FakeDiskFileIo    io;
        BlockDeviceMedia  media;
        State             state;



        AddFile (io, kPath);
        Attach  (io, media);
        state = Save (media);
        Restore (media, state);
        AssertSucceeded (media.ReturnSavedToFile (io, {}, false), L"ReturnSavedToFile");

        io.files[kPath][1900 * kBlock] = 0xCC;
        io.stamps[kPath].modifiedUnix  = 50;

        state = Save (media);
        Assert::IsTrue (state.image.hasUnflushedWrites, L"the file doesn't have the disk's contents");

        Restore (media, state);
    }


    TEST_METHOD (ALockedImageIsWriteProtected)
    {
        constexpr uint32_t  kLocked = 0x80000000;
        FakeDiskFileIo      io;
        BlockDeviceMedia    media;
        State               state;
        TwoImgHeader        header;
        std::vector<Byte>   blocks (kBlocks * kBlock, 0);



        header.format     = 1;
        header.flags      = kLocked;
        header.blockCount = kBlocks;
        TwoImgContainer::Build (header, blocks, io.files[kPath]);
        io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };

        Attach (io, media);
        state = Save (media);
        Assert::IsTrue (state.image.isLocked);

        Restore (media, state);
        Assert::IsTrue (media.IsWriteProtected(), L"in memory");

        AssertSucceeded (media.ReturnSavedToFile (io, {}, false), L"ReturnSavedToFile");
        Assert::IsTrue (media.IsWriteProtected(), L"and on its file");
    }


    //  The image an attach replaced goes back to its file when the machine goes
    //  live in the past, unless another program changed the file.
    TEST_METHOD (AReplacedImageDoesNotOverwriteAChangedFile)
    {
        constexpr const char  * kOther  = "C:\\Disks\\Other.hdv";
        FakeDiskFileIo          io;
        BlockDeviceMedia        media;
        std::wstring            error;
        std::vector<Byte>       changed;
        HRESULT                 hr      = S_OK;



        AddFile (io, kPath);
        AddFile (io, kOther);
        Attach  (io, media);
        Write   (media, 5, 0xAA);

        AssertSucceeded (media.Retain (1), L"Retain");
        AssertSucceeded (media.Attach (io, kOther, kMaxBlocks, {}, error), L"Attach");
        AssertSucceeded (media.CommitRetain(), L"CommitRetain");

        io.files[kPath][9 * kBlock]   = 0xCC;
        io.stamps[kPath].modifiedUnix = 50;
        changed                       = io.files[kPath];

        AssertSucceeded (media.SeatRetained (kPath), L"SeatRetained");

        hr = media.ReturnToFile (io);
        Assert::AreEqual (STG_E_NOTCURRENT, hr);
        Assert::IsTrue   (io.files[kPath] == changed);
        Assert::IsTrue   (media.IsInMemoryCopy());
    }


private:

    static void AddFile (FakeDiskFileIo & io, const std::string & path)
    {
        io.files[path]  = std::vector<Byte> (kBlocks * kBlock, 0);
        io.stamps[path] = FileStamp { io.files[path].size(), 1 };
    }


    static void Attach (FakeDiskFileIo & io, BlockDeviceMedia & media)
    {
        std::wstring  error;
        HRESULT       hr = media.Attach (io, kPath, kMaxBlocks, {}, error);



        AssertSucceeded (hr, L"Attach");
    }


    static void Write (BlockDeviceMedia & media, uint32_t block, Byte value)
    {
        std::vector<Byte>  bytes (kBlock, value);
        HRESULT            hr     = media.WriteBlock (block, bytes);



        AssertSucceeded (hr, L"WriteBlock");
    }


    static Byte Read (BlockDeviceMedia & media, uint32_t block)
    {
        std::vector<Byte>  bytes (kBlock, 0);
        HRESULT            hr     = media.ReadBlock (block, bytes);



        AssertSucceeded (hr, L"ReadBlock");
        return bytes[0];
    }


    static State Save (BlockDeviceMedia & media)
    {
        State        state;
        StateWriter  writer;
        HRESULT      hr     = S_OK;



        media.SaveState (writer);
        state.device = writer.GetBytes();

        hr = media.SaveImage (state.image);
        AssertSucceeded (hr, L"SaveImage");
        return state;
    }


    static HRESULT Load (BlockDeviceMedia & media, const std::vector<Byte> & device)
    {
        StateReader  reader (device);



        return media.LoadState (reader);
    }


    //  The state's image in memory, and its device state over it.
    static void Mount (BlockDeviceMedia & media, const State & state)
    {
        std::vector<Byte>  content;
        HRESULT            hr      = state.image.image->Unpack (content);



        AssertSucceeded (hr, L"Unpack");

        hr = media.MountSaved (state.image, std::make_shared<const std::vector<Byte>> (std::move (content)));
        AssertSucceeded (hr, L"MountSaved");

        hr = Load (media, state.device);
        AssertSucceeded (hr, L"LoadState");
    }


    //  A machine built with the drive empty.
    static void Restore (BlockDeviceMedia & media, const State & state)
    {
        media.BeginRestore();
        Mount (media, state);
        media.CommitRestore();
    }
};





