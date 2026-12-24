#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  Dos32Tests
//
//  CiderPress II's DOS 3.2 disks, read by Casso and compared with the files
//  CiderPress II extracts from them. The disks come from
//  scripts/FetchCiderPressTestFiles.ps1, and its -Extract switch writes
//  CiderPress II's extraction; a test fails when what it reads is absent.
//
//  The tests that boot DOS 3.2.1 on a ][ plus use one guest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Dos32Tests)
{
public:

    static constexpr const char *  kRoot           = "CiderPress";
    static constexpr Byte          kProDosInteger  = 0xFA;
    static constexpr Byte          kProDosBinary   = 0x06;
    static constexpr DWORD         kCp2TimeoutMs   = 60000;
    static constexpr const char *  kD13Path        = "C:/disks/dos32.d13";

    //  cp2.exe run to completion. False when it isn't installed.
    static bool RunCp2 (const std::wstring & arguments, DWORD & outExitCode)
    {
        wchar_t              local[MAX_PATH] = {};
        std::wstring         cp2;
        std::wstring         command;
        STARTUPINFOW         startup         = { sizeof (startup) };
        PROCESS_INFORMATION  process         = {};
        BOOL                 started         = FALSE;



        outExitCode = 0;

        GetEnvironmentVariableW (L"LOCALAPPDATA", local, MAX_PATH);
        cp2 = std::wstring (local) + L"\\Programs\\CiderPress2\\cp2.exe";

        if (!fs::exists (cp2))
        {
            return false;
        }

        command = L"\"" + cp2 + L"\" " + arguments;
        started = CreateProcessW (nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
        Assert::IsTrue (started != FALSE, L"cp2.exe did not start");

        WaitForSingleObject (process.hProcess, kCp2TimeoutMs);
        GetExitCodeProcess (process.hProcess, &outExitCode);
        CloseHandle (process.hThread);
        CloseHandle (process.hProcess);

        return true;
    }

    //  A NAPS name, `NAME#TTAAAA`, with `%xx` for a character a PC name can't
    //  have.
    static bool ParseNapsName (const std::string & file, std::string & outName, Byte & outType, Word & outAux)
    {
        size_t  hash = file.rfind ('#');



        if (hash == std::string::npos || file.size() - hash != 7)
        {
            return false;
        }

        outType = (Byte) std::stoul (file.substr (hash + 1, 2), nullptr, 16);
        outAux  = (Word) std::stoul (file.substr (hash + 3, 4), nullptr, 16);
        outName.clear();

        for (size_t i = 0; i < hash; i++)
        {
            if (file[i] == '%' && i + 2 < hash)
            {
                outName += (char) std::stoul (file.substr (i + 1, 2), nullptr, 16);
                i       += 2;
            }
            else
            {
                outName += file[i];
            }
        }

        return true;
    }

    static std::vector<Byte> RequireFile (const std::string & image)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        HRESULT            hrOpen = fixtures.OpenFixture (std::string (kRoot) + "/" + image, bytes);



        Assert::IsTrue (SUCCEEDED (hrOpen), std::format (L"{} is not on this machine; run scripts/FetchCiderPressTestFiles.ps1", TextEncoding::Utf8ToWide (image)).c_str());

        return bytes;
    }


    static std::vector<Byte> RequireSectors (const std::string & image)
    {
        std::vector<Byte>   sectors;
        SectorDecodeReport  report;
        std::string         damaged;
        int                 track   = 0;



        AssertSucceeded (VolumeImage::Load (RequireFile (image), image, sectors, report));

        for (track = 0; track < report.GetTrackCount(); track++)
        {
            if (report.GetOutcome (track) != TrackDecodeOutcome::Complete)
            {
                damaged += std::format ("track {} coverage {:04X}\n", track, report.GetCoverage (track));
            }
        }

        Assert::IsTrue (damaged.empty(), TextEncoding::Utf8ToWide (damaged).c_str());

        return sectors;
    }


    static void CompareWithExtraction (const std::string & image)
    {
        FixtureProvider           fixtures;
        std::vector<Byte>         sectors   = RequireSectors (image);
        std::unique_ptr<IVolume>  volume;
        Dos33Geometry             geometry;
        VolumeListing             listing;
        fs::path                  extracted = fs::path (fixtures.GetRoot()) / kRoot / "extracted" / fs::path (image).stem();
        size_t                    compared  = 0;
        std::string               mismatches;



        Assert::IsTrue (fs::exists (extracted), L"CiderPress II's extraction is absent; run scripts/FetchCiderPressTestFiles.ps1 -Extract");

        Assert::AreEqual (ThirteenSectorCodec::kImageByteSize, sectors.size());
        Assert::IsTrue (Dos33Geometry::TryDetect (sectors, geometry));
        Assert::IsTrue (geometry.IsThirteenSector());
        Assert::IsTrue (VolumeImage::DetectFilesystem (sectors) == VolumeKind::Dos33);

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        Assert::IsNotNull (volume.get());

        AssertSucceeded (volume->Enumerate (listing));

        for (const fs::directory_entry & entry : fs::directory_iterator (extracted))
        {
            std::string        name;
            Byte               type = 0;
            Word               aux  = 0;
            FilePayload        payload;
            std::vector<Byte>  reference;
            std::ifstream      in;
            HRESULT            hr   = S_OK;

            if (!entry.is_regular_file() || !ParseNapsName (TextEncoding::WideToUtf8 (entry.path().filename().wstring()), name, type, aux))
            {
                continue;
            }

            in.open (entry.path(), std::ios::binary);
            reference.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());

            hr = volume->Read (FilePath::Parse (name), payload);

            if (FAILED (hr))
            {
                mismatches += std::format ("{}: not read ({:08X})\n", name, (uint32_t) hr);
                continue;
            }

            if (payload.bytes != reference)
            {
                mismatches += std::format ("{}: {} bytes, CiderPress II has {}\n", name, payload.bytes.size(), reference.size());
            }

            if ((type == kProDosInteger) != (payload.type == Dos33Volume::kTypeInteger) || (type == kProDosBinary) != (payload.type == Dos33Volume::kTypeBinary))
            {
                mismatches += std::format ("{}: DOS type ${:02X}, CiderPress II has ProDOS type ${:02X}\n", name, payload.type, type);
            }

            if (payload.type == Dos33Volume::kTypeBinary && payload.loadAddress != aux)
            {
                mismatches += std::format ("{}: load address ${:04X}, CiderPress II has ${:04X}\n", name, payload.loadAddress, aux);
            }

            compared++;
        }

        Logger::WriteMessage (std::format ("Compared {} files of {} with CiderPress II's extraction\n", compared, image).c_str());
        Assert::AreEqual (listing.entries.size(), compared);
        Assert::IsTrue (mismatches.empty(), TextEncoding::Utf8ToWide (mismatches).c_str());
    }

    static void ExpectInitializedVolume (const std::string & image, size_t entries, uint32_t freeSectors)
    {
        std::vector<Byte>         sectors = RequireSectors (image);
        std::unique_ptr<IVolume>  volume;
        VolumeListing             listing;
        VolumeIntegrityReport     report;



        Assert::IsTrue (VolumeImage::DetectFilesystem (sectors) == VolumeKind::Dos33);

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        Assert::IsNotNull (volume.get());

        AssertSucceeded (volume->Enumerate (listing));
        AssertSucceeded (volume->BuildIntegrityReport (report));

        Assert::AreEqual (entries, listing.entries.size());
        Assert::AreEqual (freeSectors, listing.freeUnits);
        Assert::AreEqual ((uint32_t) (ThirteenSectorCodec::kTrackCount * ThirteenSectorCodec::kSectorsPerTrack), report.GetUnitCount());
    }


    TEST_METHOD (Dos321MasterD13_EveryFileMatchesCiderPressExtraction)
    {
        CompareWithExtraction ("dos32/3.2.1-master.d13");
    }


    TEST_METHOD (Dos321MasterNib_EveryFileMatchesCiderPressExtraction)
    {
        CompareWithExtraction ("nib/dos321-master.nib");
    }


    TEST_METHOD (Dos32MasterWoz_EveryFileMatchesCiderPressExtraction)
    {
        CompareWithExtraction ("woz/dos32master_2.woz");
    }


    TEST_METHOD (Dos32BlankD13_IsAnInitializedDosVolume)
    {
        ExpectInitializedVolume ("dos32/3.2-blank.d13", 0, 403);
    }


    TEST_METHOD (Dos321BlankNib_IsAnInitializedDosVolume)
    {
        ExpectInitializedVolume ("dos32/3.2.1-blank.nib", 1, 401);
    }


    //  Two files written to the blank disk and the second deleted, saved as a
    //  .d13. CiderPress II's test of the image passes, and the file it
    //  extracts is the one written.
    TEST_METHOD (Dos32BlankD13_ChangedByCasso_PassesCiderPressTest)
    {
        std::vector<Byte>         sectors = RequireSectors ("dos32/3.2-blank.d13");
        std::vector<Byte>         first;
        std::vector<Byte>         second;
        std::vector<Byte>         written;
        std::unique_ptr<IVolume>  volume;
        VolumeListing             listing;
        FilePayload               payload;
        fs::path                  folder  = fs::temp_directory_path() / L"CassoDos32Tests";
        fs::path                  file    = folder / L"changed.d13";
        fs::path                  out     = folder / L"extracted";
        fs::path                  back    = out / L"CASSO#062000";
        std::vector<Byte>         extracted;
        std::ifstream             in;
        DWORD                     exit    = 0;



        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        for (size_t i = 0; i < 700; i++)
        {
            payload.bytes.push_back ((Byte) (i * 13));
        }

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        Assert::IsNotNull (volume.get());
        AssertSucceeded (volume->Write (FilePath::Parse ("CASSO"), payload, first));

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, first);
        AssertSucceeded (volume->Write (FilePath::Parse ("SCRATCH"), payload, second));

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, second);
        AssertSucceeded (volume->Delete (FilePath::Parse ("SCRATCH"), written));

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, written);
        AssertSucceeded (volume->Enumerate (listing));
        Assert::IsTrue (std::none_of (listing.entries.begin(), listing.entries.end(), [] (const FileEntry & entry) { return entry.name == "SCRATCH"; }));

        fs::remove_all (folder);
        fs::create_directories (out);

        {
            std::ofstream  stream (file, std::ios::binary);

            stream.write ((const char *) written.data(), (std::streamsize) written.size());
        }

        if (!RunCp2 (L"test \"" + file.wstring() + L"\"", exit))
        {
            Assert::Fail (L"CiderPress II's cp2.exe isn't installed");
        }

        Assert::AreEqual ((DWORD) 0, exit, L"cp2.exe found damage in the changed DOS 3.2 disk");

        RunCp2 (L"extract --preserve=naps \"--exdir=" + out.wstring() + L"\" \"" + file.wstring() + L"\"", exit);
        Assert::AreEqual ((DWORD) 0, exit, L"cp2.exe could not extract the changed DOS 3.2 disk");
        Assert::IsTrue   (fs::exists (back), L"CiderPress II lists the file Casso wrote");

        in.open (back, std::ios::binary);
        extracted.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        in.close();

        Assert::IsTrue (extracted == payload.bytes, L"the file CiderPress II extracts is the one written");

        fs::remove_all (folder);
    }


    //  A 13-sector disk in the //c's built-in drive boots DOS 3.2.1, with the
    //  13-sector boot page swapped in at $C600. DOS puts JMPs at $03D0 and
    //  $03D3 once it's loaded, and the //c's 16-sector ROM never reads the
    //  disk.
    TEST_METHOD (Dos321MasterNib_BootsOnIIc)
    {
        static constexpr uint64_t  kBootCap = 30'000'000ULL;
        static constexpr Byte      kJmp     = 0x4C;



        TestMachine  machine ("Apple2c");



        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "C:/disks/master.nib", DiskFormat::Nib, RequireFile ("nib/dos321-master.nib")));
        machine.PowerCycle();

        GuestRun::RunUntil (machine, [&machine] ()
        {
            return machine.GetMemoryBus().ReadByte (0x03D0) == kJmp && machine.GetMemoryBus().ReadByte (0x03D3) == kJmp;
        }, kBootCap, L"DOS's warm and cold start vectors", GuestRun::kTextSliceCycles);
    }


    //  Mounts `file` as a .d13 in slot 6 drive 1 and saves to it.
    static void MountD13 (TestMachine & machine, std::vector<Byte> & file)
    {
        machine.GetDiskStore().SetFlushSink ([&file] (const std::string & path, const std::vector<Byte> & bytes) -> HRESULT
        {
            Assert::AreEqual (std::string (kD13Path), path, L"the disk is saved to its file");
            file = bytes;
            return S_OK;
        });

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, kD13Path, DiskFormat::D13, file));
    }


    static bool HasFile (const std::vector<Byte> & d13, const char * name)
    {
        std::vector<Byte>         sectors;
        SectorDecodeReport        report;
        std::unique_ptr<IVolume>  volume;
        VolumeListing             listing;



        AssertSucceeded (VolumeImage::Load (d13, kD13Path, sectors, report));

        volume = VolumeImage::CreateVolume (VolumeKind::Dos33, sectors);
        Assert::IsNotNull (volume.get());
        AssertSucceeded (volume->Enumerate (listing));

        return std::any_of (listing.entries.begin(), listing.entries.end(), [name] (const FileEntry & entry) { return entry.name == name; });
    }


    //  DOS 3.2.1 at its prompt, booted from `file`, which the machine saves to
    //  until the disk is ejected.
    static std::unique_ptr<TestMachine> BootD13 (const char * id, std::vector<Byte> & file)
    {
        std::unique_ptr<TestMachine>  machine = std::make_unique<TestMachine> (id);



        machine->PowerCycle();
        MountD13 (*machine, file);
        SharedBoot::Boot (*machine, TextEncoding::Utf8ToWide (id) + L" boots DOS 3.2");

        return machine;
    }


    //  A ][ plus at the prompt, booted from the master, with no disk in the
    //  drive and no program in memory.
    static SharedBoot & GetPlusBoot()
    {
        static SharedBoot  s_boot ([] ()
        {
            std::vector<Byte>             master  = RequireFile ("dos32/3.2.1-master.d13");
            std::unique_ptr<TestMachine>  machine = BootD13 ("Apple2Plus", master);



            machine->GetDiskStore().Eject (6, 0);

            return machine;
        });

        return s_boot;
    }


    TEST_CLASS_CLEANUP (ReleaseTheGuest)
    {
        GetPlusBoot().Release();
    }


    //  Saves a program to `file` from the machine's prompt, then loads it from
    //  the saved file and lists it. CALL -936 clears the screen in Integer
    //  BASIC and in Applesoft.
    static void SaveAndLoad (TestMachine & machine, std::vector<Byte> & file, const std::wstring & label)
    {
        std::vector<std::string>  rows;



        SharedBoot::Type (machine, "NEW");
        SharedBoot::Type (machine, "10 PRINT 32");
        SharedBoot::Type (machine, "SAVE CASSO");

        machine.GetDiskStore().Eject (6, 0);

        Assert::AreEqual (ThirteenSectorCodec::kImageByteSize, file.size(), label.c_str());
        Assert::IsTrue   (HasFile (file, "CASSO"), label.c_str());

        MountD13 (machine, file);
        SharedBoot::Type (machine, "NEW");
        SharedBoot::Type (machine, "LOAD CASSO");
        SharedBoot::Type (machine, "CALL -936");
        rows = SharedBoot::Type (machine, "LIST");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "PRINT 32"), (label + L" loads the program again").c_str());

        machine.GetDiskStore().Eject (6, 0);
    }


    //  DOS 3.2.1 boots from a .d13 file on each machine and saves a program to
    //  it. The saved file lists the program, and the machine loads the program
    //  from it. On the ][ plus, the saved file boots too.
    TEST_METHOD (Dos321MasterD13_BootsAndSavesAProgram_OnEachMachine)
    {
        std::vector<Byte>             master = RequireFile ("dos32/3.2.1-master.d13");
        std::vector<Byte>             file   = master;
        std::unique_ptr<TestMachine>  second;



        Assert::IsFalse (HasFile (master, "CASSO"));

        for (const char * id : { "Apple2", "Apple2e", "Apple2eEnhanced", "Apple2c" })
        {
            std::unique_ptr<TestMachine>  machine;



            file    = master;
            machine = BootD13 (id, file);
            SaveAndLoad (*machine, file, TextEncoding::Utf8ToWide (id));
        }

        file = master;

        {
            TestMachine  & plus = GetPlusBoot().Take();



            MountD13 (plus, file);
            SaveAndLoad (plus, file, L"Apple2Plus");
            GetPlusBoot().Return();
        }

        second = BootD13 ("Apple2Plus", file);
        second->GetDiskStore().Eject (6, 0);
    }


    //  DOS 3.2's INIT writes an address field and no data field for most
    //  sectors. The disk saves to its .d13 file and boots.
    TEST_METHOD (BlankD13_InitializedByDos321_SavesAndBoots)
    {
        static constexpr uint64_t  kInitCap = 200'000'000ULL;



        std::vector<Byte>             file (ThirteenSectorCodec::kImageByteSize, 0);
        TestMachine                 & machine = GetPlusBoot().Take();
        std::unique_ptr<TestMachine>  second;



        MountD13 (machine, file);

        SharedBoot::Type (machine, "NEW");
        SharedBoot::Type (machine, "10 PRINT 32");
        SharedBoot::Type (machine, "INIT HELLO", {}, kInitCap);

        machine.GetDiskStore().Eject (6, 0);
        Assert::IsTrue (HasFile (file, "HELLO"), L"INIT saved its greeting program");
        GetPlusBoot().Return();

        second = BootD13 ("Apple2Plus", file);
        second->GetDiskStore().Eject (6, 0);
    }
};
