#include "Pch.h"

#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "InspectorTrackBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AddressDecoderTests
//
//  Each 4-and-4 pair of an address field decodes to its volume, track,
//  sector or checksum, and is marked wrong when it differs from the record's
//  track or the disk's volume.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AddressDecoderTests)
{
public:

    using SectorBytes = std::array<Byte, DiskFieldFormat::kSectorBytes>;



    static TrackAnalysis Analyze (Byte volume, Byte trackOnDisk, Byte sector, int physicalTrack)
    {
        InspectorTrackBuilder  builder;
        TrackAnalysis          analysis;
        TrackContext           context;
        SectorBytes            bytes = {};



        builder.AppendSync         (20);
        builder.AppendAddressField (DiskFieldKind::Sixteen, volume, trackOnDisk, sector);
        builder.AppendSync         (6);
        builder.AppendDataField    (DiskFieldKind::Sixteen, bytes, false);
        builder.AppendSync         (20);

        context.physicalTrack = physicalTrack;
        TrackAnalyzer::Analyze (*builder.MakeBitCopy(), context, DecodeSettings::MakeStandard(), analysis);

        return analysis;
    }



    static int AddressBody (const TrackAnalysis & analysis)
    {
        for (const LocatedField & field : analysis.fields)
        {
            if (field.role == FieldRole::Address)
            {
                return field.bodyNibble;
            }
        }

        Assert::Fail (L"no address field");
        return -1;
    }



    TEST_METHOD (EachPairDecodesToItsPart)
    {
        TrackAnalysis  analysis = Analyze (254, 5, 0x0C, 5);
        int            body     = AddressBody (analysis);
        AddressPart    part;



        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, body + 1, part));
        Assert::IsTrue (part.kind == AddressPartKind::Volume);
        Assert::AreEqual (body, part.firstNibble);
        Assert::AreEqual (static_cast<Byte> (254), part.value);
        Assert::IsFalse (part.isWrong);

        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, body + 2, part));
        Assert::IsTrue (part.kind == AddressPartKind::Track);
        Assert::AreEqual (L"Track 5", part.label.c_str());
        Assert::IsFalse (part.isWrong);

        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, body + 5, part));
        Assert::IsTrue (part.kind == AddressPartKind::Sector);
        Assert::AreEqual (L"Sector $C", part.label.c_str());

        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, body + 6, part));
        Assert::IsTrue (part.kind == AddressPartKind::Checksum);
        Assert::IsFalse (part.isWrong);

        Assert::IsFalse (AddressDecoder::FindPart (analysis, 254, body + 8, part), L"the epilogue has no part");
        Assert::IsFalse (AddressDecoder::FindPart (analysis, 254, 0, part), L"sync has no part");
    }



    TEST_METHOD (ATrackOtherThanTheRecordsIsWrong)
    {
        TrackAnalysis  analysis = Analyze (254, 4, 0, 5);
        AddressPart    part;



        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, AddressBody (analysis) + 2, part));
        Assert::IsTrue (part.isWrong);
        Assert::AreEqual (L"Track 4, on track 5", part.detail.c_str());
    }



    TEST_METHOD (AVolumeOtherThanTheDisksIsWrong)
    {
        TrackAnalysis  analysis = Analyze (1, 5, 0, 5);
        AddressPart    part;



        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, AddressBody (analysis), part));
        Assert::IsTrue (part.isWrong);
        Assert::IsTrue (AddressDecoder::FindPart (analysis, -1, AddressBody (analysis), part));
        Assert::IsFalse (part.isWrong, L"with no common volume, any volume passes");
    }



    TEST_METHOD (ASectorPastTheLastIsWrong)
    {
        TrackAnalysis  analysis = Analyze (254, 5, 0x10, 5);
        AddressPart    part;



        Assert::IsTrue (AddressDecoder::FindPart (analysis, 254, AddressBody (analysis) + 4, part));
        Assert::IsTrue (part.kind == AddressPartKind::Sector);
        Assert::IsTrue (part.isWrong);
    }
};
