#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Ui/DiskInspector/FindBar.h"
#include "Ui/DiskInspector/FindSession.h"
#include "Ui/DiskInspector/InspectorTables.h"
#include "Ui/DiskInspector/NibbleSections.h"
#include "Shell/InspectorStatusPublisher.h"
#include "InspectorTrackBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTablesTests
//
//  The Findings tab (FR-048, FR-049): disk order, sorting, filtering and
//  category counts; the Tracks tab (FR-047): every quarter track, with the
//  quarter tracks that share a record; and the Fields tab (FR-042).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorTablesTests)
{
public:

    //  A DSK with track 5 replaced: volume 17 instead of 254, and sector 3's
    //  data checksum broken. Without the whole disk, track 5 is the only
    //  track with data.
    static void AnalyzePlanted (DiskAnalysis & out, const DecodeSettings & settings = DecodeSettings::MakeStandard(), bool isWholeDisk = true)
    {
        vector<Byte>           sectors (NibbleFormat::kImageByteSize, 0);
        DiskImage                                        image;
        InspectorTrackBuilder                            odd;
        std::array<Byte, DiskFieldFormat::kSectorBytes>  bytes = {};
        int                                              s     = 0;



        if (isWholeDisk)
        {
            AssertSucceeded (Nibblizer::NibblizeDsk (sectors, image));
        }

        odd.AppendSync (48);

        for (s = 0; s < 16; s++)
        {
            InspectorTrackBuilder::FillPattern (s, bytes);
            odd.AppendAddressField (DiskFieldKind::Sixteen, 17, 5, static_cast<Byte> (s));
            odd.AppendSync         (6);
            odd.AppendDataField    (DiskFieldKind::Sixteen, bytes, s == 3);
            odd.AppendSync         (20);
        }

        odd.PadToCells (NibbleFormat::kTrackBitCapacity);
        odd.PackBits (image.GetTrackBitsForWrite (5));
        image.SetTrackBitCount (5, odd.GetCellCount());

        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 1, "planted.dsk", 0, false), settings, out);
    }



    //  The analysis is built once for the class. Each test copies it.
    static const DiskAnalysis & GetPlanted()
    {
        static DiskAnalysis  s_analysis;
        static bool          s_isBuilt  = false;



        if (!s_isBuilt)
        {
            AnalyzePlanted (s_analysis);
            s_isBuilt = true;
        }

        return s_analysis;
    }



    TEST_CLASS_INITIALIZE (BuildSharedInput)
    {
        (void) GetPlanted();
    }



    TEST_METHOD (FindingsComeInDiskOrderWithCounts)
    {
        DiskAnalysis      analysis;
        vector<TableRow>  rows;



        analysis = GetPlanted();
        rows = InspectorTables::BuildFindings (analysis, InspectorTables::GetAllCategories(), -1, false);

        Assert::AreEqual (analysis.findings.size(), rows.size());
        Assert::AreEqual (17, static_cast<int> (rows.size()), L"16 volume findings and one checksum");

        //  The most severe first, and in disk order within a severity.
        for (size_t i = 1; i < rows.size(); i++)
        {
            Assert::IsTrue (rows[i - 1].severity > rows[i].severity || (rows[i - 1].severity == rows[i].severity && rows[i - 1].quarterTrack <= rows[i].quarterTrack));
        }

        Assert::AreEqual (17, InspectorTables::CountCategories (analysis)[static_cast<int> (FindingCategory::Field)]);
        Assert::AreEqual (std::wstring (L"Severity"), InspectorTables::GetFindingColumns()[0]);
        Assert::AreEqual (std::wstring (L"Finding"),  InspectorTables::GetFindingColumns()[1]);
        Assert::AreEqual (std::wstring (L"5"), rows[0].cells[3]);
    }



    TEST_METHOD (FindingsFilterByCategoryAndSortByColumn)
    {
        DiskAnalysis      analysis;
        vector<TableRow>  rows;



        analysis = GetPlanted();

        rows = InspectorTables::BuildFindings (analysis, 1u << static_cast<int> (FindingCategory::Track), -1, false);
        Assert::AreEqual (static_cast<size_t> (0), rows.size(), L"no track findings on this disk");

        rows = InspectorTables::BuildFindings (analysis, InspectorTables::GetAllCategories(), 4, true);
        Assert::AreEqual (std::wstring (L"$F"), rows[0].cells[4], L"sectors sort by their hex value, highest first");
        Assert::AreEqual (std::wstring (L"$0"), rows.back().cells[4]);
    }



    TEST_METHOD (AlignedFindingsShareALineWhenBothImagesHaveThem)
    {
        auto  make = [] (const std::wstring & text, int finding)
        {
            TableRow  row;

            row.cells   = { L"Error", text, L"Sector", L"17", L"$3", L"100" };
            row.finding = finding;
            return row;
        };

        vector<TableRow>  a = { make (L"bad checksum", 0), make (L"only in a", 1), make (L"missing sector", 2) };
        vector<TableRow>  b = { make (L"bad checksum", 0), make (L"missing sector", 1), make (L"only in b", 2) };



        a[2].cells[5] = L"900";
        InspectorTables::AlignFindings (a, b);

        Assert::AreEqual (size_t (4), a.size());
        Assert::AreEqual (a.size(), b.size());
        Assert::AreEqual (std::wstring (L"bad checksum"),   b[0].cells[1]);
        Assert::AreEqual (std::wstring (L"only in a"),      a[1].cells[1]);
        Assert::AreEqual (-1,                               b[1].finding, L"a blank row across from a finding only A has");
        Assert::AreEqual (std::wstring (L"missing sector"), b[2].cells[1], L"the cell doesn't keep a finding from pairing");
        Assert::AreEqual (-1,                               a[3].finding);
        Assert::AreEqual (std::wstring (L"only in b"),      b[3].cells[1]);
    }



    TEST_METHOD (EachFindingHasASeverity)
    {
        struct Case { FindingCategory category; FindingKind kind; FindingWeight weight; FindingSeverity severity; };

        const Case  cases[] =
        {
            { FindingCategory::FileSystem, FindingKind::FileOwnedMarkedFree,   FindingWeight::Damage,  FindingSeverity::Error   },
            { FindingCategory::FileSystem, FindingKind::Dos33NextTrackOffDisk, FindingWeight::Suspect, FindingSeverity::Info    },
            { FindingCategory::FileSystem, FindingKind::FileAllocatedUnowned,  FindingWeight::Note,    FindingSeverity::Info    },
            { FindingCategory::Sector,     FindingKind::DataChecksumFailed,    FindingWeight::Note,    FindingSeverity::Error   },
            { FindingCategory::ImageFile,  FindingKind::ChecksumMismatch,      FindingWeight::Note,    FindingSeverity::Error   },
            { FindingCategory::Field,      FindingKind::VolumeDiffers,         FindingWeight::Note,    FindingSeverity::Warning },
            { FindingCategory::Protection, FindingKind::ThirteenSectorFields,  FindingWeight::Note,    FindingSeverity::Info    },
        };



        for (const Case & c : cases)
        {
            Finding  finding;

            finding.category = c.category;
            finding.kind     = c.kind;
            finding.weight   = c.weight;

            Assert::IsTrue (FindingFormatter::GetSeverity (finding) == c.severity, FindingFormatter::FormatSeverity (c.severity).c_str());
        }
    }



    TEST_METHOD (TracksListEveryQuarterTrackAndTheirSharing)
    {
        DiskAnalysis      analysis;
        vector<TableRow>  rows;



        analysis = GetPlanted();
        rows = InspectorTables::BuildTracks (analysis);

        Assert::AreEqual (static_cast<size_t> (DiskImage::kQuarterTrackCount), rows.size());
        Assert::AreEqual (std::wstring (L"17.25"), rows[69].cells[0]);
        Assert::AreEqual (std::wstring (L"Bit track"), rows[68].cells[1]);
        Assert::AreEqual (InspectorFormat::FormatQuarterTrackList (analysis.entries[68].sharesWith), rows[68].cells[2]);
        Assert::AreEqual (std::wstring (L"15 of 16"), rows[20].cells[4], L"track 5 has one bad sector");
        Assert::AreEqual (std::wstring (L"Beyond the head's reach"), rows[DiskImage::kQuarterTrackCount - 1].cells[14]);
        Assert::IsFalse (InspectorTables::IsAlignmentNoteShown (analysis), L"no note for a DSK");
    }



    //  In Casso the drive's counts mark each written record's quarter tracks
    //  and each quarter track's read visits (FR-047).
    TEST_METHOD (TracksMarkWrittenRecordsAndNibblesRead)
    {
        DiskAnalysis          analysis;
        DriveHeadState        drive;
        vector<TableRow>      rows;
        vector<std::wstring>  names    = InspectorTables::GetTrackColumns();
        size_t            columns = static_cast<size_t> (std::find (names.begin(), names.end(), L"Nibbles read") - names.begin()) + 1;



        analysis = GetPlanted();
        drive.recordWriteCounts.assign (analysis.tracks.size(), 0);
        drive.recordWriteCounts[analysis.entries[68].slot] = 3;
        drive.nibblesTaken[0]  = 1;
        drive.nibblesTaken[68] = 12;

        rows = InspectorTables::BuildTracks (analysis, nullptr, nullptr, nullptr, &drive);

        Assert::AreEqual (names.size(), rows[0].cells.size(), L"a cell for each column");
        Assert::AreEqual (std::wstring (L"Written"), rows[68].cells[columns - 2], L"track 17's record was written");
        Assert::AreEqual (std::wstring (L"Written"), rows[69].cells[columns - 2], L"and so was each quarter track that shares it");
        Assert::AreEqual (std::wstring(),           rows[0].cells[columns - 2]);
        Assert::AreEqual (std::wstring (L"12"),      rows[68].cells[columns - 1], L"the nibbles read there");
        Assert::AreEqual (std::wstring (L"1"),       rows[0].cells[columns - 1]);
        Assert::AreEqual (std::wstring(),           rows[4].cells[columns - 1], L"a quarter track never read");

        rows = InspectorTables::BuildTracks (analysis);
        Assert::AreEqual (std::wstring(), rows[68].cells[columns - 2], L"no marks without the drive");
    }



    TEST_METHOD (FieldsListEachAddressFieldWithItsDataField)
    {
        DiskAnalysis      analysis;
        vector<TableRow>  rows;



        analysis = GetPlanted();
        rows = InspectorTables::BuildFields (analysis, 20);

        Assert::AreEqual (static_cast<size_t> (16), rows.size());
        Assert::AreEqual (std::wstring (L"$3"),  rows[3].cells[2]);
        Assert::AreEqual (std::wstring (L"17"),  rows[3].cells[3]);
        Assert::AreEqual (std::wstring (L"D5 AA 96 / DE AA EB"), rows[3].cells[5]);
        Assert::IsTrue   (rows[3].cells[9].find (L"computed") != std::wstring::npos, L"the broken checksum shows both values");
        Assert::IsTrue   (rows[2].cells[9].ends_with (L" good"));
        Assert::AreEqual (3, rows[3].sectorIndex);
        Assert::AreEqual (std::wstring (L"6-and-2"), rows[3].cells[10]);
    }



    //  The Nibbles view's sections cover every nibble in order: the sync
    //  runs, and each field with its sector and facts (FR-041, FR-042).
    TEST_METHOD (NibbleSectionsCoverTheTrackInFieldAndSyncOrder)
    {
        DiskAnalysis           analysis;
        vector<NibbleSection>  sections;
        int                    next      = 0;
        int                    addresses = 0;
        int                    datas     = 0;



        analysis = GetPlanted();
        sections = NibbleSections::Build (analysis, 20);

        Assert::IsFalse  (sections.empty());
        Assert::IsTrue   (sections[0].kind == NibbleSectionKind::Sync, L"the track starts with its sync run");
        Assert::IsTrue   (sections[0].facts.find (L"self-sync FF") != std::wstring::npos);
        Assert::IsTrue   (sections[1].kind == NibbleSectionKind::Address);
        Assert::AreEqual (std::wstring (L"Address field \x00B7 sector $0"), sections[1].title);
        Assert::IsTrue   (sections[1].facts.starts_with (L"volume 17"));
        Assert::IsTrue   (sections[1].details.find (L"Address marks: D5 AA 96 / DE AA EB") != std::wstring::npos, L"the tooltip has the Fields columns");
        Assert::IsTrue   (sections[1].facts.starts_with (sections[1].values), L"a field's values are its facts less its place");
        Assert::IsTrue   (sections[1].values.find (L"cell") == std::wstring::npos);

        for (const NibbleSection & section : sections)
        {
            Assert::AreEqual (next, section.firstNibble, L"no gaps or overlaps");
            next      += section.count;
            addresses += (section.kind == NibbleSectionKind::Address) ? 1 : 0;
            datas     += (section.kind == NibbleSectionKind::Data) ? 1 : 0;

            if (section.kind == NibbleSectionKind::Data && section.sectorIndex == 3)
            {
                Assert::IsTrue (section.facts.find (L"checksum bad") != std::wstring::npos, L"sector 3's data checksum is broken");
            }
        }

        Assert::AreEqual (static_cast<int> (analysis.tracks[analysis.entries[20].slot]->framed.nibbles.size()), next);
        Assert::AreEqual (16, addresses);
        Assert::AreEqual (16, datas);
    }



    TEST_METHOD (AChecksumTurnedOffShowsAsNotChecked)
    {
        DiskAnalysis      analysis;
        DecodeSettings    settings;
        DecodeRange       range;
        vector<TableRow>  rows;



        range.checks.isDataChecksumOn = false;
        settings.AddRange (range);
        AnalyzePlanted (analysis, settings, false);
        rows = InspectorTables::BuildFields (analysis, 20);

        Assert::IsTrue   (rows[3].cells[9].starts_with (L"Not checked ($") && rows[3].cells[9].find (L", computed $") != std::wstring::npos, L"both values still show");
        Assert::IsTrue   (rows[3].cells[6].ends_with (L" good"), L"the address checksum is still checked");
    }



    TEST_METHOD (FindResultsListEachHitWithItsSectorAndField)
    {
        DiskAnalysis       analysis;
        DiskSearchQuery    query;
        vector<SearchHit>  hits;
        vector<TableRow>   rows;



        analysis = GetPlanted();

        query.text = L"D5 AA 96";
        hits       = InspectorSearch::Find (analysis, 20, query);
        rows       = InspectorTables::BuildSearchHits (hits, &analysis, nullptr);

        Assert::AreEqual (static_cast<size_t> (16), rows.size(), L"one address prolog per sector");
        Assert::AreEqual (std::wstring (L"5"),       rows[3].cells[0]);
        Assert::AreEqual (std::wstring (L"$3"),      rows[3].cells[1]);
        Assert::AreEqual (std::wstring (L"Address"), rows[3].cells[2]);
        Assert::IsTrue   (rows[3].cells[3].starts_with (L"Nibble $"));
        Assert::AreEqual (3, rows[3].finding, L"a row indicates its hit's index");

        query.text = L"D5 AA AD";
        rows       = InspectorTables::BuildSearchHits (InspectorSearch::Find (analysis, 20, query), &analysis, nullptr);

        Assert::AreEqual (static_cast<size_t> (16), rows.size());
        Assert::AreEqual (std::wstring (L"Data"), rows[0].cells[2]);
    }



    TEST_METHOD (FindResultsPlaceASectorDataHitAtItsByte)
    {
        DiskAnalysis      analysis;
        SearchHit         hit;
        vector<TableRow>  rows;



        analysis = GetPlanted();

        hit.quarterTrack = 20;
        hit.track        = analysis.tracks[analysis.entries[20].slot].get();
        hit.sectorIndex  = 2;
        hit.offset       = 0x2C;
        hit.length       = 3;
        rows             = InspectorTables::BuildSearchHits ({ hit }, &analysis, nullptr);

        Assert::AreEqual (std::wstring (L"$2"),        rows[0].cells[1]);
        Assert::AreEqual (std::wstring (L"Data"),      rows[0].cells[2]);
        Assert::AreEqual (std::wstring (L"Byte $2C"),  rows[0].cells[3]);
    }



    TEST_METHOD (FindMarksJoinRunsAndWrapAtTheIndex)
    {
        vector<FindMarks::Run>  runs = { { 10, 3 }, { 5, 2 }, { 12, 4 }, { 7, 1 }, { 98, 4 } };



        FindMarks::Merge (runs);

        Assert::AreEqual (static_cast<size_t> (3), runs.size(), L"runs that touch or overlap are joined");
        Assert::AreEqual (5,  runs[0].first);
        Assert::AreEqual (3,  runs[0].count);
        Assert::AreEqual (10, runs[1].first);
        Assert::AreEqual (6,  runs[1].count);

        Assert::IsTrue  (FindMarks::IsInRuns (runs, 100, 15));
        Assert::IsFalse (FindMarks::IsInRuns (runs, 100, 16));
        Assert::IsFalse (FindMarks::IsInRuns (runs, 100, 9));
        Assert::IsTrue  (FindMarks::IsInRuns (runs, 100, 1),  L"the last run passes the index");
        Assert::IsFalse (FindMarks::IsInRuns (runs, 100, 2));
        Assert::IsFalse (FindMarks::IsInRuns (runs, 0, 1),    L"byte runs do not wrap");
    }



    TEST_METHOD (FindMarksCountHitsAndPlaceSectorBytes)
    {
        DiskAnalysis           analysis;
        DiskSearchQuery        query;
        FindMarks              marks;
        SearchHit              hit;
        const TrackAnalysis  * track    = nullptr;
        int                    first    = 0;
        int                    count    = 0;



        analysis = GetPlanted();
        track = analysis.tracks[analysis.entries[20].slot].get();

        query.text = L"D5 AA 96";
        marks.Build (InspectorSearch::Find (analysis, 20, query), nullptr, query.text);

        Assert::AreEqual (16, marks.GetTrackHits (track));
        Assert::AreEqual (1,  marks.GetSectorHits (track, 3));
        Assert::IsTrue   (marks.IsNibbleMarked (track, track->fields[track->sectors[3].addressField].firstNibble));
        Assert::IsFalse  (marks.IsNibbleMarked (track, track->fields[track->sectors[3].dataField].bodyNibble));
        Assert::AreEqual (std::wstring (L"16"), InspectorTables::BuildTracks (analysis, &marks)[20].cells[12], L"the Tracks tab counts the hits");
        Assert::AreEqual (std::wstring(),       InspectorTables::BuildTracks (analysis, &marks)[16].cells[12]);

        first = track->fields[track->sectors[3].addressField].firstNibble;
        Assert::IsTrue   (marks.IsRangeMarked (track, first - 5, 6),  L"a spot that ends on a hit's first nibble");
        Assert::IsTrue   (marks.IsRangeMarked (track, first + 2, 10), L"a spot that starts on a hit's last nibble");
        Assert::IsFalse  (marks.IsRangeMarked (track, first + 3, 10));
        Assert::AreEqual (std::wstring (L"A match for the search \"D5 AA 96\""),   marks.FormatHitLine (1));
        Assert::AreEqual (std::wstring (L"3 matches for the search \"D5 AA 96\""), marks.FormatHitLine (3));

        hit.quarterTrack = 20;
        hit.track        = track;
        hit.sectorIndex  = 2;
        hit.offset       = 0x2C;
        hit.length       = 3;

        Assert::IsTrue   (FindMarks::GetNibbles (hit, first, count));
        Assert::AreEqual (track->fields[track->sectors[2].dataField].bodyNibble + 86 + 0x2C, first, L"6-and-2 bytes follow 86 auxiliary nibbles");
        Assert::AreEqual (3, count);

        marks.Build ({ hit }, nullptr, L"x");

        Assert::IsTrue   (marks.IsByteMarked (track, 2, 0x2E));
        Assert::IsFalse  (marks.IsByteMarked (track, 2, 0x2F));
        Assert::IsFalse  (marks.IsByteMarked (track, 3, 0x2C));
        Assert::AreEqual (1, marks.GetSectorHits (track, 2));
        Assert::IsTrue   (marks.IsNibbleMarked (track, first + 2));
    }


    TEST_METHOD (FindAddsTheSecondImagesHitsMarkedAsItsOwn)
    {
        DiskAnalysis     analysis;
        DiskAnalysis     second;
        FindSession      find;
        DiskSearchQuery  query;



        analysis   = GetPlanted();
        second     = GetPlanted();
        query.text = L"D5 AA 96";

        Assert::IsTrue (find.Run (analysis, 20, query, false));
        find.AddSecondImage (second);

        Assert::AreEqual (32, find.GetCount(), L"the current track's hits in each image");
        Assert::AreEqual (0, find.GetHits()[0].image);
        Assert::AreEqual (1, find.GetHits()[16].image, L"the second image's after the first's");
        Assert::AreEqual (static_cast<size_t> (32), find.GetCurrentHits (analysis, &second).size());
        Assert::AreEqual (static_cast<size_t> (16), find.GetCurrentHits (analysis).size(), L"without the second image, its hits are left out");

        find.Run (analysis, 20, query, false);
        find.SetSecondImage();
        Assert::AreEqual (1, find.GetHits()[0].image, L"a search of the second image alone");
    }


    TEST_METHOD (FindBarQueriesDifferInEveryField)
    {
        DiskSearchQuery  a;
        DiskSearchQuery  b;



        a.text = L"D5 AA";
        b      = a;
        Assert::IsTrue (FindBar::IsSame (a, b));

        b.kind = SearchKind::SectorHex;
        Assert::IsFalse (FindBar::IsSame (a, b));

        b = a;
        b.isWholeDisk = !a.isWholeDisk;
        Assert::IsFalse (FindBar::IsSame (a, b));

        b = a;
        b.isAnyBitOffset = !a.isAnyBitOffset;
        Assert::IsFalse (FindBar::IsSame (a, b));

        b = a;
        b.text = L"D5 AB";
        Assert::IsFalse (FindBar::IsSame (a, b));

        Assert::IsTrue (FindBar::GetHint (SearchKind::Nibbles).find (L"D5 AA 96") != std::wstring::npos);
        Assert::IsTrue  (FindBar::GetPatternError (SearchKind::Nibbles, L"").empty());
        Assert::IsTrue  (FindBar::GetPatternError (SearchKind::Nibbles, L"D").empty(), L"an incomplete pair isn't an error");
        Assert::IsTrue  (FindBar::GetPatternError (SearchKind::Nibbles, L"D5 A").empty());
        Assert::IsFalse (FindBar::GetPatternError (SearchKind::Nibbles, L"Z").empty());
        Assert::IsFalse (FindBar::GetPatternError (SearchKind::SectorText, L"\x263A").empty());
        Assert::IsTrue (FindBar::GetHint (SearchKind::SectorText).find (L"high bit") != std::wstring::npos);
    }


    TEST_METHOD (AFindSessionStepsAroundItsHits)
    {
        DiskAnalysis     analysis;
        FindSession      find;
        DiskSearchQuery  query;



        analysis = GetPlanted();
        query.text = L"D5 AA 96";

        Assert::IsTrue   (find.Run (analysis, 20, query, false));
        Assert::AreEqual (16, find.GetCount());
        Assert::AreEqual (-1, find.GetIndex(), L"nothing selected until a step");
        Assert::AreEqual (0,  find.Step (1));
        Assert::AreEqual (15, find.Step (-1), L"back from the first wraps to the last");
        Assert::AreEqual (0,  find.Step (1),  L"on from the last wraps to the first");
        Assert::IsTrue   (find.Choose (7));
        Assert::IsFalse  (find.Choose (16));
        Assert::AreEqual (7,  find.GetIndex());

        query.text = L"D5 G";
        Assert::IsFalse  (find.Run (analysis, 20, query, false), L"a pattern that cannot be read");
        Assert::IsTrue   (find.IsEmpty());
        Assert::AreEqual (-1, find.Step (1));

        query.text.clear();
        Assert::IsTrue   (find.Run (analysis, 20, query, false), L"an empty pattern is no error");
        Assert::IsTrue   (find.IsEmpty());
    }



    TEST_METHOD (AFindSessionRepeatsAPartialSearchAndDropsOutOfDateHits)
    {
        DiskAnalysis     analysis;
        FindSession      find;
        DiskSearchQuery  query;
        int              slot     = 0;



        analysis = GetPlanted();
        query.text = L"D5 AA 96";

        Assert::IsTrue  (find.Run (analysis, 20, query, true));
        Assert::IsFalse (find.IsRepeatDue (true),  L"not while the analysis is still running");
        Assert::IsTrue  (find.IsRepeatDue (false), L"once it is done");

        (void) find.Step (1);
        (void) find.Step (1);
        find.Repeat (analysis, false);
        Assert::AreEqual (1, find.GetIndex(), L"the selected hit's place is kept");
        Assert::IsFalse  (find.IsRepeatDue (false));

        //  The record analyzed again: a new analysis object for the slot.
        slot = analysis.entries[20].slot;
        analysis.tracks[slot] = std::make_shared<const TrackAnalysis> (*analysis.tracks[slot]);

        Assert::AreEqual (16, find.GetCount());
        Assert::IsTrue   (find.GetCurrentHits (analysis).empty(), L"every hit was on the record analyzed again");
    }
};