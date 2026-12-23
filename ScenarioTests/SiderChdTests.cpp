#include "Pch.h"

#include "EhmTestHelper.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Chd/ChdDiskFile.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/Win32DiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdTests
//
//  The Sider reference images as MAME CHD files. chdman makes a CHD file of
//  each image with each codec, and Casso reads it back byte for byte with the
//  same partitions. A CHD file Casso writes passes chdman's verify, and
//  chdman extracts the bytes Casso wrote. A missing image or chdman is a
//  failure. Every chdman run is stopped after 10 minutes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderChdTests)
{
public:

    static constexpr DWORD  kChdmanTimeoutMs = 10 * 60 * 1000;


    //  chdman.exe from MAME's folder under the user's programs.
    static std::wstring RequireChdman()
    {
        wchar_t       local[MAX_PATH] = {};
        std::wstring  chdman;



        GetEnvironmentVariableW (L"LOCALAPPDATA", local, MAX_PATH);
        chdman = std::wstring (local) + L"\\Programs\\MAME\\chdman.exe";

        Assert::IsTrue (fs::exists (chdman), (chdman + L" is missing. Install MAME there.").c_str());

        return chdman;
    }


    static fs::path RequireImage (const char * file)
    {
        fs::path  image = fs::path (__FILE__).parent_path() / "Fixtures" / "Sider" / file;



        Assert::IsTrue (fs::exists (image), (image.wstring() + L" is missing. Run scripts/MakeSiderReferenceImages.ps1.").c_str());

        return image;
    }


    //  chdman run to completion, or stopped when it runs past the limit.
    static DWORD RunChdman (const std::wstring & chdman, const std::wstring & arguments)
    {
        std::wstring         command  = L"\"" + chdman + L"\" " + arguments;
        STARTUPINFOW         startup  = { sizeof (startup) };
        PROCESS_INFORMATION  process  = {};
        BOOL                 started  = FALSE;
        DWORD                wait     = 0;
        DWORD                exitCode = 0;



        started = CreateProcessW (nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
        Assert::IsTrue (started != FALSE, L"chdman.exe did not start");

        wait = WaitForSingleObject (process.hProcess, kChdmanTimeoutMs);

        if (wait != WAIT_OBJECT_0)
        {
            TerminateProcess (process.hProcess, 1);
            WaitForSingleObject (process.hProcess, INFINITE);
        }

        GetExitCodeProcess (process.hProcess, &exitCode);
        CloseHandle (process.hThread);
        CloseHandle (process.hProcess);

        Assert::AreEqual ((DWORD) WAIT_OBJECT_0, wait, (L"chdman ran past 10 minutes: " + arguments).c_str());

        return exitCode;
    }


    static std::vector<std::string> ListSteps (const std::vector<Byte> & bytes, const std::string & name)
    {
        std::vector<PartitionEntry>  entries;
        std::vector<std::string>     steps;
        PartitionLayoutKind          kind = PartitionLayoutKind::None;



        AssertSucceeded (PartitionAccess::List (bytes, name, kind, entries));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);

        for (const PartitionEntry & entry : entries)
        {
            steps.push_back (entry.step);
        }

        return steps;
    }


    //  chdman makes a CHD file of the image with each codec choice; each
    //  unpacks to the image's bytes and lists the image's partitions.
    static void ExpectChdmanFilesRead (const char * file, int heads)
    {
        static constexpr std::array<const wchar_t *, 7>  kCodecs = { L"", L" -c zlib", L" -c zstd", L" -c lzma", L" -c huff", L" -c flac", L" -c none" };

        fs::path                  image  = RequireImage (file);
        std::wstring              chdman = RequireChdman();
        fs::path                  folder = fs::temp_directory_path() / std::format ("CassoSiderChd-{}", file);
        Win32DiskFileIo           disk;
        std::vector<Byte>         raw;
        std::vector<std::string>  rawSteps;



        fs::remove_all (folder);
        fs::create_directories (folder);

        AssertSucceeded (disk.ReadAllBytes (image.string(), raw));
        rawSteps = ListSteps (raw, "drive.sider");

        for (const wchar_t * codec : kCodecs)
        {
            fs::path           chd = folder / std::format (L"drive{}.chd", codec[0] == L'\0' ? L"-default" : codec + 3);
            std::vector<Byte>  bytes;
            std::vector<Byte>  drive;
            std::string        error;
            std::wstring       arguments = std::format (L"createhd -i \"{}\" -o \"{}\" -chs 612,{},32 -ss 256{} -f", image.wstring(), chd.wstring(), heads, codec);

            Assert::AreEqual ((DWORD) 0, RunChdman (chdman, arguments), arguments.c_str());

            AssertSucceeded (disk.ReadAllBytes (chd.string(), bytes));
            AssertSucceeded (ChdDiskFile::Unpack (bytes, drive, error));

            Assert::IsTrue (drive == raw, chd.wstring().c_str());
            Assert::IsTrue (ListSteps (bytes, chd.string()) == rawSteps, chd.wstring().c_str());
        }

        fs::remove_all (folder);
    }


    TEST_METHOD (ChdmanFilesOfTheDefaultImage_ReadByteIdentical)
    {
        ExpectChdmanFilesRead ("default.raw", 4);
    }


    TEST_METHOD (ChdmanFilesOfThe10MbImage_ReadByteIdentical)
    {
        ExpectChdmanFilesRead ("default-10mb.raw", 2);
    }


    //  A ProDOS hard disk that chdman makes into a CHD file with 512-byte
    //  sectors and zstd opens in Casso Explorer as the ProDOS volume, and a
    //  file written into it is in the disk chdman extracts.
    TEST_METHOD (ChdmanFileOfAProDosDisk_OpensAsTheVolume)
    {
        static constexpr size_t  kBlocks = 65535;

        std::wstring            chdman  = RequireChdman();
        fs::path                folder  = fs::temp_directory_path() / "CassoProDosChd";
        fs::path                hdv     = folder / "volume.hdv";
        fs::path                chd     = folder / "volume.chd";
        fs::path                raw     = folder / "extracted.hdv";
        Win32DiskFileIo         disk;
        std::vector<Byte>       volume (kBlocks * 512, 0);
        std::vector<Byte>       written;
        std::vector<Byte>       extracted;
        std::vector<Byte>       unpacked;
        std::string             error;
        VolumeListing           listing;
        VolumeKind              kind    = VolumeKind::Unknown;
        FilePayload             payload;
        FilePayload             back;
        DiskOperations::Result  result;



        fs::remove_all (folder);
        fs::create_directories (folder);

        AssertSucceeded (ProDosSkeleton::Write (volume, "BIGDISK"));
        AssertSucceeded (disk.WriteAllBytes (hdv.string(), volume));

        Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"createhd -i \"{}\" -o \"{}\" -c zstd -f", hdv.wstring(), chd.wstring())), L"chdman createhd");

        payload.bytes.assign (5000, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        {
            ContainerDiskFileIo  io (disk);
            DiskOperations       ops (io);

            result = ops.List (chd.string(), listing, kind);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
            Assert::IsTrue (kind == VolumeKind::ProDos);

            result = ops.WritePayload (chd.string(), "CASSO", payload);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

            result = ops.Read (chd.string(), "CASSO", back);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
            Assert::IsTrue (payload.bytes == back.bytes);
        }

        AssertSucceeded (disk.ReadAllBytes (chd.string(), written));
        AssertSucceeded (ChdDiskFile::CheckBlocks (written, "Apple Hard Disk 20SC", error));
        AssertSucceeded (ChdDiskFile::Unpack (written, unpacked, error));

        Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"verify -i \"{}\"", chd.wstring())), L"chdman verify");
        Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"extracthd -i \"{}\" -o \"{}\" -f", chd.wstring(), raw.wstring())), L"chdman extracthd");

        AssertSucceeded (disk.ReadAllBytes (raw.string(), extracted));
        Assert::IsTrue (extracted == unpacked);

        fs::remove_all (folder);
    }


    //  A file is written into /HARD1 of a CHD file through Casso Explorer's
    //  disk operations. chdman verifies the CHD file Casso wrote, and the
    //  drive chdman extracts from it is the drive Casso reads.
    TEST_METHOD (CassoWrittenChd_PassesChdmanVerifyAndExtracts)
    {
        fs::path                     image   = RequireImage ("default.raw");
        std::wstring                 chdman  = RequireChdman();
        fs::path                     folder  = fs::temp_directory_path() / "CassoSiderChdWritten";
        fs::path                     chd     = folder / "drive.chd";
        fs::path                     raw     = folder / "extracted.raw";
        Win32DiskFileIo              disk;
        std::vector<Byte>            bytes;
        std::vector<Byte>            packed;
        std::vector<Byte>            written;
        std::vector<Byte>            drive;
        std::vector<Byte>            extracted;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind    = PartitionLayoutKind::None;
        FilePayload                  payload;
        FilePayload                  back;
        std::string                  error;
        std::string                  hard1;
        DiskOperations::Result       result;



        fs::remove_all (folder);
        fs::create_directories (folder);

        AssertSucceeded (disk.ReadAllBytes (image.string(), bytes));
        AssertSucceeded (ChdDiskFile::Pack ({}, bytes, packed, error));
        AssertSucceeded (disk.WriteAllBytes (chd.string(), packed));

        AssertSucceeded (PartitionAccess::List (packed, chd.string(), kind, entries));

        for (const PartitionEntry & entry : entries)
        {
            if (entry.partition.volumeKind == VolumeKind::ProDos && entry.volumeName == "HARD1")
            {
                hard1 = chd.string() + ContainerPath::kPathSeparator + entry.step;
            }
        }

        Assert::IsFalse (hard1.empty(), L"The drive has /HARD1");

        payload.bytes.resize (20480);

        for (size_t i = 0; i < payload.bytes.size(); i++)
        {
            payload.bytes[i] = (Byte) (i * 7 + i / 256);
        }

        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        {
            ContainerDiskFileIo  io (disk);
            DiskOperations       ops (io);

            result = ops.WritePayload (hard1, "CASSO", payload);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

            result = ops.Read (hard1, "CASSO", back);
            Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
            Assert::IsTrue (payload.bytes == back.bytes);
        }

        AssertSucceeded (disk.ReadAllBytes (chd.string(), written));
        AssertSucceeded (ChdDiskFile::Unpack (written, drive, error));
        Assert::IsFalse (drive == bytes, L"The write changed the drive");

        Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"verify -i \"{}\"", chd.wstring())), L"chdman verify");
        Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"extracthd -i \"{}\" -o \"{}\" -f", chd.wstring(), raw.wstring())), L"chdman extracthd");

        AssertSucceeded (disk.ReadAllBytes (raw.string(), extracted));
        Assert::IsTrue (extracted == drive, L"chdman extracts the drive Casso wrote");

        fs::remove_all (folder);
    }
};
