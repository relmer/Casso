#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "InspectorTrackBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTextTests
//
//  The words the views show, against the spec's quoted examples: the
//  summary chips and when they hide (FR-018), the track header (FR-032), the
//  sector row's tooltips and empty texts (FR-039), and the Sector data header
//  and its empty states (FR-040).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorTextTests)
{
public:

    static void AnalyzeDsk (DiskAnalysis & out)
    {
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        DiskImage     image;



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, image));
        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 7, "test", 0, false), DecodeSettings::MakeStandard(), out);
    }



    //  The analysis is built once for the class. Each test copies it.
    static const DiskAnalysis & GetDsk()
    {
        static DiskAnalysis  s_analysis;
        static bool          s_isBuilt  = false;



        if (!s_isBuilt)
        {
            AnalyzeDsk (s_analysis);
            s_isBuilt = true;
        }

        return s_analysis;
    }



    TEST_CLASS_INITIALIZE (BuildSharedInput)
    {
        (void) GetDsk();
    }



    TEST_METHOD (ChipsShowTheSummaryAndHideZeroCounts)
    {
        DiskSummary          summary;
        vector<SummaryChip>  chips;



        summary.format         = DiskFormatClass::Sixteen;
        summary.tracksWithData = 35;
        summary.sectorsGood    = 1559;
        summary.sectorsFound   = 1560;
        summary.badSectors     = 1;
        summary.commonVolume   = 254;

        chips = InspectorText::BuildChips (summary);

        Assert::AreEqual (static_cast<size_t> (5), chips.size(), L"no nonstandard, unformatted, flux or damaged chips");
        Assert::AreEqual (std::wstring (L"16-sector"),                    chips[0].text);
        Assert::AreEqual (std::wstring (L"35 tracks with data"),          chips[1].text);
        Assert::AreEqual (std::wstring (L"1,559 of 1,560 sectors good"),  chips[2].text);
        Assert::IsTrue   (chips[2].isBad, L"the sectors-good chip takes the bad color when a sector is bad");
        Assert::AreEqual (std::wstring (L"1 bad sector"),                 chips[3].text);
        Assert::AreEqual (std::wstring (L"Volume 254"),                   chips[4].text);

        summary              = DiskSummary();
        summary.format       = DiskFormatClass::Nonstandard;
        summary.commonVolume = 254;
        summary.nonstandardTracks = 2;
        chips = InspectorText::BuildChips (summary);

        Assert::AreEqual (static_cast<size_t> (2), chips.size(), L"no volume chip without standard sectors");
        Assert::AreEqual (std::wstring (L"2 nonstandard tracks"), chips[1].text);
    }



    TEST_METHOD (TheFileSystemChipIsFirst)
    {
        static constexpr MapFileSystem  kSystems[] = { MapFileSystem::Dos33, MapFileSystem::ProDos, MapFileSystem::Pascal, MapFileSystem::Cpm };
        static constexpr LPCWSTR        kNames[]   = { L"DOS 3.3", L"ProDOS", L"Apple Pascal", L"CP/M" };

        for (size_t i = 0; i < std::size (kSystems); i++)
        {
            vector<FileMap>      maps (1);
            vector<SummaryChip>  chips = { { SummaryChipKind::Format, L"16-sector", false }, { SummaryChipKind::TracksWithData, L"35 tracks with data", false } };



            maps[0].fileSystem = kSystems[i];
            InspectorText::AddFileSystemChip (maps, BootSectorKind::Other, chips);

            Assert::AreEqual (static_cast<size_t> (3), chips.size());
            Assert::IsTrue   (chips[0].kind == SummaryChipKind::FileSystemName);
            Assert::AreEqual (std::wstring (kNames[i]), chips[0].text);
        }
    }



    TEST_METHOD (TheFileSystemChipListsBothFileSystemsOfAHybridDisk)
    {
        vector<FileMap>      maps (2);
        vector<SummaryChip>  chips = { { SummaryChipKind::Format, L"16-sector", false } };



        maps[0].fileSystem = MapFileSystem::Dos33;
        maps[1].fileSystem = MapFileSystem::ProDos;
        InspectorText::AddFileSystemChip (maps, BootSectorKind::Other, chips);

        Assert::AreEqual (std::wstring (L"DOS 3.3 + ProDOS"), chips[0].text);
    }



    //  SOS and ProDOS have one volume format, and SOS's loader sets them
    //  apart. A disk with no file system has its machine instead.
    TEST_METHOD (AnAppleIIIDiskHasASosOrAppleIIIChip)
    {
        struct Case
        {
            MapFileSystem   fileSystem;
            BootSectorKind  bootKind;
            LPCWSTR         text;
        };

        static constexpr Case  kCases[] =
        {
            { MapFileSystem::ProDos, BootSectorKind::Sos,      L"SOS"       },
            { MapFileSystem::ProDos, BootSectorKind::AppleIII, L"ProDOS"    },
            { MapFileSystem::Dos33,  BootSectorKind::Sos,      L"DOS 3.3"   },
            { MapFileSystem::None,   BootSectorKind::Sos,      L"Apple ///" },
            { MapFileSystem::None,   BootSectorKind::AppleIII, L"Apple ///" },
        };

        for (const Case & entry : kCases)
        {
            vector<FileMap>      maps (1);
            vector<SummaryChip>  chips = { { SummaryChipKind::Format, L"16-sector", false } };



            maps[0].fileSystem = entry.fileSystem;
            InspectorText::AddFileSystemChip (maps, entry.bootKind, chips);

            Assert::AreEqual (static_cast<size_t> (2), chips.size());
            Assert::AreEqual (std::wstring (entry.text), chips[0].text);
        }
    }



    TEST_METHOD (ADiskWithNoFileSystemHasNoFileSystemChip)
    {
        vector<FileMap>      maps (1);
        vector<SummaryChip>  chips = { { SummaryChipKind::Format, L"16-sector", false } };



        InspectorText::AddFileSystemChip (maps, BootSectorKind::Other, chips);

        Assert::AreEqual (static_cast<size_t> (1), chips.size());
    }



    TEST_METHOD (TheSelectionGivesItsLengthInNibblesAndCells)
    {
        InspectorTrackBuilder  builder;
        TrackContext           context;
        TrackAnalysis          track;



        builder.AppendStandardTrack (DiskFieldKind::Sixteen, 254, 0, InspectorTrackBuilder::FillPattern);
        TrackAnalyzer::Analyze (*builder.MakeBitCopy(), context, DecodeSettings::MakeStandard(), track);

        Assert::AreEqual (std::wstring (L"3 nibbles") + L" " + s_kpszMiddleDot + L" 24 cells selected",
                          InspectorText::FormatSelection (track, track.fields[track.sectors[0].addressField].firstNibble, 3), L"an address prologue");
    }


    TEST_METHOD (TheStripReadoutIsTheCellsInView)
    {
        std::wstring  readout = InspectorText::FormatStripReadout (12400, 13016);



        Assert::AreEqual (std::wstring (L"Cells 12,400-13,016"), readout);
    }



    TEST_METHOD (OrdinalsAreEnglish)
    {
        Assert::AreEqual (std::wstring (L"1st"),  InspectorText::FormatOrdinal (1));
        Assert::AreEqual (std::wstring (L"2nd"),  InspectorText::FormatOrdinal (2));
        Assert::AreEqual (std::wstring (L"3rd"),  InspectorText::FormatOrdinal (3));
        Assert::AreEqual (std::wstring (L"6th"),  InspectorText::FormatOrdinal (6));
        Assert::AreEqual (std::wstring (L"11th"), InspectorText::FormatOrdinal (11));
        Assert::AreEqual (std::wstring (L"13th"), InspectorText::FormatOrdinal (13));
        Assert::AreEqual (std::wstring (L"21st"), InspectorText::FormatOrdinal (21));
    }



    TEST_METHOD (TheTrackHeaderGivesTheTrackAndItsCounts)
    {
        DiskAnalysis           analysis;
        const TrackAnalysis *  track    = nullptr;
        std::wstring           line;



        analysis = GetDsk();
        track = analysis.tracks[analysis.entries[68].slot].get();
        line  = InspectorText::FormatTrackLine (track);

        Assert::AreEqual (std::wstring (L"Track 17.25"), InspectorText::FormatTrackTitle (69));
        Assert::IsTrue   (line.find (L" cells \x00B7 ") != std::wstring::npos);
        Assert::IsTrue   (line.ends_with (L"16 sectors"), line.c_str());
        Assert::AreEqual (std::wstring (L"Nothing recorded on this quarter track"), InspectorText::FormatTrackLine (nullptr));
        Assert::IsTrue   (InspectorText::FormatMeasureLine (*track).starts_with (L"Longest sync "), L"no turn or cell items on a bit track");
    }



    TEST_METHOD (ASectorsTooltipGivesItsPlaceAndFields)
    {
        DiskAnalysis           analysis;
        const TrackAnalysis *  track    = nullptr;
        std::wstring           tip;



        analysis = GetDsk();
        track = analysis.tracks[analysis.entries[68].slot].get();
        tip   = InspectorText::FormatSectorTooltip (track->sectors[5], *track);

        Assert::AreEqual (std::wstring (L"Sector $5\nAddress field: volume 254, track 17"), tip);
        Assert::AreEqual (std::wstring (L"Read: 2 times\nScanned: 1,024 times"), InspectorText::FormatAccessCounts (2, 0, 1024));
        Assert::IsTrue   (InspectorText::FormatAccessCounts (0, 0, 0).empty());
    }



    TEST_METHOD (TheTitleHasThePathTheMountAndWhereTheUnsavedDotGoes)
    {
        size_t        markAt = 0;
        std::wstring  title  = InspectorText::FormatWindowTitle (L"C:\\Disks\\GAME.dsk", false, true, L"Apple //e drive 1", markAt);



        Assert::AreEqual (std::wstring (L"Disk inspector - C:\\Disks\\GAME.dsk (mounted in Apple //e drive 1)"), title);
        Assert::AreEqual (title.find (L" (mounted"), markAt, L"the dot goes after the path, before the mount");

        title = InspectorText::FormatWindowTitle (L"C:\\Disks\\GAME.dsk", true, false, L"", markAt);

        Assert::AreEqual (std::wstring (L"Disk inspector - ") + s_kpszLock + L" C:\\Disks\\GAME.dsk", title, L"a lock while write-protected, no mount once ejected");
        Assert::AreEqual (std::wstring::npos, markAt, L"no dot without unsaved changes");
    }


    TEST_METHOD (TheReadAsCpmTitleChipHasTheStatusBarChipsTextAndTip)
    {
        DxuiTitleChip  chip = InspectorText::MakeReadAsCpmTitleChip();



        Assert::AreEqual (InspectorText::MakeReadAsCpmChip().text, chip.text);
        Assert::AreEqual (std::wstring (InspectorText::kpszReadAsCpmTip), chip.tip);
        Assert::IsTrue   (chip.kind == DxuiTitleChipKind::Info, L"drawn in the accent");
    }


    TEST_METHOD (TheReadAsCpmChipIsAnInfoChip)
    {
        SummaryChip  chip = InspectorText::MakeReadAsCpmChip();



        Assert::AreEqual (std::wstring (L"Read as CP/M"), chip.text);
        Assert::IsTrue   (chip.kind == SummaryChipKind::ReadAsCpm);
        Assert::IsTrue   (chip.isInfo, L"drawn in the accent");
        Assert::IsFalse  (chip.isBad);
    }


    TEST_METHOD (TheUnsavedChangesQuestionHasTheFileName)
    {
        Assert::AreEqual (std::wstring (L"There are unsaved changes to 1 sector in GAME.dsk."),   InspectorText::FormatUnsavedChanges (1, L"sector", L"sectors", L"GAME.dsk"));
        Assert::AreEqual (std::wstring (L"There are unsaved changes to 3 blocks in Total.hdv."), InspectorText::FormatUnsavedChanges (3, L"block", L"blocks", L"Total.hdv"));
    }


    TEST_METHOD (TheStatusBandNamesWhatIsSelected)
    {
        DiskAnalysis           analysis;
        const TrackAnalysis *  track    = nullptr;



        analysis = GetDsk();
        track = analysis.tracks[analysis.entries[68].slot].get();

        Assert::AreEqual (std::wstring (L"Selected: track 17, sector $5"),                 InspectorText::FormatSelection (track, 68, 5, -1, 0, nullptr));
        Assert::AreEqual (std::wstring (L"Selected: 8 nibbles from offset $1A3 on track 17"), InspectorText::FormatSelection (track, 68, -1, 0x1A3, 8, nullptr));
        Assert::AreEqual (std::wstring (L"Selected: track 17.25"),                         InspectorText::FormatSelection (nullptr, 69, -1, -1, 0, nullptr));
    }



    TEST_METHOD (TheSectorDataHeaderAndEmptyStatesUseTheSpecsWords)
    {
        DiskAnalysis           analysis;
        const TrackAnalysis *  track    = nullptr;
        SectorHeader           header;
        QuarterTrackEntry      empty;
        QuarterTrackEntry      damaged;
        TrackAnalysis          noSectors;
        TrackAnalysis          moved;



        analysis = GetDsk();
        track  = analysis.tracks[analysis.entries[68].slot].get();
        header = InspectorText::BuildSectorHeader (track->sectors[1], *track, MapFileSystem::Dos33);

        Assert::AreEqual (std::wstring (L"Track 17, sector $1"),                  header[0][0].value);
        Assert::IsTrue   (header[0][0].badStart == std::wstring::npos,            L"the address field on track 17 has track 17");
        Assert::AreEqual (std::wstring (L"6-and-2"),                              header[0][2].value);
        Assert::AreEqual (std::wstring (s_kpszCheckMark) + L" Address",           header[1][0].value, L"the check mark comes before the check, as on the sector buttons");
        Assert::AreEqual (std::wstring (s_kpszCheckMark) + L" Data",              header[1][1].value);
        Assert::AreEqual (std::wstring (L"DOS sector"),                           header[2][0].label);
        Assert::AreEqual (std::wstring (L"$7"),                                   header[2][0].value);
        Assert::AreEqual (static_cast<size_t> (1),                                header[2].size(),   L"a DOS 3.3 disk has no ProDOS block");

        header = InspectorText::BuildSectorHeader (track->sectors[1], *track, MapFileSystem::ProDos);

        Assert::AreEqual (std::wstring (L"Block"),                                header[2][0].label);
        Assert::AreEqual (static_cast<size_t> (1),                                header[2].size(),   L"a ProDOS disk has no DOS sector");
        Assert::IsTrue   (InspectorText::BuildSectorHeader (track->sectors[1], *track, MapFileSystem::None)[2].empty(), L"a disk with no file system has neither");

        moved = *track;
        moved.fields[moved.sectors[1].addressField].track = 3;
        header = InspectorText::BuildSectorHeader (moved.sectors[1], moved, MapFileSystem::None);

        Assert::AreEqual (std::wstring (L"Track 3, sector $1"), header[0][0].value);
        Assert::AreEqual (static_cast<size_t> (0), header[0][0].badStart);
        Assert::AreEqual (std::wstring (L"Track 3"), header[0][0].value.substr (header[0][0].badStart, header[0][0].badLength), L"only the track is in the error color");

        damaged.content      = QuarterTrackContent::Damaged;
        damaged.damageReason = DamageReason::OutsideFile;
        noSectors.framed.cellCount = 100;
        empty.content = QuarterTrackContent::BitTrack;

        Assert::AreEqual (std::wstring (L"Nothing recorded on this quarter track."), InspectorText::FormatNoSectorData (QuarterTrackEntry(), nullptr));
        Assert::AreEqual (std::wstring (L"No standard sectors on this track. The Nibbles tab shows what is recorded on it."), InspectorText::FormatNoSectorData (empty, &noSectors));
        Assert::IsTrue   (InspectorText::FormatNoSectorData (damaged, nullptr).starts_with (L"This quarter track is damaged: its data lies outside the file"));
        Assert::AreEqual (std::wstring (L"No track"),                  InspectorText::FormatNoSectors (QuarterTrackEntry()));
        Assert::AreEqual (std::wstring (L"No sectors in the standard format"), InspectorText::FormatNoSectors (empty));
    }
};
