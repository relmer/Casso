#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace Sony35TestDrive;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedFloppy35Tests
//
//  A 3.5-inch disk saved whole in a machine state and put back. Each case
//  runs on a block image and on a WOZ image.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedFloppy35Tests)
{
public:

    struct State
    {
        SavedImage         image;
        std::vector<Byte>  device;
    };


    TEST_METHOD (AnUntouchedFileIsUsedWithoutAWrite)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive  (0);
            State              state;
            std::vector<Byte>  before;



            Insert (io, drive, path);
            WriteTrack (drive, kWriteMark);
            state = Save (drive);
            Assert::IsFalse (state.image.hasUnflushedWrites);

            Restore (drive, state);
            before        = io.files[path];
            io.writeCount = 0;

            AssertSucceeded (drive.ReturnSavedToFile (io, {}, false), L"ReturnSavedToFile");

            Assert::AreEqual (0, io.writeCount);
            Assert::AreEqual (kWriteMark, ReadMark (drive));

            WriteTrack (drive, kNewMark);
            Assert::IsTrue (io.files[path] != before, L"later writes go to the file");
        }
    }


    TEST_METHOD (AnUnflushedTrackGoesToAnUntouchedFile)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive  (0);
            Sony35Drive        other  (1);
            State              state;
            std::vector<Byte>  before;
            std::wstring       error;



            Insert (io, drive, path);
            before = io.files[path];
            WriteTrack (drive, kWriteMark, false);
            state  = Save (drive);
            Assert::IsTrue (state.image.hasUnflushedWrites);

            Restore (drive, state);
            Assert::IsTrue (io.files[path] == before, L"the restore wrote nothing");

            AssertSucceeded (drive.ReturnSavedToFile (io, {}, true), L"ReturnSavedToFile");
            AssertSucceeded (drive.Eject(), L"Eject");
            AssertSucceeded (other.Insert (io, path, {}, error), L"Insert");
            Assert::AreEqual (kWriteMark, ReadMark (other));
        }
    }


    TEST_METHOD (AChangedFileIsNotWritten)
    {
        CheckChangedFile (kOldPath);
    }


    TEST_METHOD (AChangedWozFileIsNotWritten)
    {
        CheckChangedFile (kWozPath);
    }


    static void CheckChangedFile (const std::string & path)
    {
        FakeDiskFileIo     io;
        Sony35Drive        drive    (0);
        State              state;
        std::vector<Byte>  changed;
        std::string        newPath;
        HRESULT            hr       = S_OK;



        Insert (io, drive, path);
        WriteTrack (drive, kWriteMark, false);
        state = Save (drive);
        Restore (drive, state);

        ChangeOutside (io, path);
        changed = io.files[path];

        hr = drive.ReturnSavedToFile (io, {}, true);
        Assert::AreEqual (STG_E_NOTCURRENT, hr);
        Assert::IsTrue   (io.files[path] == changed);
        Assert::AreEqual (kWriteMark, ReadMark (drive));

        AssertSucceeded (drive.SaveBesideFile (io, newPath), L"SaveBesideFile");
        Assert::IsTrue   (newPath.ends_with ((path == std::string (kWozPath)) ? ".woz" : ".po"));
        Assert::AreEqual (newPath, drive.GetImagePath());
        Assert::AreEqual (kWriteMark, ReadMark (drive));
        Assert::IsTrue   (io.files[path] == changed);
        AssertSucceeded  (Load (drive, state.device), L"a state with the earlier path loads");
    }


    TEST_METHOD (WithItsFileGoneTheDiskIsInMemory)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo  io;
            Sony35Drive     drive (0);
            State           state;
            HRESULT         hr    = S_OK;



            Insert (io, drive, path);
            state = Save (drive);
            Restore (drive, state);
            io.files.clear();
            io.stamps.clear();

            hr = drive.ReturnSavedToFile (io, {}, false);
            Assert::IsTrue   (FAILED (hr) && hr != STG_E_NOTCURRENT);
            Assert::AreEqual (kOldMark, ReadMark (drive));
            Assert::IsTrue   (io.files.empty());

            state = Save (drive);
            Assert::IsTrue   (state.image.hasUnflushedWrites, L"the state has the only copy");
        }
    }


    TEST_METHOD (AReadOnlyFileIsUsedWriteProtected)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo    io;
            Sony35Drive       drive    (0);
            State             state;
            WriteProtectInfo  readOnly;
            HRESULT           hr       = S_OK;



            readOnly.readOnlyFile = true;

            Insert (io, drive, path);
            state = Save (drive);
            Restore (drive, state);
            AssertSucceeded (drive.ReturnSavedToFile (io, readOnly, false), L"ReturnSavedToFile");
            Assert::IsTrue (drive.IsWriteProtected());

            Restore (drive, state);
            hr = drive.ReturnSavedToFile (io, readOnly, true);
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), hr);
        }
    }


    TEST_METHOD (AFailedLoadPutsTheDiskBackOnItsFile)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive  (0);
            State              state;
            std::vector<Byte>  before;



            Insert (io, drive, path);
            state  = Save (drive);
            before = io.files[path];
            WriteTrack (drive, kWriteMark, false);

            drive.BeginRestore();
            Mount (drive, state);
            Assert::AreEqual (kOldMark, ReadMark (drive));

            drive.UndoRestore();
            Assert::AreEqual (kWriteMark, ReadMark (drive));
            Assert::IsTrue   (io.files[path] == before);

            AssertSucceeded  (drive.Eject(), L"Eject");
            Assert::IsTrue   (io.files[path] != before, L"the track written before the load is flushed");
        }
    }


    TEST_METHOD (AnImageIsPackedOnceUntilItsFileIsWritten)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive  (0);
        State           first;
        State           second;
        State           third;



        Insert (io, drive, kWozPath);
        first  = Save (drive);
        second = Save (drive);
        Assert::IsTrue (first.image.image == second.image.image);

        WriteTrack (drive, kWriteMark);
        third = Save (drive);
        Assert::IsTrue (first.image.image != third.image.image);
    }


    //  The motor's stop flushes the disk.
    TEST_METHOD (AWriteAfterAnotherProgramsGoesToANewFile)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo     io;
            Sony35Drive        drive  (0);
            std::vector<Byte>  changed;
            std::string        from;
            std::string        to;



            drive.SetMoveListener ([&] (const std::string & oldPath, const std::string & newPath, ImageMoveReason reason, bool isInDrive)
            {
                from = oldPath;
                to   = newPath;
                Assert::IsTrue (isInDrive);
                Assert::IsTrue (reason == ImageMoveReason::FileChanged);
            });

            Insert (io, drive, path);
            ChangeOutside (io, path);
            changed = io.files[path];

            WriteTrack (drive, kWriteMark);

            Assert::IsTrue   (io.files[path] == changed, L"the other program's file");
            Assert::AreEqual (std::string (path), from);
            Assert::AreEqual (to, drive.GetImagePath());
            Assert::IsTrue   (io.files.contains (to));

            AssertSucceeded  (drive.Eject(), L"Eject");
            Assert::IsFalse  (drive.HasDisk());
        }
    }


    TEST_METHOD (ADiskThatDoesNotGoInLeavesTheOneInTheDrive)
    {
        FakeDiskFileIo  io;
        Sony35Drive     drive (0);
        std::wstring    error;
        HRESULT         hr    = S_OK;



        Insert (io, drive, kOldPath);

        hr = drive.ReplaceDisk (io, "gone.po", {}, error);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string (kOldPath), drive.GetImagePath());
        Assert::AreEqual (kOldMark, ReadMark (drive));

        AddFile (io, kNewPath, kNewMark);
        AssertSucceeded  (drive.ReplaceDisk (io, kNewPath, {}, error), L"ReplaceDisk");
        Assert::AreEqual (kNewMark, ReadMark (drive));
    }


    //  WITH HISTORY ON, a keyframe from before the load loads after it, with
    //  the disk the load replaced.
    TEST_METHOD (ADiskALoadReplacedIsInTheHistory)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            FakeDiskFileIo  io;
            Sony35Drive     drive    (0);
            State           state;
            StateWriter     later;
            uint64_t        position = 10;



            drive.SetPositionSource ([&position] { return std::optional<uint64_t> (position); });

            Insert (io, drive, path);
            WriteTrack (drive, kWriteMark);
            state = Save (drive);

            WriteTrack (drive, kNewMark);
            later.SetKeyframe (true);
            AssertSucceeded (drive.SaveState (later), L"SaveState");

            Restore (drive, state);
            Assert::AreEqual (kWriteMark, ReadMark (drive), L"the state's disk");

            AssertSucceeded (Load (drive, later.GetBytes()), L"LoadState from before the load");
            Assert::AreEqual (kNewMark, ReadMark (drive), L"the disk from then");
        }
    }


