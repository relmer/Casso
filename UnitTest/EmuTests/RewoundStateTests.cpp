#include "Pch.h"

#include "Core/TextEncoding.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/Components/ShellRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundStateTests
//
//  A machine state saved behind live, and loaded after the machine is live
//  again. The state's disk is from before a write that its file has.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundStateTests)
{
public:

    TEST_METHOD (LeavesThe525InchFileWhenAStateFromThePastIsLoadedAtLive)               { CheckFileIsLeft (LoadedFrom::AtLive,         Drive::Floppy525); }
    TEST_METHOD (LeavesTheHardDiskFileWhenAStateFromThePastIsLoadedAtLive)              { CheckFileIsLeft (LoadedFrom::AtLive,         Drive::HardDisk ); }
    TEST_METHOD (LeavesThe35InchFileWhenAStateFromThePastIsLoadedAtLive)                { CheckFileIsLeft (LoadedFrom::AtLive,         Drive::Floppy35 ); }
    TEST_METHOD (LeavesTheWozDiskFileWhenAStateFromThePastIsLoadedAtLive)               { CheckFileIsLeft (LoadedFrom::AtLive,         Drive::Woz35    ); }

    TEST_METHOD (LeavesThe525InchFileWhenAStateFromThePastIsLoadedInThePast)            { CheckFileIsLeft (LoadedFrom::InThePast,      Drive::Floppy525); }
    TEST_METHOD (LeavesTheHardDiskFileWhenAStateFromThePastIsLoadedInThePast)           { CheckFileIsLeft (LoadedFrom::InThePast,      Drive::HardDisk ); }
    TEST_METHOD (LeavesThe35InchFileWhenAStateFromThePastIsLoadedInThePast)             { CheckFileIsLeft (LoadedFrom::InThePast,      Drive::Floppy35 ); }
    TEST_METHOD (LeavesTheWozDiskFileWhenAStateFromThePastIsLoadedInThePast)            { CheckFileIsLeft (LoadedFrom::InThePast,      Drive::Woz35    ); }

    TEST_METHOD (LeavesThe525InchFileWhenAStateFromThePastIsLoadedByAnotherCasso)       { CheckFileIsLeft (LoadedFrom::InAnotherCasso, Drive::Floppy525); }
    TEST_METHOD (LeavesTheHardDiskFileWhenAStateFromThePastIsLoadedByAnotherCasso)      { CheckFileIsLeft (LoadedFrom::InAnotherCasso, Drive::HardDisk ); }
    TEST_METHOD (LeavesThe35InchFileWhenAStateFromThePastIsLoadedByAnotherCasso)        { CheckFileIsLeft (LoadedFrom::InAnotherCasso, Drive::Floppy35 ); }
    TEST_METHOD (LeavesTheWozDiskFileWhenAStateFromThePastIsLoadedByAnotherCasso)       { CheckFileIsLeft (LoadedFrom::InAnotherCasso, Drive::Woz35    ); }


    //  At a launch, a machine saved while it was rewound pauses ahead of its
    //  first frame, so only the start of its history draws the picture.
    TEST_METHOD (ARewoundMachinesPictureIsDrawnWhenItsHistoryStarts)
    {
        Rig                      rig      (Drive::Floppy525);
        std::vector<uint32_t>  & picture  = rig.shell->GetRenderer().GetUiFramebuffer();
        uint64_t                 past     = 0;
        uint64_t                 resumeAt = 0;
        std::vector<Byte>        history;



        rig.Run();
        past = rig.GetPosition();
        rig.Run();
        rig.Seek (past);

        AssertSucceeded (rig.GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
        std::ranges::fill (picture, 0u);

        rig.GetHistory().StopRecording();
        rig.GetHistory().SetPendingHistory (std::move (history));
        rig.GetHistory().StartRecording();

        Assert::AreEqual (past, rig.GetPosition());
        Assert::IsTrue   (std::ranges::any_of (picture, [] (uint32_t pixel) { return (pixel & 0x00FFFFFF) != 0; }), L"the picture is drawn");
    }


    TEST_METHOD (AStateWithItsFilesContentsStaysOnTheFile)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig                rig    (kind);
            std::vector<Byte>  state;
            uint64_t           before = 0;
            size_t             files  = rig.io.files.size();
            MachineStateError  error;



            rig.Run();
            before = rig.GetPosition();
            rig.Run();

            rig.Seek (before);
            state = rig.BuildState();
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);

            AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
            rig.Write        (kLaterMark);
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"a write after the load is in the file");
            Assert::AreEqual (files, rig.io.files.size(), L"no new file");
        }
    }


