#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "ScratchImages.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeLabelActionsTests
//
//  Change volume name and Change volume number on an image file: which file
//  systems have which, and a DOS 3.3 number written to the VTOC and, in a
//  .nib image, to every sector's address field.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VolumeLabelActionsTests)
{
public:

    struct Host
    {
        InMemoryFileSystem    fs;
        FakeDiskFileIo        io;
        CassoExplorerBrowser  browser { fs, io };
        CassoExplorerActions  actions { browser, fs };

        void Seed (const std::vector<Byte> & bytes, const std::wstring & path)
        {
            std::string  narrow = TextEncoding::WideToNarrow (path);



            AssertSucceeded (fs.WriteAllText (path, std::string (bytes.begin(), bytes.end())));
            io.files[narrow]  = bytes;
            io.stamps[narrow] = FileStamp { bytes.size(), 100 };
        }
    };



    //  The volume in each address field of a .nib file, which contains the
    //  nibbles exactly as on the disk.
    static std::vector<Byte> CollectAddressVolumes (const std::vector<Byte> & nib)
    {
        std::vector<Byte>  volumes;
        size_t             i = 0;



        for (i = 0; i + 4 < nib.size(); i++)
        {
            if (nib[i] == 0xD5 && nib[i + 1] == 0xAA && nib[i + 2] == 0x96)
            {
                volumes.push_back (DiskFieldFormat::Decode44 (nib[i + 3], nib[i + 4]));
            }
        }

        return volumes;
    }



    TEST_METHOD (TryGetVolumeLabelVerb_NameForProDosAndPascal_NumberForDos33)
    {
        CassoExplorerActions::Verb  verb = CassoExplorerActions::Verb::Separator;



        Assert::IsTrue (CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind::ProDos, verb));
        Assert::IsTrue (verb == CassoExplorerActions::Verb::ChangeVolumeName);

        Assert::IsTrue (CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind::Pascal, verb));
        Assert::IsTrue (verb == CassoExplorerActions::Verb::ChangeVolumeName);

        Assert::IsTrue (CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind::Dos33, verb));
        Assert::IsTrue (verb == CassoExplorerActions::Verb::ChangeVolumeNumber);

        Assert::IsFalse (CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind::Cpm,     verb));
        Assert::IsFalse (CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind::Unknown, verb));
    }



    TEST_METHOD (SetVolumeNumber_OnANib_RewritesTheVtocAndEveryAddressField)
    {
        Host                    host;
        std::vector<Byte>       nib;
        std::vector<Byte>       sectors;
        DiskImage               image;
        SectorDecodeReport      report;
        VolumeListing           listing;
        DiskOperations::Result  result;
        std::vector<Byte>       volumes;



        AssertSucceeded (Nibblizer::NibblizeDsk (ScratchImages::GetDos33 (false), image));
        AssertSucceeded (NibbleImageCodec::Build (image, NibbleImageCodec::kNibTrackSize, nib));
        host.Seed (nib, L"C:\\Disks\\game.nib");

        result = host.browser.GetOperations().SetVolumeNumber ("C:\\Disks\\game.nib", 17);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        AssertSucceeded (VolumeImage::Load (host.io.files["C:\\Disks\\game.nib"], "C:\\Disks\\game.nib", sectors, report));
        AssertSucceeded (VolumeImage::CreateVolume (VolumeKind::Dos33, sectors)->Enumerate (listing));
        Assert::AreEqual (17, (int) listing.volumeNumber);

        volumes = CollectAddressVolumes (host.io.files["C:\\Disks\\game.nib"]);
        Assert::AreEqual ((size_t) 560, volumes.size());
        Assert::IsTrue   (std::all_of (volumes.begin(), volumes.end(), [] (Byte v) { return v == 17; }));
    }



    TEST_METHOD (SetVolumeNumber_OnADsk_ChangesOnlyTheVtoc)
    {
        Host                    host;
        std::vector<Byte>       dsk       = ScratchImages::GetDos33 (false);
        std::vector<Byte>       after;
        DiskOperations::Result  result;
        size_t                  i         = 0;
        int                     differing = 0;



        host.Seed (dsk, L"C:\\Disks\\dos33.dsk");

        result = host.browser.GetOperations().SetVolumeNumber ("C:\\Disks\\dos33.dsk", 17);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        after = host.io.files["C:\\Disks\\dos33.dsk"];
        Assert::AreEqual (dsk.size(), after.size());

        for (i = 0; i < dsk.size(); i++)
        {
            differing += (dsk[i] != after[i]) ? 1 : 0;
        }

        Assert::AreEqual (1, differing);
    }



    TEST_METHOD (SetVolumeName_OnAProDosImage_ChangesTheName)
    {
        Host                    host;
        std::vector<Byte>       po     = ScratchImages::GetProDos (false);
        DiskOperations::Result  result;
        VolumeListing           listing;
        VolumeKind              kind   = VolumeKind::Unknown;



        host.Seed (po, L"C:\\Disks\\work.po");

        result = host.browser.GetOperations().SetVolumeName ("C:\\Disks\\work.po", "RENAMED");
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        Assert::IsTrue   (host.browser.GetOperations().List ("C:\\Disks\\work.po", listing, kind).Succeeded());
        Assert::AreEqual (std::string ("RENAMED"), listing.volumeName);
    }
};