private:

    static void Insert (FakeDiskFileIo & io, Sony35Drive & drive, const std::string & path)
    {
        std::wstring  error;
        HRESULT       hr    = S_OK;



        AddFile (io, path, kOldMark);

        if (path == kWozPath)
        {
            io.files[path]  = Woz35Builder::Build (io.files[path]);
            io.stamps[path] = FileStamp { io.files[path].size(), 1 };
        }

        hr = drive.Insert (io, path, {}, error);
        AssertSucceeded (hr, L"Insert");
    }


    //  As another program writes the file. No test reads the new contents, so one
    //  byte is enough, and quicker than a whole new WOZ.
    static void ChangeOutside (FakeDiskFileIo & io, const std::string & path)
    {
        io.files[path].back() ^= 0xFF;
        io.stamps[path] = FileStamp { io.files[path].size(), 50 };
    }


    static State Save (Sony35Drive & drive)
    {
        State        state;
        StateWriter  writer;
        HRESULT      hr     = drive.SaveState (writer);



        AssertSucceeded (hr, L"SaveState");
        state.device = writer.GetBytes();

        hr = drive.SaveImage (state.image);
        AssertSucceeded (hr, L"SaveImage");
        return state;
    }


    static HRESULT Load (Sony35Drive & drive, const std::vector<Byte> & device)
    {
        StateReader  reader (device);



        return drive.LoadState (reader);
    }


    //  The state's disk in memory, and the drive's state over it.
    static void Mount (Sony35Drive & drive, const State & state)
    {
        std::vector<Byte>  content;
        HRESULT            hr      = state.image.image->Unpack (content);



        AssertSucceeded (hr, L"Unpack");

        hr = drive.MountSaved (state.image, std::make_shared<const std::vector<Byte>> (std::move (content)));
        AssertSucceeded (hr, L"MountSaved");

        hr = Load (drive, state.device);
        AssertSucceeded (hr, L"LoadState");
    }


    static void Restore (Sony35Drive & drive, const State & state)
    {
        drive.BeginRestore();
        Mount (drive, state);
        drive.CommitRestore();
    }
};