private:

    enum class LoadedFrom
    {
        AtLive,
        InThePast,
        InAnotherCasso,
    };


    //  The other Casso is one started after this one ended with no exit, so
    //  the file is as this one's flush made it.
    static void CheckFileIsLeft (LoadedFrom from, Drive kind)
    {
        Rig                rig     (kind);
        Rig                another (kind);
        Rig              & loader = (from == LoadedFrom::InAnotherCasso) ? another : rig;
        std::vector<Byte>  state;
        uint64_t           before = 0;
        MachineStateError  error;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Write (kLaterMark);
        rig.Run();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the write is in the file");

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        state = rig.BuildState();

        if (from == LoadedFrom::AtLive)
        {
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
            Assert::IsFalse (rig.GetHistory().IsBehindLive());
        }
        else if (from == LoadedFrom::InAnotherCasso)
        {
            another.io.files  = rig.io.files;
            another.io.stamps = rig.io.stamps;
        }

        AssertSucceeded  (loader.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (kFirstMark, loader.ReadDisk(), L"the machine has the state's disk");

        loader.Run (1);
        loader.Flush();
        Assert::AreEqual (kLaterMark, loader.ReadFile (loader.GetPath (0)), L"the file has the later write");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  StateDiskLossTests
//
//  How a write to a disk is lost with a machine state. Each test has what Casso
//  does now.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StateDiskLossTests)
{
public:

    //  A state in format version 4 has no hard disk or 3.5-inch disk images, so a
    //  load would put older contents over a newer file.
    TEST_METHOD (AVersion4StateLeavesThe525InchFile)               { CheckVersion4State (Drive::Floppy525); }
    TEST_METHOD (AVersion4StateLeavesTheHardDiskFile)              { CheckVersion4State (Drive::HardDisk);  }
    TEST_METHOD (AVersion4StateLeavesThe35InchFile)                { CheckVersion4State (Drive::Floppy35);  }
    TEST_METHOD (AVersion4StateLeavesTheWozDiskFile)               { CheckVersion4State (Drive::Woz35);     }

    //  The drive is full at exit, so no disk's writes can be saved in a file.
    //  The user cancels the dialog for a 5.25-inch disk.
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfA525InchDiskOnAFullDrive)  { CheckFailedResume (Drive::Floppy525, ExitWith::FullDrive, 0); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfAHardDiskOnAFullDrive)     { CheckFailedResume (Drive::HardDisk,  ExitWith::FullDrive, 0); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfA35InchDiskOnAFullDrive)   { CheckFailedResume (Drive::Floppy35,  ExitWith::FullDrive, 0); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfAWozDiskOnAFullDrive)      { CheckFailedResume (Drive::Woz35,     ExitWith::FullDrive, 0); }

    //  The disk is in memory, since a state was loaded that is older than its
    //  file. A 5.25-inch disk's writes go to a new file at exit.
    TEST_METHOD (A525InchDiskInMemoryHasAFileWhenTheStateDoesNotResume)            { CheckFailedResume (Drive::Floppy525, ExitWith::DiskInMemory, 1); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfAHardDiskInMemory)         { CheckFailedResume (Drive::HardDisk,  ExitWith::DiskInMemory, 0); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfA35InchDiskInMemory)       { CheckFailedResume (Drive::Floppy35,  ExitWith::DiskInMemory, 0); }
    TEST_METHOD (AStateThatDoesNotResumeHasTheOnlyCopyOfAWozDiskInMemory)          { CheckFailedResume (Drive::Woz35,     ExitWith::DiskInMemory, 0); }


private:

    enum class ExitWith
    {
        FullDrive,
        DiskInMemory,
    };


    //  The state is loaded by the Casso that saved it, and by one started
    //  later.
    static void CheckVersion4State (Drive kind)
    {
        constexpr size_t  kVersionOffset = 8;



        for (bool isLaterCasso : { false, true })
        {
            Rig                   rig     (kind);
            std::unique_ptr<Rig>  another;
            Rig                 * loader  = &rig;
            std::vector<Byte>     state;
            size_t                files   = 0;
            MachineStateError     error;



            rig.Write (kWrittenMark);
            state = rig.BuildState();
            state[kVersionOffset] = 4;

            rig.Write (kLaterMark);
            files = rig.io.files.size();
            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));

            if (isLaterCasso)
            {
                another = std::make_unique<Rig> (kind, &rig.io);
                loader  = another.get();
            }

            Assert::AreEqual (MachineStateFile::kOldFormat, loader->Load (state, error));
            Assert::AreEqual (std::string ("old state format"), error.label);
            Assert::AreEqual (kLaterMark, loader->ReadDisk());

            loader->Run      (1);
            loader->Flush();
            Assert::AreEqual (kLaterMark, loader->ReadFile (loader->GetPath (0)), isLaterCasso ? L"another Casso" : L"the same Casso");
            Assert::AreEqual (files, loader->io.files.size());
        }
    }


    //  The saves are the ones EmulatorShell::SaveAtExit and the shell's
    //  destructor make, in order. `copies` is how many files get the write.
    static void CheckFailedResume (Drive kind, ExitWith exitWith, ptrdiff_t copies)
    {
        Rig                                        rig        (kind);
        std::unique_ptr<Rig>                       next;
        std::vector<MachineStorage::UnsavedImage>  unsaved;
        std::vector<Byte>                          state;
        std::vector<Byte>                          otherRoms;
        MachineStateContents                       contents;
        bool                                       isFull     = exitWith == ExitWith::FullDrive;
        bool                                       isReported = isFull && kind != Drive::Floppy525;
        Byte                                       onFile     = isFull ? kFirstMark : kLaterMark;
        MachineStateError                          error;
        HRESULT                                    hr         = S_OK;



        SetNotifyFunction ([] (const wchar_t *) {});

        if (!isFull)
        {
            LoadOlderState (rig);
        }

        rig.Write (kWrittenMark, false);
        rig.io.isFull = isFull;

        //  A save that fails doesn't change the disk's file.
        if (isFull)
        {
            rig.io.lockedPath = rig.GetPath (0);
        }

        hr = rig.GetStorage().FlushImages (ImageFlush::File, unsaved);
        Assert::AreEqual (isReported, (bool) FAILED (hr));
        Assert::AreEqual (isReported, !unsaved.empty());

        state = rig.BuildState();
        (void) rig.GetStore().GetFlusher().FlushAllForShutdown();

        Assert::AreEqual (onFile, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (copies, CountFilesWithWrite (rig));

        AssertSucceeded (MachineStateFile::Parse (state, contents, error), L"Parse");
        contents.romIdentity ^= 1;
        AssertSucceeded (MachineStateFile::Write (contents, otherRoms, error), L"Write");

        next = std::make_unique<Rig> (kind, &rig.io);
        hr   = next->Load (otherRoms, error);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("different ROM images"), error.label);

        next->Run        (1);
        next->Flush();
        Assert::AreEqual (onFile, next->ReadDisk());
        Assert::AreEqual (onFile, next->ReadFile (next->GetPath (0)));
        Assert::AreEqual (copies, CountFilesWithWrite (*next));

        //  That Casso replaces the state at exit.
        Assert::IsTrue   (AutoStatePolicy::GetSaveAction (true, false, true, SavedStateChoice::Ask) == AutoStateSave::Write);

        AssertSucceeded  (next->Load (state, error), L"the state that resumes");
        Assert::AreEqual (kWrittenMark, next->ReadDisk());

        SetNotifyFunction (nullptr);
    }


    //  The file has a write that the state doesn't.
    static void LoadOlderState (Rig & rig)
    {
        std::vector<Byte>  state;
        MachineStateError  error;



        state = rig.BuildState();
        rig.Write (kLaterMark);

        AssertSucceeded  (rig.Load (state, error), TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
    }

    static ptrdiff_t CountFilesWithWrite (Rig & rig)
    {
        return std::ranges::count_if (rig.io.files, [&rig] (const auto & file) { return rig.ReadFile (file.first) == kWrittenMark; });
    }
};
