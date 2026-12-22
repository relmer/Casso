#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/Rw18Format.h"
#include "Devices/Disk/Inspector/DiskAnalysis.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Devices/Disk/Inspector/Repair/FileSystemCheck.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18RealDiskTests
//
//  Both sides of Prince of Persia, which Broderbund shipped in RW18: every
//  RW18 track has its six sectors with good checksums, and each side has one
//  ID nibble. The images are not in the repository. They are read from the
//  folder in CASSO_RW18_DISKS, or else from Apple II Disks\References\Prince
//  of Persia under Downloads, and a missing image fails its case. READ-ONLY.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Rw18RealDiskTests)
{
public:

    static constexpr int  kTracks = 35;



    static std::filesystem::path GetFolder()
    {
        std::filesystem::path  folder;
        PWSTR                  downloads        = nullptr;
        wchar_t                chosen[MAX_PATH] = {};
        DWORD                  length           = GetEnvironmentVariableW (L"CASSO_RW18_DISKS", chosen, MAX_PATH);
        HRESULT                hr               = S_OK;



        if (length > 0 && length < MAX_PATH)
        {
            folder = chosen;
        }
        else
        {
            hr = SHGetKnownFolderPath (FOLDERID_Downloads, 0, nullptr, &downloads);

            if (SUCCEEDED (hr))
            {
                folder = std::filesystem::path (downloads) / L"Apple II Disks" / L"References" / L"Prince of Persia";
            }

            CoTaskMemFree (downloads);
        }

        return folder;
    }



    static void AnalyzeSide (const wchar_t * fileName, DiskAnalysis & out)
    {
        std::filesystem::path  path   = GetFolder() / fileName;
        std::ifstream          file (path, std::ios::binary);
        bool                   isOpen = file.is_open();
        vector<Byte>           bytes;
        std::wstring           reason;
        HRESULT                hr     = S_OK;



        Assert::IsTrue (isOpen, (L"This case needs " + path.wstring() + L". Set CASSO_RW18_DISKS to the folder that has it.").c_str());

        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        Assert::IsFalse (bytes.empty(), path.c_str());

        hr = FileSystemCheck::Analyze (bytes, TextEncoding::WideToUtf8 (fileName), out, reason);
        Assert::IsTrue (SUCCEEDED (hr), reason.c_str());
    }



    //  Every whole track from firstRw18 on is RW18 with six good sectors, and
    //  the disk has no finding about an RW18 field or sector.
    static void AssertRw18 (const DiskAnalysis & analysis, int firstRw18, int id)
    {
        int           tracks = kTracks - firstRw18;
        std::wstring  bad;
        int           t      = 0;



        for (t = firstRw18; t < kTracks; t++)
        {
            const QuarterTrackEntry &  entry = analysis.entries[t * DiskImage::kQuarterTracksPerWholeTrack];

            Assert::IsTrue (entry.trackClass == TrackClass::Rw18, std::format (L"track {} is RW18", t).c_str());
            Assert::AreEqual (Rw18Format::kSectors, entry.rw18Found, std::format (L"track {} has six sectors", t).c_str());
            Assert::AreEqual (Rw18Format::kSectors, entry.rw18Good,  std::format (L"track {} has six good sectors", t).c_str());
        }

        for (const Finding & f : analysis.findings)
        {
            switch (f.kind)
            {
                case FindingKind::Rw18ChecksumFailed:
                case FindingKind::Rw18NibblesOutsideTable:
                case FindingKind::Rw18SectorsMissing:
                case FindingKind::Rw18IdDiffers:
                case FindingKind::AddressChecksumFailed:
                case FindingKind::AddressTrackDiffers:
                case FindingKind::AddressWithoutData:
                case FindingKind::SectorRepeated:
                case FindingKind::SectorNumberOutOfRange:
                    bad += FindingFormatter::Format (f) + L"\n";
                    break;

                default:
                    break;
            }
        }

        Assert::IsTrue (bad.empty(), bad.c_str());
        Assert::AreEqual (tracks,                        analysis.summary.rw18Tracks);
        Assert::AreEqual (tracks * Rw18Format::kSectors, analysis.summary.rw18Found);
        Assert::AreEqual (tracks * Rw18Format::kSectors, analysis.summary.rw18Good);
        Assert::AreEqual (id,                            analysis.summary.commonRw18Id);
        Assert::AreEqual (0,                             analysis.summary.nonstandardTracks);
        Assert::IsTrue (analysis.verdict != FileSystemVerdict::Bad);
    }



    TEST_METHOD (SideAHasASixteenSectorTrackZeroAndThirtyFourGoodRw18Tracks)
    {
        DiskAnalysis  analysis;



        AnalyzeSide (L"Prince of Persia side A.woz", analysis);

        Assert::IsTrue (analysis.entries[0].trackClass == TrackClass::Sixteen);
        Assert::IsTrue (analysis.summary.format == DiskFormatClass::Sixteen);
        AssertRw18 (analysis, 1, 0xA9);
    }



    TEST_METHOD (SideBHasThirtyFiveGoodRw18Tracks)
    {
        DiskAnalysis  analysis;



        AnalyzeSide (L"Prince of Persia side B.woz", analysis);

        Assert::IsTrue (analysis.summary.format == DiskFormatClass::Rw18);
        AssertRw18 (analysis, 0, 0xAD);
    }
};
