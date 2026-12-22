#include "Pch.h"

#include "ComparisonTestImages.h"
#include "../EhmTestHelper.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Devices/Disk/Inspector/InspectorImageLoader.h"
#include "Ui/DiskInspector/CompareDialog.h"
#include "Ui/DiskInspector/ComparisonSession.h"
#include "Ui/DiskInspector/ComparisonText.h"
#include "Ui/DiskInspector/Components/ViewTables.h"
#include "Ui/DiskInspector/InspectorTables.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using Pairs = ComparisonTestImages;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeComparisonHost
//
//  A host whose drives have made-up disks: each request is kept, and the
//  test answers it with the drive's copy.
//
////////////////////////////////////////////////////////////////////////////////

class FakeComparisonHost : public IDiskInspectorHost
{
public:
    uint64_t  PostInspectorRequest (const InspectorRequest & request) override
    {
        requests.push_back ({ ++nextId, request });
        return nextId;
    }

    void  TakeInspectorReplies (vector<InspectorReply> & outReplies) override { outReplies.clear(); }
    int   GetDriveCount        () const override                               { return 2; }
    void  OnInspectorClosed    () override                                     {}

    std::shared_ptr<const DriveHeadState>  GetHeadState       (int) const override { return nullptr; }
    void                                   SetHeadStateWanted (bool) override      {}

    //  Each request so far answered with its drive's disk.
    void  Answer (ComparisonSession & session)
    {
        for (const auto & [id, request] : requests)
        {
            InspectorReply  reply;

            reply.requestId = id;
            reply.drive     = request.drive;
            reply.disk      = (request.kind == InspectorRequestKind::CopyDisk) ? drives[request.drive] : nullptr;
            reply.fileName  = "inserted.woz";

            if (request.kind == InspectorRequestKind::CopyAsInserted && inserted[request.drive] != nullptr)
            {
                reply.sourceBytes = inserted[request.drive];
            }

            Assert::IsTrue (session.OfferReply (reply), L"the session takes the reply to its own request");
        }

        requests.clear();
    }

