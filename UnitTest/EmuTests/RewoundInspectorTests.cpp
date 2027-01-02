#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"
#include "Shell/ShellInspectorHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHostWithoutFiles
//
////////////////////////////////////////////////////////////////////////////////

class InspectorHostWithoutFiles : public ShellInspectorHost
{
public:
    using ShellInspectorHost::ShellInspectorHost;

protected:
    void ReadFileFacts (InspectorDiskIdentity &) const override {}
};





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundInspectorTests
//
//  A disk inspector edit made at live, with the machine then taken back past
//  it. The guest makes no such write, so a replay has the edit only from a
//  keyframe taken when it was made.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundInspectorTests)
{
public:

    TEST_METHOD (RunningBackUpToLiveHasTheEdit)
    {
        Rig       rig    (Drive::Floppy525);
        uint64_t  before = 0;
        uint64_t  edited = 0;
        uint64_t  live   = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        edited = rig.GetPosition();
        ApplyEdit (rig);
        rig.Run();
        live = rig.GetPosition();

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        while (rig.GetHistory().IsBehindLive() && rig.GetPosition() < live)
        {
            rig.Run (1);
        }

        Assert::IsTrue   (rig.GetPosition() >= live, L"no history was cut on the way");
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.Seek         (edited + 1);
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    TEST_METHOD (GoLiveHasAnEditMadeWhilePausedAtAKeyframe)
    {
        Rig       rig    (Drive::Floppy525);
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        AssertSucceeded (rig.GetKeyframes().WaitForPending(), L"WaitForPending");

        //  Leaving live takes a keyframe here, and the edit comes after it.
        rig.Seek (before);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        ApplyEdit (rig);

        rig.Seek (before);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    //  An open inspector copies a track again when its write count changes.
    TEST_METHOD (MovingThroughHistoryChangesTheWriteCountsOfTheTracksItChanges)
    {
        Rig                                    rig    (Drive::Floppy525);
        InspectorHostWithoutFiles              host   (rig.shell->GetCpuManager(), rig.shell->GetMachine());
        int                                    drive  = host.GetDriveIndex (Rig::kFloppy525Bay, 0);
        int                                    slot   = 0;
        uint64_t                               before = 0;
        std::shared_ptr<const DriveHeadState>  live;
        std::shared_ptr<const DriveHeadState>  past;



        host.SetHeadStateWanted (true);

        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        ApplyEdit (rig);
        rig.Run();

        host.PublishStatus();
        live = host.GetHeadState (drive);
        slot = rig.GetStore().GetImage (Rig::kFloppy525Bay, 0)->ResolveWholeTrack (0);

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        host.PublishStatus();
        past = host.GetHeadState (drive);

        Assert::AreNotEqual (live->countsGeneration,  past->countsGeneration);
        Assert::AreEqual    (live->recordWriteCounts.size(), past->recordWriteCounts.size());

        for (int i = 0; i < (int) live->recordWriteCounts.size(); i++)
        {
            Assert::AreEqual (i != slot, live->recordWriteCounts[i] == past->recordWriteCounts[i], std::format (L"track record {}", i).c_str());
        }
    }


    //  No frame runs while the machine is paused, and history is usually moved
    //  through then.
    TEST_METHOD (APausedMachinePublishesTheDrivesForTheInspector)
    {
        Rig                   rig   (Drive::HardDisk);
        ShellInspectorHost  & host  = rig.shell->GetInspectorHostForTest();
        int                   drive = host.GetDriveIndex (Rig::kFloppy525Bay, 0);



        host.SetHeadStateWanted (true);
        rig.shell->PublishInspectorWhilePaused();
        Assert::IsNull (host.GetHeadState (drive).get(), L"a running machine's frames publish them");

        rig.shell->GetCpuManager().SetPaused (true);
        rig.shell->PublishInspectorWhilePaused();
        Assert::IsNotNull (host.GetHeadState (drive).get());
    }


private:

    static void ApplyEdit (Rig & rig)
    {
        InspectorHostWithoutFiles  host    (rig.shell->GetCpuManager(), rig.shell->GetMachine());
        DiskImage                & image   = *rig.GetStore().GetImage (Rig::kFloppy525Bay, 0);
        InspectorRequest           request;
        SectorWrite                write;
        vector<InspectorReply>     replies;



        write.track  = 0;
        write.slot   = image.ResolveWholeTrack (0);
        write.sector = 0;
        write.bytes.fill (kLaterMark);

        request.kind      = InspectorRequestKind::Apply;
        request.mediaId   = rig.GetStore().GetViewerMediaId (Rig::kFloppy525Bay, 0);
        request.applyKind = ApplyKind::Apply;
        request.applyMode = ApplyMode::WaitForStop;
        request.writes    = { write };

        host.PostInspectorRequest (request);
        host.Service();
        host.TakeInspectorReplies (replies);

        Assert::AreEqual ((size_t) 1, replies.size());
        Assert::IsTrue   (replies[0].applyOutcome == ApplyOutcome::Applied, replies[0].reason.c_str());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the edit is in the file");
    }
};
