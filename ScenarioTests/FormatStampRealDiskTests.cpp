#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "ParallelRun.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/DecodeSettings.h"
#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampBuilder.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/WozMetadata.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FormatStampRealDiskTests
//
//  Real disk images read with no stamp, with the stamp Casso builds for them,
//  and with a stamp whose marks are wrong on every track. A stamp may only
//  add sectors; a wrong one must change nothing.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FormatStampRealDiskTests)
{
public:

    static constexpr const char *  s_kImages[] =
    {
        "CassoExplorer/dos33.dsk",
        "CiderPress/woz/dos32master_2.woz",
        "CiderPress/rdos/rdos3-rss-save.woz",
        "CiderPress/rdos/rdos32-shiloh-save.woz",
        "CiderPress/rdos/rdos33-rw2000-save.woz",
    };

    static constexpr Byte  kWrongFirst = 0xDA;



    struct Read
    {
        vector<Byte>        sectors;
        SectorDecodeReport  report;
        size_t              sectorBytes = 0;
        int                 perTrack    = 0;
    };



    static void ReadImage (const DiskImage & image, Read & outRead)
    {
        if (ThirteenSectorCodec::IsThirteenSector (image))
        {
            ThirteenSectorCodec::Denibblize (image, outRead.sectors, outRead.report);
            outRead.perTrack = ThirteenSectorCodec::kSectorsPerTrack;
        }
        else
        {
            Denibblizer::Denibblize (image, DiskFormat::Dsk, outRead.sectors, outRead.report);
            outRead.perTrack = 16;
        }

        outRead.sectorBytes = ThirteenSectorCodec::kSectorByteSize;
    }



    static HRESULT LoadImage (const char * name, const vector<Byte> & bytes, DiskImage & outImage)
    {
        return std::string_view (name).ends_with (".dsk") ? Nibblizer::NibblizeDsk (bytes, outImage) : WozLoader::Load (bytes, outImage);
    }



    static HRESULT SetStamp (DiskImage & image, const FormatStamp & stamp)
    {
        WozMetadata  meta = image.GetWozMetadata();
        HRESULT      hr   = FormatStampChunk::SetStamp (meta, stamp);



        image.SetWozMetadata (meta);

        return hr;
    }



    static FormatStamp BuildStamp (const DiskImage & image)
    {
        FormatStamp  stamp;



        FormatStampBuilder::Build (*DiskCopy::MakeFromImage (image, 1, "real.woz", 0, false), DecodeSettings::MakeStandard(), StampSource::Inspector, nullptr, "2026-11-23T00:00:00Z", stamp);

        return stamp;
    }



    //  Every sector the plain read verified reads the same with the stamp.
    static bool IsNoWorse (const Read & plain, const Read & stamped)
    {
        for (int track = 0; track < plain.report.GetTrackCount(); track++)
        {
            Word  plainCoverage = plain.report.GetCoverage (track);

            if ((plainCoverage & stamped.report.GetCoverage (track)) != plainCoverage)
            {
                return false;
            }

            for (int sector = 0; sector < plain.perTrack; sector++)
            {
                size_t  at = ((size_t) track * plain.perTrack + sector) * plain.sectorBytes;

                if ((plainCoverage & (1 << sector)) != 0 && !std::equal (plain.sectors.begin() + (ptrdiff_t) at, plain.sectors.begin() + (ptrdiff_t) (at + plain.sectorBytes), stamped.sectors.begin() + (ptrdiff_t) at))
                {
                    return false;
                }
            }
        }

        return true;
    }



    static bool IsSame (const Read & plain, const Read & wrong)
    {
        bool  isSame = plain.sectors == wrong.sectors;



        for (int track = 0; track < plain.report.GetTrackCount(); track++)
        {
            isSame = isSame && plain.report.GetOutcome (track) == wrong.report.GetOutcome (track);
        }

        return isSame;
    }



    static int CountSectors (const Read & read)
    {
        int  sectors = 0;



        for (int track = 0; track < read.report.GetTrackCount(); track++)
        {
            sectors += std::popcount (read.report.GetCoverage (track));
        }

        return sectors;
    }



    //  What is wrong with the image's reads, or empty.
    static std::string CheckImage (const char * name, const vector<Byte> & bytes)
    {
        DiskImage    image;
        Read         plain;
        Read         stamped;
        Read         wrong;
        FormatStamp  stamp;
        std::string  failures;
        size_t       changed  = 0;
        HRESULT      hr       = LoadImage (name, bytes, image);



        if (FAILED (hr))
        {
            return "not loaded\n";
        }

        ReadImage (image, plain);
        stamp = BuildStamp (image);

        hr    = SetStamp (image, stamp);

        failures += CountSectors (plain) > 0 ? "" : "no sector reads with no stamp\n";
        failures += SUCCEEDED (hr)           ? "" : "its stamp isn't set\n";

        ReadImage (image, stamped);
        failures += IsNoWorse (plain, stamped) ? "" : "a sector is lost or different with its stamp\n";

        for (StampTrack & track : stamp.tracks)
        {
            for (vector<Byte> & prolog : track.addressPrologs) { prolog[0] = kWrongFirst; changed++; }
            for (vector<Byte> & prolog : track.dataPrologs)    { prolog[0] = kWrongFirst; changed++; }
        }

        hr = SetStamp (image, stamp);

        failures += changed > 0    ? "" : "its stamp has no marks\n";
        failures += SUCCEEDED (hr) ? "" : "the wrong stamp isn't set\n";

        ReadImage (image, wrong);
        failures += IsSame (plain, wrong) ? "" : "a sector or track is different with a wrong stamp\n";

        return failures;
    }



    TEST_METHOD (EveryImage_ReadsNoWorseWithItsStamp_AndTheSameWithAWrongOne)
    {
        static constexpr size_t  kImages = std::size (s_kImages);

        FixtureProvider                        fixtures;
        std::array<vector<Byte>, kImages>      bytes;
        std::array<std::string, kImages>       failures;



        for (size_t i = 0; i < kImages; i++)
        {
            AssertSucceeded (fixtures.OpenFixture (s_kImages[i], bytes[i]), TextEncoding::Utf8ToWide (std::format ("{} is missing. Run scripts/FetchCiderPressTestFiles.ps1.", s_kImages[i])).c_str());
        }

        ParallelRun::ForEach (kImages, [&] (size_t i) { failures[i] = CheckImage (s_kImages[i], bytes[i]); });

        for (size_t i = 0; i < kImages; i++)
        {
            Assert::IsTrue (failures[i].empty(), TextEncoding::Utf8ToWide (std::format ("{}: {}", s_kImages[i], failures[i])).c_str());
        }
    }
};
