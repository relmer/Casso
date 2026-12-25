#include "Pch.h"

#include "Core/TextEncoding.h"
#include "EmuTests/RewoundShellRig.h"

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