    vector<std::pair<uint64_t, InspectorRequest>>       requests;
    std::array<std::shared_ptr<const DiskCopy>, 2>      drives;
    std::array<std::shared_ptr<const vector<Byte>>, 2>  inserted;
    uint64_t                                            nextId   = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComparisonSessionTests
//
//  The comparison as the window runs it (FR-117 to FR-121): B read from a
//  drive and analyzed in the background, the two compared once both are
//  ready, the options changing only the list, A and B swapping places, and
//  the words the views show. An image file loads the way a drive mounts it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ComparisonSessionTests)
{
public:

    static constexpr int  kChanged    = 9;
    static constexpr int  kDeadlineMs = 30000;

    static std::shared_ptr<const DiskCopy> MakeCopy (const vector<Byte> & woz, const std::string & name)
    {
        std::shared_ptr<const DiskCopy>  copy;
        std::wstring                     reason;



        AssertSucceeded (InspectorImageLoader::LoadBytes (woz, name, false, copy, reason));
        Assert::IsNotNull (copy.get());

        return copy;
    }



    //  Ticks until the session has a result, failing past the deadline.
    static void WaitForResult (ComparisonSession & session, const DiskAnalysis & a)
    {
        vector<LoadedDisk>  loads;
        ULONGLONG           start = GetTickCount64();



        while (!session.HasResult() || session.IsBusy())
        {
            Assert::IsTrue (GetTickCount64() - start < kDeadlineMs, L"the comparison finishes");
            session.Tick (a, true, loads);
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }
    }



    TEST_METHOD (DriveBIsReadAnalyzedAndComparedWithA)
    {
        Pairs::TrackSpec    changed;
        FakeComparisonHost  host;
        ComparisonSession   session;
        DiskAnalysis        a;



        changed.changedSector = 5;
        Pairs::AnalyzeDisk (-1, {}, a);
        host.drives[1] = MakeCopy (Pairs::BuildWoz (kChanged, changed), "b.woz");

        session.Begin ({ ComparisonSourceKind::DriveNow, 0 }, { ComparisonSourceKind::DriveNow, 1 }, false, DecodeSettings::MakeStandard(), host);
        Assert::AreEqual (size_t (1), host.requests.size(), L"only B is read; A is the window's");
        Assert::AreEqual (1, host.requests[0].second.drive);
        Assert::IsTrue (session.IsBusy());

        host.Answer (session);
        WaitForResult (session, a);

        Assert::AreEqual (static_cast<int> (TrackVerdict::SectorsDiffer), static_cast<int> (session.GetResult().tracks[kChanged * 4].verdict));
        Assert::AreEqual (size_t (1), session.GetListed().size(), L"the one planted sector");
        Assert::AreEqual (static_cast<int> (DifferenceKind::SectorBytes), static_cast<int> (session.GetListed()[0].kind));
    }



    TEST_METHOD (OptionsChangeOnlyTheListNotTheVerdict)
    {
        Pairs::TrackSpec    changed;
        FakeComparisonHost  host;
        ComparisonSession   session;
        ComparisonOptions   options;
        DiskAnalysis        a;



        changed.volume = 17;
        Pairs::AnalyzeDisk (-1, {}, a);
        host.drives[1] = MakeCopy (Pairs::BuildWoz (kChanged, changed), "b.woz");

        session.Begin ({ ComparisonSourceKind::DriveNow, 0 }, { ComparisonSourceKind::DriveNow, 1 }, false, DecodeSettings::MakeStandard(), host);
        host.Answer (session);
        WaitForResult (session, a);

        Assert::AreEqual (size_t (1), session.GetListed().size(), L"the volume number is listed");

        options.isIgnoringVolumes = true;
        session.SetOptions (options);

        Assert::AreEqual (size_t (0), session.GetListed().size(), L"Ignore volume numbers leaves it out");
        Assert::AreNotEqual (static_cast<int> (TrackVerdict::Identical), static_cast<int> (session.GetResult().tracks[kChanged * 4].verdict),
                             L"the verdict stays");
    }



    TEST_METHOD (ADriveWithNoDiskSaysSo)
    {
        FakeComparisonHost  host;
        ComparisonSession   session;
        DiskAnalysis        a;
        vector<LoadedDisk>  loads;
        ULONGLONG           start = GetTickCount64();



        Pairs::AnalyzeDisk (-1, {}, a);

        session.Begin ({ ComparisonSourceKind::DriveNow, 0 }, { ComparisonSourceKind::DriveNow, 1 }, false, DecodeSettings::MakeStandard(), host);
        host.Answer (session);

        while (session.GetBError().empty())
        {
            Assert::IsTrue (GetTickCount64() - start < kDeadlineMs, L"the reason arrives");
            session.Tick (a, true, loads);
        }

        Assert::AreEqual (std::wstring (L"There is no disk in drive 2."), session.GetBError());
        Assert::IsFalse (session.IsBusy(), L"a side that cannot be read is not shown as comparing");
    }



    TEST_METHOD (EndDropsTheComparison)
    {
        FakeComparisonHost  host;
        ComparisonSession   session;
        DiskAnalysis        a;



        Pairs::AnalyzeDisk (-1, {}, a);
        host.drives[1] = MakeCopy (Pairs::BuildWoz (-1, {}), "b.woz");

        session.Begin ({ ComparisonSourceKind::DriveNow, 0 }, { ComparisonSourceKind::DriveNow, 1 }, false, DecodeSettings::MakeStandard(), host);
        host.Answer (session);
        WaitForResult (session, a);
        session.End();

        Assert::IsFalse (session.IsComparing());
        Assert::IsFalse (session.HasResult());
        Assert::IsNull  (session.GetB().copy.get());
    }



    TEST_METHOD (TheDiskAsInsertedIsReadFromItsBytes)
    {
        Pairs::TrackSpec    changed;
        FakeComparisonHost  host;
        ComparisonSession   session;
        DiskAnalysis        a;



        changed.changedSector = 2;
        Pairs::AnalyzeDisk (-1, {}, a);
        host.inserted[0] = std::make_shared<const vector<Byte>> (Pairs::BuildWoz (kChanged, changed));

        session.Begin ({ ComparisonSourceKind::DriveNow, 0 }, { ComparisonSourceKind::AsInserted, 0 }, false, DecodeSettings::MakeStandard(), host);
        Assert::IsTrue (host.requests[0].second.kind == InspectorRequestKind::CopyAsInserted);

        host.Answer (session);
        WaitForResult (session, a);

        Assert::AreEqual (static_cast<int> (TrackVerdict::SectorsDiffer), static_cast<int> (session.GetResult().tracks[kChanged * 4].verdict),
                          L"what the guest wrote since");
    }



    TEST_METHOD (ImageBytesLoadAsADriveMountsThem)
    {
        std::shared_ptr<const DiskCopy>  copy;
        std::wstring                     reason;
        vector<Byte>                     shortDsk (1000, 0);
        HRESULT                          hr       = S_OK;



        AssertSucceeded (InspectorImageLoader::LoadBytes (Pairs::BuildWoz (-1, {}), "C:\\disks\\good.woz", true, copy, reason));
        Assert::IsNotNull (copy.get());
        Assert::IsTrue (copy->mediaId >= InspectorImageLoader::kFirstMediaId, L"apart from the drives' ids");
        Assert::IsTrue (copy->isReadOnly);

        hr = InspectorImageLoader::LoadBytes (shortDsk, "C:\\disks\\short.dsk", false, copy, reason);
        Assert::IsTrue (FAILED (hr));
        Assert::IsNull (copy.get());
        Assert::IsTrue (reason.starts_with (L"short.dsk "), reason.c_str());

        hr = InspectorImageLoader::LoadBytes (shortDsk, "C:\\disks\\notes.txt", false, copy, reason);
        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (std::wstring (L"notes.txt is not a disk image Casso opens."), reason);
    }



    TEST_METHOD (VerdictsGiveWhatQualifiesThem)
    {
        TrackComparison  t;



        t.verdict        = TrackVerdict::SameCells;
        t.rotationCells  = 12800;
        t.cellCount      = 51200;
        t.isTimingDiffer = true;
        Assert::AreEqual (std::format (L"Same cells, rotated 90{}, flux timing differs", s_kpszDegree), ComparisonText::FormatVerdict (t));

        t                 = TrackComparison();
        t.verdict         = TrackVerdict::SameNibbles;
        t.rotationNibbles = 40;
        t.lengthChange    = -1200;
        Assert::AreEqual (std::wstring (L"Same nibbles, rotated 40 nibbles, B 1,200 cells shorter"), ComparisonText::FormatVerdict (t));

        t               = TrackComparison();
        t.verdict       = TrackVerdict::SectorsDiffer;
        t.sectorsDiffer = 3;
        Assert::AreEqual (std::wstring (L"Sectors differ (3)"), ComparisonText::FormatVerdict (t));

        t             = TrackComparison();
        t.verdict     = TrackVerdict::NotCompared;
        t.damagedSide = 1;
        Assert::AreEqual (std::wstring (L"Not compared: the record in two.woz is damaged"), ComparisonText::FormatVerdict (t, { L"one.dsk", L"two.woz" }));
    }



    TEST_METHOD (SameFileNamesAreToldApartByTheNearestFolderThatDiffers)
    {
        DiskAnalysis  a;
        DiskAnalysis  b;
        auto          copyA = std::make_shared<DiskCopy>();
        auto          copyB = std::make_shared<DiskCopy>();
        SideNames     names;



        copyA->fileName = "C:/Disks/walk-shimmer/games/damaged.dsk";
        copyB->fileName = "C:/Disks/backup/games/damaged.dsk";
        a.copy          = copyA;
        b.copy          = copyB;
        names           = DiskComparer::GetSideNames (a, b);

        Assert::AreEqual (std::wstring (L"damaged.dsk (walk-shimmer)"), names.a);
        Assert::AreEqual (std::wstring (L"damaged.dsk (backup)"),       names.b);

        copyB->fileName = "C:/Disks/other.woz";
        names           = DiskComparer::GetSideNames (a, b);

        Assert::AreEqual (std::wstring (L"damaged.dsk"), names.a, L"different file names alone");
        Assert::AreEqual (std::wstring (L"other.woz"),   names.b);
    }



    TEST_METHOD (TheTextCallsEachSideByItsFileName)
    {
        DiskComparison  c;
        Difference      volume { DifferenceKind::Volume, 0 };



        c.names             = { L"one.dsk", L"two.woz" };
        c.tracks.resize (2);
        c.tracks[0].verdict = TrackVerdict::OnlyInA;
        c.tracks[1].verdict = TrackVerdict::OnlyInB;
        volume.count        = 254;
        volume.firstOffset  = 1;

        Assert::AreEqual (std::wstring (L"Only in two.woz"), ComparisonText::FormatVerdict (c.tracks[1], c.names));
        Assert::AreEqual (std::format (L"1 only in one.dsk {} 1 only in two.woz", s_kpszMiddleDot), ComparisonText::FormatResult (c));
        Assert::AreEqual (std::wstring (L"Sector only in one.dsk"), ComparisonText::FormatKind (DifferenceKind::SectorOnlyInA, c.names));
        Assert::AreEqual (std::wstring (L"Volume 254 in one.dsk, 1 in two.woz"), ComparisonText::FormatDetail (volume, c.names));
    }



    TEST_METHOD (ResultCountsEachComparedTrackOnce)
    {
        DiskComparison  c;



        c.tracks.resize (8);
        c.tracks[0].verdict = TrackVerdict::Identical;
        c.tracks[1].verdict = TrackVerdict::StandardLayout;
        c.tracks[2].verdict = TrackVerdict::Identical;
        c.tracks[3].verdict = TrackVerdict::SameSectorData;
        c.tracks[4].verdict = TrackVerdict::OnlyInB;
        c.tracks[5].verdict = TrackVerdict::NothingRecorded;

        Assert::AreEqual (std::format (L"2 identical {0} 1 differs {0} 1 only in B", s_kpszMiddleDot), ComparisonText::FormatResult (c));

        c.isSectorsOnly = true;
        Assert::AreEqual (std::format (L"3 identical {0} 1 only in B", s_kpszMiddleDot), ComparisonText::FormatResult (c), L"with a sector image, the same sector data is identical");
    }


    TEST_METHOD (TracksThatDifferSortFirstWithAWarning)
    {
        DiskComparison    c;
        vector<TableRow>  rows (4);



        c.tracks.resize (4);
        c.tracks[0].verdict = TrackVerdict::SameSectorData;
        c.tracks[1].verdict = TrackVerdict::SameSectorData;
        c.tracks[2].verdict = TrackVerdict::SectorsDiffer;
        c.tracks[3].verdict = TrackVerdict::NotCompared;
        c.isSectorsOnly     = true;

        for (int qt = 0; qt < 4; qt++)
        {
            rows[qt].quarterTrack = qt;
            rows[qt].severity     = ComparisonText::GetVerdictSeverity (c, qt);
            rows[qt].cells        = { std::wstring(), std::to_wstring (10 - qt) };
        }

        Assert::AreEqual (static_cast<int> (FindingSeverity::Warning), rows[2].severity);
        Assert::AreEqual (-1, rows[0].severity, L"with a sector image, the same sector data matches");

        ViewTables::SortTracks (rows, 0, true);
        Assert::AreEqual (2, rows[0].quarterTrack, L"the track that differs first");
        Assert::AreEqual (3, rows[1].quarterTrack, L"then the one not compared");
        Assert::AreEqual (0, rows[2].quarterTrack, L"then the rest in track order");

        ViewTables::SortTracks (rows, 1, false);
        Assert::AreEqual (3, rows[0].quarterTrack, L"by a column's numbers, smallest first");
    }



    TEST_METHOD (RowsFilterByGroupAndSort)
    {
        vector<Difference>  listed;
        vector<TableRow>    rows;



        listed.push_back ({ DifferenceKind::SectorBytes, 40, 3 });
        listed.back().count       = 2;
        listed.back().firstOffset = 0x40;
        listed.push_back ({ DifferenceKind::TrackOnlyInB, 8 });
        listed.push_back ({ DifferenceKind::FileOnlyInA });
        listed.back().path = L"HELLO";

        rows = ComparisonText::BuildRows (listed, ComparisonText::GetAllGroups(), -1, false);
        Assert::AreEqual (size_t (3), rows.size());
        Assert::AreEqual (std::wstring (L"2 bytes differ, from $40"), rows[0].cells[4]);
        Assert::AreEqual (std::wstring (L"HELLO"), rows[2].cells[4]);
        Assert::AreEqual (2, rows[2].finding, L"a row refers to its difference");

        rows = ComparisonText::BuildRows (listed, 1u << ComparisonText::kGroupSectors, -1, false);
        Assert::AreEqual (size_t (1), rows.size(), L"only the sectors group");

        rows = ComparisonText::BuildRows (listed, ComparisonText::GetAllGroups(), 0, false);
        Assert::AreEqual (1, rows[0].finding, L"track 2 sorts before track 10");
    }



    TEST_METHOD (TracksTabGainsAComparisonColumn)
    {
        DiskComparison        c;
        vector<std::wstring>  columns = { L"Track", L"Recorded" };
        vector<TableRow>      rows (2);



        c.tracks.resize (2);
        c.tracks[1].verdict  = TrackVerdict::OnlyInA;
        rows[0].quarterTrack = 0;
        rows[0].cells        = { L"0", L"Bits" };
        rows[1].quarterTrack = 1;
        rows[1].cells        = { L"0.25", L"Bits" };

        ComparisonText::AddVerdictColumn (columns, rows, c, false);

        Assert::AreEqual (std::wstring (L"Comparison"), columns[1]);
        Assert::AreEqual (std::wstring (L"Nothing recorded"), rows[0].cells[1]);
        Assert::AreEqual (std::wstring (L"Only in A"), rows[1].cells[1]);
    }



    TEST_METHOD (SectorsPairByNumberOnARotatedTrack)
    {
        Pairs::TrackSpec       rotated;
        DiskAnalysis           a;
        DiskAnalysis           b;
        const TrackAnalysis *  trackA = nullptr;
        const TrackAnalysis *  trackB = nullptr;
        int                    paired = -1;



        rotated.rotation = 3000;
        Pairs::AnalyzeDisk (-1, {}, a);
        Pairs::AnalyzeDisk (kChanged, rotated, b);
        trackA = a.tracks[a.entries[kChanged * 4].slot].get();
        trackB = b.tracks[b.entries[kChanged * 4].slot].get();

        for (int i = 0; i < static_cast<int> (trackA->sectors.size()); i++)
        {
            paired = DiskComparer::FindPairedSector (*trackA, i, *trackB);

            Assert::IsTrue (paired >= 0, std::to_wstring (i).c_str());
            Assert::AreEqual (trackA->sectors[i].sector, trackB->sectors[paired].sector);
        }

        Assert::AreNotEqual (trackA->sectors[0].sector, trackB->sectors[0].sector, L"the rotation moved the first sector");
        Assert::AreEqual (-1, DiskComparer::FindPairedSector (*trackA, -1, *trackB));
    }



    TEST_METHOD (ANibbleInAHunkGivesBsNibble)
    {
        vector<Difference>  hunks;
        int                 nibbleB = 0;



        hunks.push_back ({ DifferenceKind::Nibbles, 0 });
        hunks.back().firstNibbleA = 100;
        hunks.back().nibbleCountA = 4;
        hunks.back().firstNibbleB = 210;
        hunks.back().nibbleCountB = 2;

        Assert::IsTrue  (ComparisonText::FindInHunk (hunks, 101, nibbleB));
        Assert::AreEqual (211, nibbleB);
        Assert::IsTrue  (ComparisonText::FindInHunk (hunks, 103, nibbleB));
        Assert::AreEqual (-1, nibbleB, L"past B's side of the hunk");
        Assert::IsFalse (ComparisonText::FindInHunk (hunks, 104, nibbleB));
    }


    TEST_METHOD (CompareDialogListsEachDrivesDiskThenAFile)
    {
        vector<std::wstring>  disks    = CompareDialog::GetDiskLabels    (2);
        vector<std::wstring>  versions = CompareDialog::GetVersionLabels (2);



        Assert::AreEqual (size_t (3), disks.size());
        Assert::AreEqual (std::wstring (L"Disk in drive 1"), disks[0]);
        Assert::AreEqual (std::wstring (L"Disk in drive 2"), disks[1]);
        Assert::AreEqual (std::wstring (L"Image file"),      disks[2]);
        Assert::AreEqual (size_t (2), versions.size());
        Assert::AreEqual (std::wstring (L"As inserted"),     versions[1]);

        disks = CompareDialog::GetDiskLabels (4, { L"slot 6 drive 1", L"slot 6 drive 2", L"slot 5 drive 1", L"slot 5 drive 2" });
        Assert::AreEqual (size_t (5), disks.size());
        Assert::AreEqual (std::wstring (L"Disk in slot 5 drive 1"), disks[2]);
    }


    TEST_METHOD (CompareDialogListsAnImageWindowsSourcesWithNoDrives)
    {
        vector<std::wstring>  disks    = CompareDialog::GetDiskLabels    (0);
        vector<std::wstring>  versions = CompareDialog::GetVersionLabels (0);



        Assert::AreEqual (size_t (2), disks.size());
        Assert::AreEqual (std::wstring (L"This image"),      disks[0]);
        Assert::AreEqual (size_t (2), versions.size());
        Assert::AreEqual (std::wstring (L"As first opened"), versions[1]);
    }


    TEST_METHOD (CompareDialogMakesAndSplitsSources)
    {
        ComparisonSource  source  = CompareDialog::MakeSource (2, 1, 1, L"x.woz");
        ComparisonSource  file    = CompareDialog::MakeSource (2, 2, 1, L"x.woz");
        int               disk    = -1;
        int               version = -1;



        Assert::AreEqual (static_cast<int> (ComparisonSourceKind::AsInserted), static_cast<int> (source.kind));
        Assert::AreEqual (1, source.drive);
        Assert::IsTrue   (source.path.empty());
        Assert::AreEqual (static_cast<int> (ComparisonSourceKind::ImageFile), static_cast<int> (file.kind));
        Assert::AreEqual (std::wstring (L"x.woz"), file.path);

        CompareDialog::SplitSource (2, source, disk, version);
        Assert::AreEqual (1, disk);
        Assert::AreEqual (1, version);

        CompareDialog::SplitSource (2, file, disk, version);
        Assert::AreEqual (2, disk);
    }


    TEST_METHOD (CompareDialogDefaultsBToTheDiskAsInserted)
    {
        ComparisonSource  b    = CompareDialog::GetDefaultB ({ ComparisonSourceKind::DriveNow, 1 }, L"last.woz");
        ComparisonSource  file = CompareDialog::GetDefaultB ({ ComparisonSourceKind::AsInserted, 0 }, L"last.woz");



        Assert::AreEqual (static_cast<int> (ComparisonSourceKind::AsInserted), static_cast<int> (b.kind));
        Assert::AreEqual (1, b.drive);
        Assert::AreEqual (static_cast<int> (ComparisonSourceKind::ImageFile), static_cast<int> (file.kind));
        Assert::AreEqual (std::wstring (L"last.woz"), file.path);
        Assert::IsFalse  (CompareDialog::IsComplete ({ ComparisonSourceKind::ImageFile, 0 }));
    }
};
