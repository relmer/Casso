#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskInspectCommand.h"
#include "Devices/Disk/Rw18Format.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Ui/DiskInspector/EditController.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "InspectorTrackBuilder.h"
#include "Rw18TestEncoder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18DecoderTests
//
//  RW18 tracks from the test encoder: the class a track gets, its six sectors
//  and their 18 pages, one finding for each planted fault at its place, no
//  finding for a rotated start or another sync length, and the disk's summary
//  and text.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Rw18DecoderTests)
{
public:

    static constexpr int  kTrack = 9;



    static TrackAnalysis Analyze (const Rw18TrackPlan & plan, const DecodeSettings & settings = DecodeSettings::MakeStandard())
    {
        InspectorTrackBuilder  builder;
        TrackAnalysis          analysis;
        TrackContext           context;



        Rw18TestEncoder::AppendTrack (builder, plan);
        context.physicalTrack = kTrack;
        TrackAnalyzer::Analyze (*builder.MakeBitCopy(), context, settings, analysis);

        return analysis;
    }



    static Rw18TrackPlan MakePlan (Rw18Fault fault = Rw18Fault::None, int faultSector = 3)
    {
        Rw18TrackPlan  plan;



        plan.track       = static_cast<Byte> (kTrack);
        plan.fault       = fault;
        plan.faultSector = faultSector;

        return plan;
    }



    static std::wstring ListFindings (const vector<Finding> & findings)
    {
        std::wstring  text;



        for (const Finding & f : findings)
        {
            text += FindingFormatter::Format (f) + L"\n";
        }

        return text;
    }



    static const AnalyzedSector & FindSector (const TrackAnalysis & analysis, int sector)
    {
        auto  at = std::find_if (analysis.sectors.begin(), analysis.sectors.end(), [sector] (const AnalyzedSector & s) { return s.sector == sector; });



        Assert::IsTrue (at != analysis.sectors.end(), L"the sector is on the track");

        return *at;
    }



    //  The one finding of a track with one planted fault.
    static const Finding & GetOnlyFinding (const TrackAnalysis & analysis, FindingKind kind)
    {
        Assert::AreEqual (static_cast<size_t> (1), analysis.findings.size(), ListFindings (analysis.findings).c_str());
        Assert::IsTrue (analysis.findings[0].kind == kind, ListFindings (analysis.findings).c_str());

        return analysis.findings[0];
    }



    static void AnalyzeDisk (const Rw18TrackPlan & plan, DiskAnalysis & out)
    {
        vector<Byte>  woz;
        DiskImage     image;



        AssertSucceeded (Rw18TestEncoder::MakeDisk (plan, woz));
        AssertSucceeded (WozLoader::Load (woz, image));
        DiskAnalyzer::Analyze (DiskCopy::MakeFromImage (image, 1, "test", 0, false), DecodeSettings::MakeStandard(), out);
    }



    TEST_METHOD (ASectorDecodesToItsThreePagesWithEveryByteValue)
    {
        TrackAnalysis          analysis = Analyze (MakePlan());
        std::array<bool, 256>  isSeen   = {};
        vector<Byte>           source;
        int                    sector   = 0;



        for (sector = 0; sector < Rw18Format::kSectors; sector++)
        {
            const AnalyzedSector &  found = FindSector (analysis, sector);
            std::span<const Byte>   bytes = analysis.fields[found.dataField].GetSectorBytes();

            Rw18TestEncoder::FillSector (kTrack, sector, source);

            Assert::AreEqual (static_cast<size_t> (Rw18Format::kSectorBytes), bytes.size());
            Assert::IsTrue (std::equal (bytes.begin(), bytes.end(), source.begin()), L"the sector's pages match what was written");

            for (Byte b : bytes)
            {
                isSeen[b] = true;
            }
        }

        Assert::IsTrue (std::all_of (isSeen.begin(), isSeen.end(), [] (bool seen) { return seen; }), L"the pages have every byte value");
    }



    TEST_METHOD (AGoodTrackIsRw18WithSixGoodSectorsAndNoFinding)
    {
        TrackAnalysis  analysis = Analyze (MakePlan());
        int            passing  = 0;



        Assert::IsTrue (analysis.trackClass == TrackClass::Rw18);
        Assert::AreEqual (6, analysis.rw18Found);
        Assert::AreEqual (6, analysis.rw18Good);
        Assert::AreEqual (0, analysis.sectorsFound, L"RW18 sectors are counted apart from standard ones");
        Assert::AreEqual (0xA9, analysis.rw18Id);
        Assert::AreEqual (static_cast<size_t> (0), analysis.findings.size(), ListFindings (analysis.findings).c_str());
        Assert::AreEqual (static_cast<size_t> (6), analysis.sectors.size());

        //  The encoder writes sector 5 first.
        for (const AnalyzedSector & s : analysis.sectors)
        {
            Assert::AreEqual (Rw18Format::kSectors - 1 - passing, static_cast<int> (s.sector), L"sectors are in passing order");
            Assert::IsTrue (s.kind == DiskFieldKind::Rw18);
            Assert::IsTrue (s.state == SectorState::Good);
            passing++;
        }
    }



    TEST_METHOD (EveryNibbleOfAnRw18FieldHasItsFieldsKind)
    {
        TrackAnalysis  analysis = Analyze (MakePlan());
        int            address  = 0;
        int            data     = 0;
        int            marks    = 0;



        for (NibbleKind kind : analysis.nibbleKinds)
        {
            address += (kind == NibbleKind::AddressField) ? 1 : 0;
            data    += (kind == NibbleKind::DataField)    ? 1 : 0;
            marks   += (kind == NibbleKind::AddressPrologue || kind == NibbleKind::AddressEpilogue || kind == NibbleKind::DataPrologue || kind == NibbleKind::DataEpilogue) ? 1 : 0;
        }

        Assert::AreEqual (Rw18Format::kSectors * Rw18Format::kAddressNibbles,     address);
        Assert::AreEqual (Rw18Format::kSectors * (Rw18Format::kBodyNibbles + 1), data, L"the body and the checksum nibble");
        Assert::AreEqual (Rw18Format::kSectors * 5,                               marks, L"D5 9D, AA, the ID nibble and D4");
    }



    TEST_METHOD (ARotatedStartAndOtherSyncLengthsProduceNoFinding)
    {
        Rw18TrackPlan  plan = MakePlan();



        for (int rotateBy : { 1, 3, 700, 2500 })
        {
            for (int sync : { 2, 5, 12 })
            {
                TrackAnalysis  analysis;

                plan.rotateBy    = rotateBy;
                plan.syncNibbles = sync;
                analysis         = Analyze (plan);

                Assert::IsTrue (analysis.trackClass == TrackClass::Rw18);
                Assert::AreEqual (6, analysis.rw18Good, std::format (L"rotated by {}, {} sync nibbles", rotateBy, sync).c_str());
                Assert::AreEqual (static_cast<size_t> (0), analysis.findings.size(), ListFindings (analysis.findings).c_str());
            }
        }
    }



    TEST_METHOD (ABadDataNibbleMakesTheSectorBadAndIsListedOnceWithItsPages)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::BadDataNibble));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::Rw18ChecksumFailed);
        std::wstring     text     = FindingFormatter::Format (finding);



        Assert::AreEqual (3, finding.sector);
        Assert::IsTrue (FindSector (analysis, 3).state == SectorState::BadData);
        Assert::AreEqual (5, analysis.rw18Good);
        Assert::AreEqual (6, analysis.rw18Found);
        Assert::IsTrue (text.find (L"pages 3, 9, and 15") != std::wstring::npos, text.c_str());
        Assert::IsTrue (FindingFormatter::GetSeverity (finding) == FindingSeverity::Error);
    }



    TEST_METHOD (ANibbleOutsideTheTableIsListedOnceWithTheByteItAffects)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::NibbleOutsideTable));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::Rw18NibblesOutsideTable);
        std::wstring     text     = FindingFormatter::Format (finding);
        int              offset   = Rw18TestEncoder::kFaultPart * Rw18Format::kPageBytes + Rw18TestEncoder::kFaultGroup;



        Assert::AreEqual (3, finding.sector);
        Assert::AreEqual (static_cast<size_t> (1), finding.byteOffsets.size(), L"a low-bits nibble affects one byte of one page");
        Assert::AreEqual (offset, finding.byteOffsets[0]);
        Assert::IsTrue (text.find (L"byte $1F of page 9") != std::wstring::npos, text.c_str());
        Assert::IsTrue (FindSector (analysis, 3).state == SectorState::BadData);
    }



    TEST_METHOD (ATopBitsNibbleOutsideTheTableAffectsOneByteOfAllThreePages)
    {
        vector<int>  bytes;



        Rw18Format::GetNibbleBytes (Rw18TestEncoder::kFaultGroup * Rw18Format::kGroupNibbles, bytes);

        Assert::AreEqual (static_cast<size_t> (3), bytes.size());
        Assert::AreEqual (Rw18TestEncoder::kFaultGroup,                               bytes[0]);
        Assert::AreEqual (Rw18TestEncoder::kFaultGroup + Rw18Format::kPageBytes,     bytes[1]);
        Assert::AreEqual (Rw18TestEncoder::kFaultGroup + 2 * Rw18Format::kPageBytes, bytes[2]);
    }



    TEST_METHOD (ABadAddressCheckValueIsListedOnceAndItsSectorIsNotMissing)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::BadAddressCheck));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::AddressChecksumFailed);



        Assert::IsTrue (finding.hasCell, L"the finding is at the address field");
        Assert::IsTrue (analysis.trackClass == TrackClass::Rw18);
        Assert::IsTrue (FindSector (analysis, 3).state == SectorState::BadAddress);
    }



    TEST_METHOD (AMissingSectorIsListedWithItsPagesAndTheOtherFiveDecode)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::MissingSector));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::Rw18SectorsMissing);
        std::wstring     text     = FindingFormatter::Format (finding);



        Assert::AreEqual (static_cast<size_t> (1), finding.sectors.size());
        Assert::AreEqual (3, finding.sectors[0]);
        Assert::AreEqual (5, analysis.rw18Found);
        Assert::AreEqual (5, analysis.rw18Good);
        Assert::IsTrue (text.find (L"pages 3, 9, and 15") != std::wstring::npos, text.c_str());
    }



    TEST_METHOD (ARepeatedSectorIsListedOnce)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::RepeatedSector));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::SectorRepeated);



        Assert::AreEqual (3, finding.value);
        Assert::AreEqual (2, finding.value2);
        Assert::AreEqual (7, analysis.rw18Good);
    }



    TEST_METHOD (ATrackNumberThatDiffersIsAFindingAndTheSectorStillDecodes)
    {
        TrackAnalysis    analysis = Analyze (MakePlan (Rw18Fault::WrongTrackNumber));
        const Finding &  finding  = GetOnlyFinding (analysis, FindingKind::AddressTrackDiffers);



        Assert::AreEqual (kTrack + 1, finding.value);
        Assert::AreEqual (kTrack,     finding.value2);
        Assert::IsTrue (FindSector (analysis, 3).state == SectorState::Good);
        Assert::AreEqual (6, analysis.rw18Good);
    }



    TEST_METHOD (AStandardTrackHasNoRw18Field)
    {
        InspectorTrackBuilder  builder;
        TrackAnalysis          analysis;
        TrackContext           context;



        builder.AppendStandardTrack (DiskFieldKind::Sixteen, 254, kTrack, InspectorTrackBuilder::FillPattern);
        context.physicalTrack = kTrack;
        TrackAnalyzer::Analyze (*builder.MakeBitCopy(), context, DecodeSettings::MakeStandard(), analysis);

        Assert::IsTrue (analysis.trackClass == TrackClass::Sixteen);
        Assert::IsFalse (analysis.hasRw18);
        Assert::AreEqual (0, analysis.rw18Found);
        Assert::IsTrue (std::none_of (analysis.fields.begin(), analysis.fields.end(), [] (const LocatedField & f) { return f.kind == DiskFieldKind::Rw18; }));
    }



    TEST_METHOD (WithTheDecoderOffAnRw18TrackIsNonstandard)
    {
        DecodeSettings  settings;
        DecodeRange     range;
        TrackAnalysis   analysis;



        range.checks.isRw18On = false;
        settings.AddRange (range);
        analysis = Analyze (MakePlan(), settings);

        Assert::IsFalse (settings.IsStandard());
        Assert::IsTrue (analysis.trackClass == TrackClass::Nonstandard);
        Assert::AreEqual (static_cast<size_t> (0), analysis.sectors.size());
    }



    TEST_METHOD (AnRw18SectorCannotBeEdited)
    {
        TrackAnalysis  analysis = Analyze (MakePlan());



        Assert::IsTrue (analysis.sectors[0].editBlock == EditBlock::CustomFormat);
        Assert::AreEqual (std::wstring (L"Custom track format"), EditController::GetUneditableReason (analysis, 0));
    }



    TEST_METHOD (TheTrackLineAndSectorHeaderHaveTheFormatAndTheIdNibble)
    {
        TrackAnalysis  analysis = Analyze (MakePlan());
        std::wstring   line     = InspectorText::FormatTrackLine (&analysis);
        SectorHeader   header   = InspectorText::BuildSectorHeader (FindSector (analysis, 3), analysis, MapFileSystem::None);
        std::wstring   all;



        for (const auto & items : header)
        {
            for (const HeaderItem & item : items)
            {
                all += item.label + L"=" + item.value + L";";
            }
        }

        Assert::IsTrue (line.find (L"6 RW18 sectors") != std::wstring::npos, line.c_str());
        Assert::IsTrue (line.find (L"ID nibble $A9")  != std::wstring::npos, line.c_str());
        Assert::IsTrue (all.find (L"=RW18;")              != std::wstring::npos, all.c_str());
        Assert::IsTrue (all.find (L"ID nibble=$A9;")      != std::wstring::npos, all.c_str());
        Assert::IsTrue (all.find (L"Pages=3, 9, and 15;") != std::wstring::npos, all.c_str());
        Assert::IsTrue (all.find (L"Volume")              == std::wstring::npos, L"an RW18 address field has no volume");
        Assert::AreEqual (std::wstring (L"Sector $03, page 9"), InspectorText::FormatRw18PageLabel (3, 1, false));
    }



    TEST_METHOD (ADiskWithAStandardTrackZeroAndRw18TracksHasBothAndNoFinding)
    {
        DiskAnalysis         analysis;
        vector<SummaryChip>  chips;
        int                  rw18Classes = 0;



        AnalyzeDisk (Rw18TrackPlan(), analysis);
        chips = InspectorText::BuildChips (analysis.summary);

        for (int qt = 0; qt < DiskImage::kQuarterTrackCount; qt += DiskImage::kQuarterTracksPerWholeTrack)
        {
            rw18Classes += (analysis.entries[qt].trackClass == TrackClass::Rw18) ? 1 : 0;
        }

        Assert::AreEqual (static_cast<size_t> (0), analysis.findings.size(), ListFindings (analysis.findings).c_str());
        Assert::IsTrue (analysis.entries[0].trackClass == TrackClass::Sixteen);
        Assert::AreEqual (34, rw18Classes);
        Assert::IsTrue (analysis.summary.format == DiskFormatClass::Sixteen);
        Assert::AreEqual (34,     analysis.summary.rw18Tracks);
        Assert::AreEqual (34 * 6, analysis.summary.rw18Found);
        Assert::AreEqual (34 * 6, analysis.summary.rw18Good);
        Assert::AreEqual (16,     analysis.summary.sectorsFound);
        Assert::AreEqual (0,      analysis.summary.nonstandardTracks);
        Assert::AreEqual (0xA9,   analysis.summary.commonRw18Id);
        Assert::AreEqual (static_cast<int> (Rw18TestEncoder::kVolume), analysis.summary.commonVolume, L"RW18 address fields have no volume");
        Assert::AreEqual (std::wstring (L"16-sector and RW18"), chips[0].text);
        Assert::IsTrue (DiskInspectCommand::FormatSummary (analysis).rfind ("16-sector and RW18, ", 0) == 0, L"the command line has the same format text");
        Assert::IsTrue (std::any_of (chips.begin(), chips.end(), [] (const SummaryChip & c) { return c.text == L"204 of 204 RW18 sectors good"; }));
        Assert::IsTrue (std::all_of (analysis.fileMaps.begin(), analysis.fileMaps.end(), [] (const FileMap & m) { return m.fileSystem == MapFileSystem::None; }), L"no file system is found");
    }



    TEST_METHOD (AnIdNibbleThatDiffersFromTheDisksIsListedOnce)
    {
        DiskAnalysis   analysis;
        Rw18TrackPlan  plan;
        std::wstring   text;



        plan.track       = 20;
        plan.fault       = Rw18Fault::WrongId;
        plan.faultSector = 2;
        AnalyzeDisk (plan, analysis);

        Assert::AreEqual (static_cast<size_t> (1), analysis.findings.size(), ListFindings (analysis.findings).c_str());
        Assert::IsTrue (analysis.findings[0].kind == FindingKind::Rw18IdDiffers);
        Assert::AreEqual (static_cast<int> (Rw18TestEncoder::kWrongId), analysis.findings[0].value);
        Assert::AreEqual (0xA9, analysis.findings[0].value2);
        Assert::AreEqual (34 * 6, analysis.summary.rw18Good, L"the sector decodes");

        text = FindingFormatter::Format (analysis.findings[0]);
        Assert::IsTrue (text.find (L"AD") != std::wstring::npos && text.find (L"A9") != std::wstring::npos, text.c_str());
    }



    TEST_METHOD (ADiskOfRw18TracksAloneIsRw18)
    {
        DiskSummary  summary;



        summary.format     = DiskFormatClass::Rw18;
        summary.rw18Tracks = 35;

        Assert::AreEqual (std::wstring (L"RW18"), InspectorText::BuildChips (summary)[0].text);
    }
};
