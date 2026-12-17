#include "Pch.h"

#include "EhmTestHelper.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/BlockDevice/XebecS1410.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Chd/ChdDiskFile.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/Win32DiskFileIo.h"
#include "Shell/MachineRefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdTests
//
//  The Sider reference images as MAME CHD files. chdman makes a CHD file of
//  each image with each codec, and Casso reads it back byte for byte with the
//  same partitions. A CHD file Casso writes passes chdman's verify, and
//  chdman extracts the bytes Casso wrote. Each test is skipped when chdman
//  or the images are absent. Every chdman run is stopped after 10 minutes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderChdTests)
{
public:

    static constexpr DWORD  kChdmanTimeoutMs = 10 * 60 * 1000;


    //  chdman.exe from MAME's folder under the user's programs, or empty.
    static std::wstring FindChdman()
    {
        wchar_t       local[MAX_PATH] = {};
        std::wstring  chdman;



        GetEnvironmentVariableW (L"LOCALAPPDATA", local, MAX_PATH);
        chdman = std::wstring (local) + L"\\Programs\\MAME\\chdman.exe";

        if (!fs::exists (chdman))
        {
            Logger::WriteMessage ("SKIPPED: chdman.exe is not in %LOCALAPPDATA%\\Programs\\MAME\n");
            chdman.clear();
        }

        return chdman;
    }


    //  The reference image's path, or empty when it is absent.
    static fs::path FindImage (const char * file)
    {
        fs::path  image = fs::path (__FILE__).parent_path() / "Fixtures" / "Sider" / file;



        if (!fs::exists (image))
        {
            Logger::WriteMessage (std::format ("SKIPPED: {} is not on this machine; run scripts/MakeSiderReferenceImages.ps1\n", image.string()).c_str());
            image.clear();
        }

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

        std::wstring              chdman = FindChdman();
        fs::path                  image  = FindImage (file);
        fs::path                  folder = fs::temp_directory_path() / std::format ("CassoSiderChd-{}", file);
        Win32DiskFileIo           disk;
        std::vector<Byte>         raw;
        std::vector<std::string>  rawSteps;



        if (chdman.empty() || image.empty())
        {
            return;
        }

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

        std::wstring            chdman  = FindChdman();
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



        if (chdman.empty())
        {
            return;
        }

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
        std::wstring                 chdman  = FindChdman();
        fs::path                     image   = FindImage ("default.raw");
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



        if (chdman.empty() || image.empty())
        {
            return;
        }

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


    //  A CHD file attached to a Sider drive of a running //e: a block the
    //  drive writes is in the CHD file once the drive's image is ejected, the
    //  rest of the drive is as it was, and chdman verifies the file when it is
    //  installed.
    TEST_METHOD (SiderDriveWrite_IsSavedIntoTheChdFile)
    {
        static constexpr uint32_t  kBlock      = 1000;
        static constexpr size_t    kBlockBytes = 512;
        static constexpr int       kSlot       = 7;

        fs::path                 image   = FindImage ("default.raw");
        fs::path                 folder  = fs::temp_directory_path() / "CassoSiderChdDrive";
        fs::path                 chd     = folder / "drive.chd";
        Win32DiskFileIo          disk;
        std::vector<Byte>        bytes;
        std::vector<Byte>        packed;
        std::vector<Byte>        written;
        std::vector<Byte>        drive;
        std::vector<Byte>        expected;
        std::vector<Byte>        block (kBlockBytes);
        std::vector<PortConfig>  ports (1);
        std::string              error;
        std::wstring             chdman;



        if (image.empty())
        {
            return;
        }

        fs::remove_all (folder);
        fs::create_directories (folder);

        AssertSucceeded (disk.ReadAllBytes (image.string(), bytes));
        AssertSucceeded (ChdDiskFile::Pack ({}, bytes, packed, error));
        AssertSucceeded (disk.WriteAllBytes (chd.string(), packed));

        for (size_t i = 0; i < block.size(); i++)
        {
            block[i] = (Byte) (i * 13 + 5);
        }

        ports[0].device = kpszSider20Device;
        ports[0].image  = chd.string();

        {
            TestMachine         machine ("Apple2eEnhanced",TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, disk);
            bool                hasCard = machine.GetRefs().siderCards.size() == 1;
            BlockDeviceMedia  * media   = nullptr;



            Assert::IsTrue  (hasCard,             L"the Sider card is in slot 7");
            media = &machine.GetRefs().siderCards[0]->GetDrive (0).GetMedia();
            Assert::IsTrue  (media->IsAttached(), L"the CHD file is attached");
            AssertSucceeded (media->WriteBlock (kBlock, block));
            AssertSucceeded (media->Detach());
        }

        AssertSucceeded (disk.ReadAllBytes (chd.string(), written));
        AssertSucceeded (ChdDiskFile::Unpack (written, drive, error));

        expected = bytes;
        std::copy (block.begin(), block.end(), expected.begin() + (ptrdiff_t) (kBlock * kBlockBytes));

        Assert::AreEqual (bytes.size(), drive.size(), L"the drive is its size");
        Assert::IsTrue   (drive == expected, L"the CHD file has the written block and the rest of the drive");

        chdman = FindChdman();

        if (!chdman.empty())
        {
            Assert::AreEqual ((DWORD) 0, RunChdman (chdman, std::format (L"verify -i \"{}\"", chd.wstring())), L"chdman verify");
        }

        fs::remove_all (folder);
    }
};
