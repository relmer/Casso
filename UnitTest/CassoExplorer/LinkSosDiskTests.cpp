#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosStartup.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "../UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkSosDiskTests
//
//  Make CassoLink SOS disk over a fake disk file system. The user's SOS disk
//  is synthetic: the SOS loader's opening bytes in block 0, and small files in
//  place of SOS.KERNEL, SOS.DRIVER and SOS.INTERP.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkSosDiskTests)
{
public:

    static constexpr Byte    kSosType   = 0x0C;
    static constexpr size_t  kFileBytes = 1000;


    static std::vector<Byte>  MakeSosDisk()
    {
        static constexpr Byte  kLoader[] = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T', ' ', ' ', '1', '.', '1' };

        std::vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  next;
        FilePayload        payload;



        AssertSucceeded (ProDosSkeleton::Write (sectors, "SOSDISK"));

        for (const char * name : ProDosStartup::kpszSosFiles)
        {
            payload.bytes      = MakeContent (name);
            payload.type       = kSosType;
            payload.auxType    = 0;
            payload.hasAuxType = true;

            AssertSucceeded (ProDosVolume (sectors).Write (FilePath::Parse (name), payload, next));
            sectors = std::move (next);
        }

        for (size_t i = 0; i < sizeof (kLoader); i++)
        {
            sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), 0, i)] = kLoader[i];
        }

        return sectors;
    }


    //  A system file's bytes: its fifth letter, which differs for each.
    static std::vector<Byte>  MakeContent (const char * name)
    {
        return std::vector<Byte> (kFileBytes, (Byte) name[4]);
    }


    static void  AddDisk (FakeDiskFileIo & io, const std::string & path, const std::vector<Byte> & bytes)
    {
        io.files[path]  = bytes;
        io.stamps[path] = FileStamp { bytes.size(), 1 };
    }


    //  The CassoLink SOS disk made from the user's SOS disk has its
    //  SOS.KERNEL and SOS.DRIVER, and a SOS.INTERP that isn't the user's. A
    //  disk without SOS and a speed above the Apple ///'s fail with the
    //  reason.
    TEST_METHOD (SaveLinkSosDisk_WritesADiskWithTheUsersSos)
    {
        InMemoryFileSystem     fs;
        FakeDiskFileIo         io;
        CassoExplorerBrowser   browser { fs, io };
        CassoExplorerActions   actions { browser, fs };
        CassoLinkSettings      serial;
        std::vector<Byte>      blank (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>      file;
        Byte                   fileType = 0;
        Word                   auxType  = 0;
        ActionsTypes::Outcome  outcome;



        serial.baud = 9600;
        AddDisk (io, "C:/Disks/Sos.dsk", MakeSosDisk());

        AssertSucceeded (actions.GetLinkDisks().SaveLinkSosDisk (L"C:/Disks/Sos.dsk", L"C:/Disks/Link.dsk", serial).hr);

        for (const char * name : { "SOS.KERNEL", "SOS.DRIVER" })
        {
            AssertSucceeded (ProDosReader::ExtractFile (io.files["C:/Disks/Link.dsk"], name, file, fileType, auxType));
            Assert::IsTrue (file == MakeContent (name), L"the user's file");
        }

        AssertSucceeded (ProDosReader::ExtractFile (io.files["C:/Disks/Link.dsk"], "SOS.INTERP", file, fileType, auxType));
        Assert::IsFalse (file == MakeContent ("SOS.INTERP"), L"CassoLink's interpreter");
        Assert::AreEqual (kSosType, fileType, L"SOS loads only a SOS system file");

        AssertSucceeded (ProDosSkeleton::Write (blank, "EMPTY"));
        AddDisk (io, "C:/Disks/Empty.dsk", blank);

        outcome = actions.GetLinkDisks().SaveLinkSosDisk (L"C:/Disks/Empty.dsk", L"C:/Disks/Link2.dsk", serial);
        Assert::IsFalse (outcome.Succeeded());
        Assert::IsTrue (outcome.message.find (L"SOS loader") != std::wstring::npos, outcome.message.c_str());

        serial.baud = 230400;
        outcome     = actions.GetLinkDisks().SaveLinkSosDisk (L"C:/Disks/Sos.dsk", L"C:/Disks/Link3.dsk", serial);
        Assert::IsTrue (outcome.message.find (L"115,200") != std::wstring::npos, outcome.message.c_str());
    }
};
