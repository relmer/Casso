#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "FakeInspectorHost.h"
#include "Ui/DiskInspector/Components/HostLink.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorNewTrackTests
//
//  An open disk inspector on a disk whose track list changes: a guest's write
//  at a half track adds a record and erases part of the tracks beside it, and
//  a move back through history takes the record out.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorNewTrackTests)
{
public:

    static constexpr size_t    kDskBytes      = 143360;
    static constexpr uint64_t  kMediaId       = 7;
    static constexpr int       kHalfTrack     = 10;          // track 2.5
    static constexpr size_t    kTrackBits     = 50000;
    static constexpr int       kSelected      = 68;          // track 17
    static constexpr uint64_t  kMostWaitMs    = 30000;
    static constexpr uint64_t  kPastRequestMs = 600;


    //  A drive with one disk, and Casso's request queue for the replies.
    class DriveHost : public NullDiskInspectorHost, public IInspectorDiskSource
    {
    public:
        DiskImage                              image;
        InspectorRequestQueue                  queue;
        std::shared_ptr<const DriveHeadState>  state;
        int                                    posted = 0;


        const DiskImage * GetImage (int drive, InspectorDiskIdentity & outIdentity) override
        {
            outIdentity.mediaId  = (drive == 0) ? kMediaId : 0;
            outIdentity.fileName = "blank.dsk";

            return (drive == 0) ? &image : nullptr;
        }


        uint64_t PostInspectorRequest (const InspectorRequest & request) override
        {
            posted++;
            return queue.Post (request);
        }


        void  TakeInspectorReplies (vector<InspectorReply> & outReplies) override { queue.TakeReplies (outReplies); }


        std::shared_ptr<const DriveHeadState> GetHeadState (int drive) const override { return (drive == 0) ? state : nullptr; }


        void Publish()
        {
            state = std::make_shared<const DriveHeadState> (InspectorStatusPublisher::Build (nullptr, *this, 0, state.get()));
        }


        int WriteHalfTrack()
        {
            int  slot = image.PrepareQuarterTrackWrite (kHalfTrack, kTrackBits);



            image.WriteBit        (slot, 0, 1);
            image.CountGuestWrite (slot);

            return slot;
        }


        std::shared_ptr<const DiskCopy> MakeCopy() const { return DiskCopy::MakeFromImage (image, kMediaId, "blank.dsk", kDskBytes, false); }
    };


    struct Rig
    {
        DriveHost          host;
        InspectorSession   session;
        FakeInspectorHost  window;
        HostLink           link { session, window };


        Rig()
        {
            host.image.LoadFromBytes (DiskFormat::Dsk, vector<Byte> (kDskBytes, 0), "blank.dsk");

            session.host    = &host;
            session.sourceA = { ComparisonSourceKind::DriveNow, 0 };
        }


        void WaitForAnalysis()
        {
            uint64_t  start = GetTickCount64();



            while (session.scheduler->HasPending() && GetTickCount64() - start < kMostWaitMs)
            {
                link.TakeResults();
                Sleep (1);
            }

            Assert::IsFalse (session.scheduler->HasPending(), L"the analysis ends");
            link.TakeResults();
        }


        bool IsCopyCurrent() const
        {
            const vector<std::shared_ptr<const TrackCopy>> &  tracks = session.analysis.copy->tracks;
            bool                                              isSame = static_cast<int> (tracks.size()) == host.image.GetTrackCount();
            int                                               slot   = 0;



            for (slot = 0; isSame && slot < host.image.GetTrackCount(); slot++)
            {
                isSame = tracks[slot]->bits == host.image.GetTrackBits (slot);
            }

            return isSame;
        }


        //  The window's ticks over somewhat more than the half second between
        //  two of its requests.
        void TickPastOneRequest()
        {
            uint64_t  start = GetTickCount64();



            while (GetTickCount64() - start < kPastRequestMs)
            {
                link.TickHead();
                host.queue.Drain (host);
                link.TakeReplies();
                Sleep (10);
            }
        }
    };


    TEST_METHOD (AHalfTrackTheGuestWritesIsAddedToAnOpenInspector)
    {
        auto    rig    = std::make_unique<Rig>();
        size_t  before = 0;
        int     half   = 0;



        rig->link.StartDisk (rig->host.MakeCopy(), L"");
        rig->WaitForAnalysis();
        rig->session.model.SelectQuarterTrack (kSelected);
        before = rig->session.analysis.copy->tracks.size();

        half = rig->host.WriteHalfTrack();
        rig->host.Publish();
        rig->link.TickHead();
        rig->host.queue.Drain (rig->host);
        rig->link.TakeReplies();
        rig->WaitForAnalysis();

        Assert::AreEqual  (before + 1, rig->session.analysis.copy->tracks.size());
        Assert::AreEqual  (half, rig->session.analysis.copy->playedSlot[kHalfTrack]);
        Assert::AreEqual  (half, rig->session.analysis.entries[kHalfTrack].slot);
        Assert::IsNotNull (rig->session.analysis.tracks[half].get(), L"the half track is analyzed");
        Assert::AreEqual  (kSelected, rig->session.model.GetQuarterTrack(), L"the selection is where it was");

        rig->host.posted = 0;
        rig->host.Publish();
        rig->TickPastOneRequest();
        Assert::AreEqual (0, rig->host.posted, L"nothing changed since");
    }


    TEST_METHOD (AWriteAfterTheHalfTrackIsCopiedIsCopiedToo)
    {
        auto  rig  = std::make_unique<Rig>();
        int   half = 0;



        rig->link.StartDisk (rig->host.MakeCopy(), L"");
        half = rig->host.WriteHalfTrack();
        rig->host.Publish();
        rig->link.TickHead();
        rig->host.queue.Drain (rig->host);

        //  Before the window takes the reply, which has the track's first bit.
        rig->host.image.WriteBit        (half, 9, 1);
        rig->host.image.CountGuestWrite (half);
        rig->host.Publish();
        rig->link.TickHead();
        rig->link.TakeReplies();
        Assert::IsFalse (rig->IsCopyCurrent(), L"the reply is from before the second write");

        rig->TickPastOneRequest();
        Assert::IsTrue (rig->IsCopyCurrent());
    }


    TEST_METHOD (ATrackErasedByAWriteBesideItIsCopiedAgain)
    {
        auto      rig    = std::make_unique<Rig>();
        int       beside = rig->host.image.ResolveQuarterTrack (kHalfTrack - 2);
        uint64_t  before = 0;



        rig->link.StartDisk (rig->host.MakeCopy(), L"");
        before = rig->host.image.GetTrackGeneration (beside);

        (void) rig->host.WriteHalfTrack();
        rig->host.image.TrimNeighborBands (kHalfTrack, 0.0, 0.5);
        Assert::AreNotEqual (before, rig->host.image.GetTrackGeneration (beside), L"the write erased half of track 2");

        rig->host.Publish();
        rig->TickPastOneRequest();
        Assert::IsTrue (rig->IsCopyCurrent());
    }


    //  The first analysis is under way when the track goes, so results made
    //  from the older copy arrive after the newer one.
    TEST_METHOD (ATrackThatHistoryTakesOutStaysOut)
    {
        auto            rig    = std::make_unique<Rig>();
        StateWriter     writer;
        InspectorReply  reply;
        size_t          before = rig->host.image.GetTrackCount();



        AssertSucceeded (rig->host.image.SaveState (writer));
        (void) rig->host.WriteHalfTrack();
        rig->link.StartDisk (rig->host.MakeCopy(), L"");
        Assert::AreEqual (before + 1, rig->session.analysis.copy->tracks.size());

        StateReader  reader (writer.GetBytes());

        AssertSucceeded (rig->host.image.LoadState (reader));

        reply.mediaId = kMediaId;
        reply.layout  = QuarterTrackMap::MakeFromImage (rig->host.image);
        rig->link.TakeWrittenTracks (reply);
        rig->WaitForAnalysis();

        Assert::AreEqual (before, rig->session.analysis.copy->tracks.size());
        Assert::AreEqual (before, rig->session.analysis.tracks.size());
        Assert::AreEqual (rig->host.image.ResolveQuarterTrack (kHalfTrack), rig->session.analysis.entries[kHalfTrack].slot);
    }
};
