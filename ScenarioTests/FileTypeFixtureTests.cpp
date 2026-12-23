#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "ParallelRun.h"
#include "ThreadCpuTime.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "FileTypes/FileFormatTable.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FileTypeFixtureTests
//
//  Every file on the fixture disks identified, decoded and exported; each
//  identified file must decode, and decode within half a second of CPU time
//  at up to 64 KB, and a file of an import row must come back from its conversion
//  to the same conversion. A missing disk is a failure:
//  scripts/FetchCiderPressTestFiles.ps1 and scripts/FetchAsimovSamples.ps1
//  fetch the ones that aren't in the repository.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FileTypeFixtureTests)
{
public:

#ifdef __SANITIZE_ADDRESS__
    static constexpr double  kDecodeLimitMs = 2000.0;
#else
    static constexpr double  kDecodeLimitMs = 500.0;
#endif


    struct Image
    {
        const char *          name       = nullptr;
        std::vector<Byte>     bytes;
        std::set<FileFormat>  formats;
        std::string           log;
        std::string           failures;
        size_t                decoded    = 0;
        size_t                roundTrips = 0;
    };


    //  Each conversion written to the folder CASSO_FILETYPE_EXPORT has, when
    //  it is set, for a look at what the decoders draw.
    static void Export (const DecodedFile & decoded, const std::string & path, FileFormat format)
    {
        wchar_t            folder[MAX_PATH] = {};
        std::vector<Byte>  bytes;
        std::wstring       name;
        HRESULT            hr               = S_OK;



        if (GetEnvironmentVariableW (L"CASSO_FILETYPE_EXPORT", folder, MAX_PATH) == 0)
        {
            return;
        }

        hr = FileFormatTable::Export (decoded, bytes);

        if (FAILED (hr))
        {
            return;
        }

        name = TextEncoding::Utf8ToWide (path);
        std::replace (name.begin(), name.end(), L'/', L'_');

        std::ofstream  out (std::filesystem::path (folder) / (name + FileFormatTable::GetSuffix (format)), std::ios::binary);

        out.write ((const char *) bytes.data(), (std::streamsize) bytes.size());
    }


    //  A conversion put through its row's importer must be the file on the
    //  disk, byte for byte, and must decode to the same conversion.
    static void RoundTrip (const DecodedFile & decoded, FileFormat format, const FileEntry & entry, VolumeKind kind, const std::vector<Byte> & original, const std::string & path, std::string & outFailures, size_t & outRoundTrips)
    {
        std::vector<Byte>  first;
        std::vector<Byte>  second;
        FilePayload        imported;
        DecodedFile        again;
        FileFacts          facts = FileFacts::From (entry, kind);
        std::wstring       error;
        HRESULT            hr    = FileFormatTable::Export (decoded, first);



        if (FAILED (hr))
        {
            outFailures += std::format ("{}: no export for the round trip\n", path);
            return;
        }

        hr = FileFormatTable::Import (format, kind, first, imported, error);

        if (FAILED (hr))
        {
            outFailures += std::format ("{}: import failed: {}\n", path, TextEncoding::WideToUtf8 (error));
            return;
        }

        //  A Pascal textfile's first two blocks are the Editor's environment,
        //  its margins and dates, which the text doesn't contain, and its pages
        //  are packed as the Editor packed them; the conversion must come back
        //  the same, but the bytes can't.
        if (format != FileFormat::PascalText && imported.bytes != original)
        {
            outFailures += std::format ("{}: the imported file is not the file on the disk\n", path);
            return;
        }

        hr = FileFormatTable::Decode (format, imported.bytes, facts, DecodeOptions(), again, error);

        if (SUCCEEDED (hr))
        {
            hr = FileFormatTable::Export (again, second);
        }

        if (FAILED (hr) || first != second)
        {
            outFailures += std::format ("{}: the imported file is not the conversion it was made from\n", path);
            return;
        }

        outRoundTrips++;
    }


    static bool HasImport (FileFormat format)
    {
        for (const FileFormatTable::Row & row : FileFormatTable::GetRows())
        {
            if (row.format == format)
            {
                return row.import != nullptr;
            }
        }

        return false;
    }


    static void Walk (IVolume & volume, VolumeKind kind, const std::string & directory, Image & ioImage)
    {
        VolumeListing  listing;
        HRESULT        hr = directory.empty() ? volume.Enumerate (listing) : volume.EnumerateDirectory (FilePath::Parse (directory), listing);



        if (FAILED (hr))
        {
            ioImage.failures += std::format ("{}: folder \"{}\" not listed ({:08X})\n", ioImage.name, directory, (uint32_t) hr);
            return;
        }

        for (const FileEntry & entry : listing.entries)
        {
            std::string   path   = directory.empty() ? entry.name : directory + "/" + entry.name;
            FilePayload   payload;
            DecodedFile   decoded;
            FileFormat    format = FileFormat::None;
            FileFacts     facts;
            std::wstring  error;
            double        start  = 0.0;
            double        took   = 0.0;

            if (entry.isDirectory)
            {
                Walk (volume, kind, path, ioImage);
                continue;
            }

            hr = volume.Read (FilePath::Parse (path), payload);

            //  The Merlin Pro disk's catalog has several lines of dashes with
            //  the same name, and a repeated name can't be read by path.
            if (hr == HRESULT_FROM_WIN32 (ERROR_DUP_NAME))
            {
                continue;
            }

            if (FAILED (hr))
            {
                ioImage.failures += std::format ("{}: {} not read ({:08X})\n", ioImage.name, path, (uint32_t) hr);
                continue;
            }

            format = FileFormatTable::Identify (entry, kind, payload.bytes);

            if (format == FileFormat::None)
            {
                continue;
            }

            facts              = FileFacts::From (entry, kind);
            facts.resourceFork = payload.resourceFork;

            start = ThreadCpuTime::GetMs();
            hr    = FileFormatTable::Decode (format, payload.bytes, facts, DecodeOptions(), decoded, error);
            took  = ThreadCpuTime::GetMs() - start;

            ioImage.log += std::format ("{} -> {} {}\n", path, (int) format, SUCCEEDED (hr) ? "ok" : TextEncoding::WideToUtf8 (error));

            if (FAILED (hr))
            {
                ioImage.failures += std::format ("{}: {}\n", path, TextEncoding::WideToUtf8 (error));
                continue;
            }

            if (payload.bytes.size() <= 65536 && took > kDecodeLimitMs)
            {
                ioImage.failures += std::format ("{}: took {:.1f} ms of CPU time\n", path, took);
            }

            Export (decoded, path, format);
            ioImage.formats.insert (format);
            ioImage.decoded++;

            if (HasImport (format))
            {
                RoundTrip (decoded, format, entry, kind, payload.bytes, path, ioImage.failures, ioImage.roundTrips);
            }
        }
    }


    static void CheckImage (Image & ioImage)
    {
        std::vector<Byte>         sectors;
        SectorDecodeReport        report;
        std::unique_ptr<IVolume>  volume;
        VolumeKind                kind = VolumeKind::Unknown;
        std::string               leaf = std::filesystem::path (ioImage.name).filename().string();
        HRESULT                   hr   = VolumeImage::Load (ioImage.bytes, leaf, sectors, report);



        if (SUCCEEDED (hr))
        {
            kind   = VolumeImage::DetectFilesystem (sectors);
            volume = VolumeImage::CreateVolume (kind, sectors);
        }

        if (volume == nullptr)
        {
            ioImage.failures = std::format ("{}: no volume ({:08X})\n", ioImage.name, (uint32_t) hr);
            return;
        }

        ioImage.log = std::format ("{}:\n", ioImage.name);
        Walk (*volume, kind, std::string(), ioImage);

        if (ioImage.decoded == 0)
        {
            ioImage.failures += std::format ("{}: no file decoded\n", ioImage.name);
        }
    }


    TEST_METHOD (TestFiles_EveryIdentifiedFileDecodes)
    {
        static const char * const  kImages[] =
        {
            "CiderPress/fileconv/test-files.sdk",
            "CiderPress/fileconv/dos-files.do.gz",
            "Disks/Merlin-proDos2.23.dsk",
            "Disks/Merlin-proProdos2.33-a.dsk",
            "Disks/Merlin-proProdos2.33-b.dsk",
            "CassoExplorer/dos33.dsk",
            "CassoExplorer/prodos.po",
            "CiderPress/pascal/Apple Pascal1.po",
            "CiderPress/pascal/Apple Pascal 1.3.po.gz",
            "CiderPress/gutenberg/gjr-data.do",
            "Asimov/productivity/spreadsheet/Visicalc Home and Office Companion disk 1.dsk",
        };

        FixtureProvider       fixtures;
        std::vector<Image>    images (std::size (kImages));
        std::set<FileFormat>  formats;
        std::string           log;
        std::string           failures;
        std::string           missing;
        size_t                decoded    = 0;
        size_t                roundTrips = 0;



        for (size_t i = 0; i < images.size(); i++)
        {
            images[i].name = kImages[i];
            AssertSucceeded (fixtures.OpenFixture (kImages[i], images[i].bytes),
                             TextEncoding::Utf8ToWide (std::format ("{} is missing. Run scripts/FetchCiderPressTestFiles.ps1 and scripts/FetchAsimovSamples.ps1.", kImages[i])).c_str());
        }

        ParallelRun::ForEach (images.size(), [&images] (size_t i) { CheckImage (images[i]); });

        for (const Image & image : images)
        {
            log        += image.log;
            failures   += image.failures;
            decoded    += image.decoded;
            roundTrips += image.roundTrips;
            formats.insert (image.formats.begin(), image.formats.end());
        }

        for (const FileFormatTable::Row & row : FileFormatTable::GetRows())
        {
            if (!formats.contains (row.format))
            {
                missing += std::format ("  {} ({})\n", (int) row.format, TextEncoding::WideToUtf8 (row.suffix));
            }
        }

        Logger::WriteMessage (log.c_str());
        Logger::WriteMessage (std::format ("Decoded {} files, {} through an import and back\n", decoded, roundTrips).c_str());
        Logger::WriteMessage (std::format ("Formats with no fixture:\n{}", missing).c_str());
        Assert::IsTrue (failures.empty(), TextEncoding::Utf8ToWide (failures).c_str());
        Assert::IsTrue (decoded > 0,      L"Files were decoded");
        Assert::IsTrue (roundTrips > 0,   L"Files were put through an import and back");
    }
};