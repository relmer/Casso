#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "ProDosVolumeFixtures.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlankDiskBuilderTests
//
//  BlankDiskSpec validation matrix, DOS 3.3 skeleton structural invariants,
//  and BlankDiskBuilder output determinism / format guarantees. No host
//  fixture files — every input is built in memory.
//
////////////////////////////////////////////////////////////////////////////////




TEST_CLASS (BlankDiskBuilderTests)
{
public:

    static BlankDiskSpec MakeSpec (DiskFormat fmt, BlankDiskContents contents, bool bootable = false)
    {
        BlankDiskSpec  spec;

        spec.format   = fmt;
        spec.contents = contents;
        spec.bootable = bootable;

        return spec;
    }

    TEST_METHOD (SpecDefaults_AreTheImmediatelyUsableConfiguration)
    {
        BlankDiskSpec  spec;



        Assert::IsTrue (spec.format   == DiskFormat::Woz);
        Assert::IsTrue (spec.contents == BlankDiskContents::Dos33);
        Assert::IsFalse (spec.bootable);
        Assert::AreEqual ((int) NibbleFormat::kDefaultVolume, (int) spec.volumeNumber);
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (spec));
    }

    TEST_METHOD (ValidateSpec_WozPairsWithEverything)
    {
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Woz, BlankDiskContents::Dos33)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Woz, BlankDiskContents::ProDos)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Woz, BlankDiskContents::Unformatted)));
    }

    TEST_METHOD (ValidateSpec_DskPairsWithDosOrRaw)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;



        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Dsk, BlankDiskContents::Unformatted)));
        AssertFailed    (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Dsk, BlankDiskContents::ProDos)));
        expect.RequireCount (1);
    }

    TEST_METHOD (ValidateSpec_PoPairsWithProDosOrRaw)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;



        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Po, BlankDiskContents::Unformatted)));
        AssertFailed    (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Po, BlankDiskContents::Dos33)));
        expect.RequireCount (1);
    }

    //  .do IS .dsk UNDER THE OTHER NAME, and Build has always treated the two
    //  as one container. Only the validator disagreed, so `disk create foo.do`
    //  -- a word the command line offers -- asserted on the way in.
    TEST_METHOD (ValidateSpec_DoPairsWithDosOrRaw_TheSameAsDsk)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;



        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Do, BlankDiskContents::Dos33)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Do, BlankDiskContents::Unformatted)));
        AssertFailed    (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Do, BlankDiskContents::ProDos)));
        expect.RequireCount (1);
    }

    //
    //  EVERY CONTAINER THE COMMAND LINE OFFERS MUST BE ONE THE BUILDER WILL
    //  WRITE, and the list is swept rather than restated so that a row added
    //  to it without a matching arm here fails this test instead of asserting
    //  in front of whoever typed the new word.
    //
    //  Raw media is the case every container has in common: it is the one
    //  contents that carries no sector order, so any container that cannot
    //  take it cannot be written at all.
    //
    TEST_METHOD (CheckSpec_AcceptsEveryContainerTheCommandLineAdvertises)
    {
        const BlankDiskSpecResolver::ContainerName  * containers = nullptr;
        size_t                                        count      = 0;
        size_t                                        i          = 0;



        containers = BlankDiskSpecResolver::GetAdvertisedContainers (count);

        Assert::IsTrue (count > 0, L"the command line advertises at least one container");

        for (i = 0; i < count; i++)
        {
            BlankDiskSpec  spec  = MakeSpec (containers[i].format, BlankDiskContents::Unformatted);
            std::string    which = containers[i].name;
            vector<Byte>   bytes;

            Assert::IsTrue (BlankDiskVerdict::Ok == BlankDiskBuilder::CheckSpec (spec),
                (std::wstring (L"the builder refuses a container the command line offers: ")
                     + TextEncoding::NarrowToWide (which)).c_str());

            AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload(), bytes));
            Assert::IsFalse (bytes.empty(),
                (std::wstring (L"and writes nothing for: ")
                     + TextEncoding::NarrowToWide (which)).c_str());
        }
    }

    //  THE VERDICT REPORTS WHICH RULE, which is the whole reason it is not an
    //  HRESULT: `disk create` puts the broken rule into a sentence, and one
    //  failure code for all three made it recite all three.
    TEST_METHOD (CheckSpec_ReportsTheRuleThatWasBroken)
    {
        BlankDiskSpec  badPairing  = MakeSpec (DiskFormat::Po,  BlankDiskContents::Dos33);
        BlankDiskSpec  badBootable = MakeSpec (DiskFormat::Woz, BlankDiskContents::Unformatted, true);
        BlankDiskSpec  badName     = MakeSpec (DiskFormat::Po,  BlankDiskContents::ProDos);



        badName.volumeName = "1LEADINGDIGIT";

        Assert::IsTrue (BlankDiskVerdict::ContentsNotInContainer  == BlankDiskBuilder::CheckSpec (badPairing));
        Assert::IsTrue (BlankDiskVerdict::BootableNeedsFilesystem == BlankDiskBuilder::CheckSpec (badBootable));
        Assert::IsTrue (BlankDiskVerdict::ProDosNameUnusable      == BlankDiskBuilder::CheckSpec (badName));
    }

    //  CheckSpec ANSWERS WITHOUT ASSERTING. It is what stands between user
    //  input and ValidateSpec's E_INVALIDARG, so it has to be callable on a
    //  spec that is wrong in every way at once.
    TEST_METHOD (CheckSpec_DoesNotAssertOnASpecItRefuses)
    {
        BlankDiskSpec  spec = MakeSpec (DiskFormat::Po, BlankDiskContents::Dos33, true);



        spec.volumeName = "";

        Assert::IsFalse (BlankDiskVerdict::Ok == BlankDiskBuilder::CheckSpec (spec));
    }

    TEST_METHOD (ValidateSpec_BootableRequiresFormattedContents)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;



        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Woz, BlankDiskContents::Dos33,  true)));
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Po,  BlankDiskContents::ProDos, true)));
        AssertFailed    (BlankDiskBuilder::ValidateSpec (MakeSpec (DiskFormat::Woz, BlankDiskContents::Unformatted, true)));
        expect.RequireCount (1);
    }

    static vector<Byte> MakeDos33Buffer (Byte volume = NibbleFormat::kDefaultVolume)
    {
        vector<Byte>  buffer (NibbleFormat::kImageByteSize, 0xEE);

        AssertSucceeded (Dos33Skeleton::Write (buffer, volume));

        return buffer;
    }

    static size_t Sector (int track, int sector)
    {
        return ((size_t) track * 16 + (size_t) sector) * 256;
    }

    TEST_METHOD (Dos33Skeleton_VtocFields)
    {
        vector<Byte>  buffer = MakeDos33Buffer (0x7B);
        size_t        vtoc   = Sector (17, 0);



        Assert::AreEqual ((Byte) 17,   buffer[vtoc + 0x01]);   // catalog track
        Assert::AreEqual ((Byte) 15,   buffer[vtoc + 0x02]);   // catalog sector
        Assert::AreEqual ((Byte) 3,    buffer[vtoc + 0x03]);   // DOS release
        Assert::AreEqual ((Byte) 0x7B, buffer[vtoc + 0x06]);   // volume number
        Assert::AreEqual ((Byte) 122,  buffer[vtoc + 0x27]);   // max TS pairs
        Assert::AreEqual ((Byte) 35,   buffer[vtoc + 0x34]);   // tracks
        Assert::AreEqual ((Byte) 16,   buffer[vtoc + 0x35]);   // sectors
        Assert::AreEqual ((Byte) 0x00, buffer[vtoc + 0x36]);   // 256 bytes/sector, LE
        Assert::AreEqual ((Byte) 0x01, buffer[vtoc + 0x37]);
    }

    TEST_METHOD (Dos33Skeleton_FreeBitmapReservesDosAndCatalogTracks)
    {
        vector<Byte>  buffer = MakeDos33Buffer();
        size_t        vtoc   = Sector (17, 0);
        int           track  = 0;



        for (track = 0; track < 35; track++)
        {
            size_t  entry     = vtoc + 0x38 + (size_t) track * 4;
            bool    allocated = (track <= 2) || (track == 17);
            Byte    expected  = allocated ? (Byte) 0x00 : (Byte) 0xFF;

            Assert::AreEqual (expected, buffer[entry],     L"bitmap byte 0");
            Assert::AreEqual (expected, buffer[entry + 1], L"bitmap byte 1");
            Assert::AreEqual ((Byte) 0, buffer[entry + 2], L"bitmap byte 2 always 0");
            Assert::AreEqual ((Byte) 0, buffer[entry + 3], L"bitmap byte 3 always 0");
        }
    }

    TEST_METHOD (Dos33Skeleton_CatalogChainLinksDownToSectorOne)
    {
        vector<Byte>  buffer = MakeDos33Buffer();
        int           sector = 0;



        for (sector = 15; sector >= 2; sector--)
        {
            size_t  cat = Sector (17, sector);

            Assert::AreEqual ((Byte) 17,           buffer[cat + 0x01]);
            Assert::AreEqual ((Byte) (sector - 1), buffer[cat + 0x02]);
        }

        // The last catalog sector terminates the chain.
        Assert::AreEqual ((Byte) 0, buffer[Sector (17, 1) + 0x01]);
        Assert::AreEqual ((Byte) 0, buffer[Sector (17, 1) + 0x02]);

        // Every catalog file entry is zero -> empty CATALOG.
        for (sector = 15; sector >= 1; sector--)
        {
            size_t  cat = Sector (17, sector);
            size_t  i   = 0;

            for (i = 0x0B; i < 256; i++)
            {
                Assert::AreEqual ((Byte) 0, buffer[cat + i]);
            }
        }
    }

    TEST_METHOD (Dos33Skeleton_EverythingOutsideTrack17IsZero)
    {
        vector<Byte>  buffer = MakeDos33Buffer();
        size_t        i      = 0;



        for (i = 0; i < buffer.size(); i++)
        {
            if (i >= Sector (17, 0) && i < Sector (18, 0))
            {
                continue;   // VTOC + catalog track checked elsewhere
            }

            Assert::AreEqual ((Byte) 0, buffer[i]);
        }
    }

    TEST_METHOD (Build_WozDos33_LoadsAndRoundTripsTheSkeleton)
    {
        BlankDiskSpec  spec;                          // defaults: WOZ + DOS 3.3
        vector<Byte>   woz;
        vector<Byte>   readBack;
        DiskImage      img;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));
        Assert::IsTrue (woz.size() > 8, L"WOZ output must be non-trivial");

        // The produced file is a valid WOZ the loader accepts...
        AssertSucceeded (WozLoader::Load (woz, img));
        Assert::IsTrue (img.GetTrackBitCount (0) > 0);

        // ...whose tracks denibblize back to the exact skeleton buffer, so
        // the GCR encoding of the fresh disk is bit-faithful.
        AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, readBack));

        vector<Byte>  expected (NibbleFormat::kImageByteSize, 0);
        AssertSucceeded (Dos33Skeleton::Write (expected, spec.volumeNumber));

        Assert::IsTrue (expected == readBack, L"skeleton must survive the GCR round-trip");
    }

    TEST_METHOD (Build_WozOutputs_AreDeterministic)
    {
        BlankDiskSpec  spec;
        vector<Byte>   first;
        vector<Byte>   second;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, first));
        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, second));

        Assert::IsTrue (first == second, L"identical spec must build identical bytes");
    }

    TEST_METHOD (Build_WozNeverWriteProtected)
    {
        BlankDiskSpec  spec;
        vector<Byte>   woz;
        DiskImage      img;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));
        AssertSucceeded (WozLoader::Load (woz, img));

        // A new disk must not carry the image write-protect flag.
        Assert::IsFalse (img.GetWriteProtectInfo().imageFlag);
    }

    TEST_METHOD (Build_WozUnformatted_FullCapacityZeroBitTracks)
    {
        BlankDiskSpec  spec;
        vector<Byte>   woz;
        DiskImage      img;
        int            track = 0;



        spec.contents = BlankDiskContents::Unformatted;

        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));
        AssertSucceeded (WozLoader::Load (woz, img));

        for (track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Assert::AreEqual (NibbleFormat::kTrackBitCapacity,
                              img.GetTrackBitCount (track));
        }
    }

    TEST_METHOD (Build_MountsThroughTheStore)
    {
        BlankDiskSpec   spec;
        vector<Byte>    woz;
        DiskImageStore  store;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));
        AssertSucceeded (store.MountFromBytes (6, 0, "new-blank.woz", DiskFormat::Woz, woz));
        Assert::IsTrue (store.IsMounted (6, 0));
    }

    TEST_METHOD (Build_FailureLeavesOutputUntouched)
    {
        BlankDiskSpec  spec;
        vector<Byte>   out   = { 0xDE, 0xAD };



        // Valid spec, not-yet-implemented path (bootable): clean failure
        // with the output vector untouched.
        spec.bootable = true;

        AssertFailed (BlankDiskBuilder::Build (spec, BootPayload{}, out));
        Assert::AreEqual ((size_t) 2, out.size());
        Assert::AreEqual ((Byte) 0xDE, out[0]);
    }

    TEST_METHOD (Build_DskDos33_IsTheSkeletonBufferVerbatim)
    {
        BlankDiskSpec  spec     = MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33);
        vector<Byte>   dsk;
        vector<Byte>   expected = MakeDos33Buffer();



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, dsk));

        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, dsk.size());
        Assert::IsTrue (expected == dsk, L"a .dsk is the DOS-order buffer itself");
    }


    TEST_METHOD (Build_UnformattedSectorImages_AreAllZeros)
    {
        vector<Byte>  dsk;
        vector<Byte>  po;
        vector<Byte>  zeros ((size_t) NibbleFormat::kImageByteSize, (Byte) 0);



        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Dsk, BlankDiskContents::Unformatted), BootPayload{}, dsk));
        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Po, BlankDiskContents::Unformatted), BootPayload{}, po));

        Assert::IsTrue (zeros == dsk, L"unformatted .dsk is a zero sector image");
        Assert::IsTrue (zeros == po,  L"unformatted .po is a zero sector image");
    }


    TEST_METHOD (Build_PoProDos_LaysBlocksLinearly)
    {
        // In a .po file ProDOS blocks are stored in order, so block b begins
        // at byte b*512 regardless of the buffer's internal interleave.
        BlankDiskSpec  spec = MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos);
        vector<Byte>   po;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, po));
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, po.size());

        // Key block 2: storage 0xF + name length 7, name NEWDISK.
        Assert::AreEqual ((Byte) 0xF7, po[2 * 512 + 0x04]);
        Assert::AreEqual ((Byte) 'N',  po[2 * 512 + 0x05]);
        Assert::AreEqual ((Byte) 'K',  po[2 * 512 + 0x0B]);

        // Key block links to 3; block 5 ends the chain.
        Assert::AreEqual ((Byte) 3, po[2 * 512 + 0x02]);
        Assert::AreEqual ((Byte) 0, po[5 * 512 + 0x02]);

        // Bitmap block 6: blocks 0-6 used, 7-279 free.
        Assert::AreEqual ((Byte) 0x01, po[6 * 512]);
        Assert::AreEqual ((Byte) 0xFF, po[6 * 512 + 1]);
        Assert::AreEqual ((Byte) 0xFF, po[6 * 512 + 34]);
        Assert::AreEqual ((Byte) 0x00, po[6 * 512 + 35]);
    }


    //  A ProDOS disk with no PRODOS file prints the message ProDOS's loader
    //  prints and stops, rather than running into a BRK at $801.
    TEST_METHOD (Build_PoProDos_BootsToUnableToLoadProDos)
    {
        BlankDiskSpec  spec    = MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos);
        const char   * message = "*** UNABLE TO LOAD PRODOS ***";
        vector<Byte>   po;
        size_t         i       = 0;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, po));

        Assert::AreEqual ((Byte) 0x01, po[0], L"one sector for the Disk II ROM");
        Assert::AreEqual ((Byte) 0x20, po[1], L"code at $801");

        //  JMP to itself after the message.
        Assert::AreEqual ((Byte) 0x4C, po[0x22]);
        Assert::AreEqual ((Byte) 0x22, po[0x23]);
        Assert::AreEqual ((Byte) 0x08, po[0x24]);

        for (i = 0; message[i] != '\0'; i++)
        {
            Assert::AreEqual ((Byte) (message[i] | 0x80), po[0x25 + i]);
        }

        Assert::AreEqual ((Byte) 0, po[0x25 + i], L"the message ends with a zero byte");
        Assert::AreEqual ((Byte) 0, po[512],      L"block 1 is empty");
    }


    TEST_METHOD (ProDosSkeleton_InstallNoSystemLoader_LeavesALoaderInPlace)
    {
        vector<Byte>  volume ((size_t) NibbleFormat::kImageByteSize, 0);
        vector<Byte>  before;



        AssertSucceeded (ProDosSkeleton::Write (volume, "EMPTY"));
        Assert::AreEqual ((Byte) 0, volume[ProDosSkeleton::GetBlockByteOffset (0, 1)], L"the skeleton alone has a blank boot block");

        volume[ProDosSkeleton::GetBlockByteOffset (0, 0)] = 0x4C;
        before = volume;

        ProDosSkeleton::InstallNoSystemLoader (volume);

        Assert::IsTrue (before == volume);
    }


    TEST_METHOD (Build_WozProDos_RoundTripsTheSkeleton)
    {
        BlankDiskSpec  spec = MakeSpec (DiskFormat::Woz, BlankDiskContents::ProDos);
        vector<Byte>   woz;
        vector<Byte>   readBack;
        DiskImage      img;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));
        AssertSucceeded (WozLoader::Load (woz, img));
        AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, readBack));

        vector<Byte>  expected (NibbleFormat::kImageByteSize, 0);
        AssertSucceeded (ProDosSkeleton::Write (expected, spec.volumeName));
        ProDosSkeleton::InstallNoSystemLoader (expected);

        Assert::IsTrue (expected == readBack,
            L"the ProDOS skeleton must survive the GCR round-trip");
    }


    TEST_METHOD (Build_SectorFormats_AreDeterministic)
    {
        vector<Byte>  first;
        vector<Byte>  second;



        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33), BootPayload{}, first));
        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33), BootPayload{}, second));
        Assert::IsTrue (first == second);

        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos), BootPayload{}, first));
        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos), BootPayload{}, second));
        Assert::IsTrue (first == second);
    }


    TEST_METHOD (Build_SectorFormats_MountThroughTheStore)
    {
        DiskImageStore  store;
        vector<Byte>    dsk;
        vector<Byte>    po;



        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33), BootPayload{}, dsk));
        AssertSucceeded (store.MountFromBytes (6, 0, "new-blank.dsk", DiskFormat::Dsk, dsk));
        Assert::IsTrue (store.IsMounted (6, 0));

        AssertSucceeded (BlankDiskBuilder::Build (
            MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos), BootPayload{}, po));
        AssertSucceeded (store.MountFromBytes (6, 1, "new-blank.po", DiskFormat::Po, po));
        Assert::IsTrue (store.IsMounted (6, 1));
    }


    static vector<Byte> MakeSyntheticMaster()
    {
        // A fabricated System Master: recognizable pattern in tracks 0-2,
        // distinct junk elsewhere so a copy that over-reaches is caught.
        vector<Byte>  master (NibbleFormat::kImageByteSize, 0x5A);
        size_t        i = 0;

        for (i = 0; i < (size_t) (3 * 16 * 256); i++)
        {
            master[i] = (Byte) ((i * 11 + 5) & 0xFF);
        }

        return master;
    }


    TEST_METHOD (InstallDos_CopiesTracks0Through2Verbatim)
    {
        vector<Byte>  buffer = MakeDos33Buffer();
        vector<Byte>  master = MakeSyntheticMaster();
        size_t        i      = 0;



        AssertSucceeded (Dos33Skeleton::InstallDos (buffer, master));

        for (i = 0; i < (size_t) (3 * 16 * 256); i++)
        {
            if (buffer[i] != master[i])
            {
                Assert::Fail (L"DOS image bytes must copy verbatim");
            }
        }

        // The VTOC is untouched: catalog pointer still T17 S15.
        Assert::AreEqual ((Byte) 17, buffer[Sector (17, 0) + 0x01]);
        Assert::AreEqual ((Byte) 15, buffer[Sector (17, 0) + 0x02]);
    }


    TEST_METHOD (WriteHello_CatalogTsListDataAndBitmapAreHonest)
    {
        vector<Byte>  buffer = MakeDos33Buffer();
        size_t        entry  = Sector (17, 15) + 0x0B;
        size_t        i      = 0;



        AssertSucceeded (Dos33FileWriter::WriteHello (buffer));

        // Catalog entry: TS list at T18 S15, Applesoft, name HELLO padded
        // with high-ASCII spaces, two sectors long.
        Assert::AreEqual ((Byte) 18,   buffer[entry + 0x00]);
        Assert::AreEqual ((Byte) 15,   buffer[entry + 0x01]);
        Assert::AreEqual ((Byte) 0x02, buffer[entry + 0x02]);
        Assert::AreEqual ((Byte) 0xC8, buffer[entry + 0x03]);   // H
        Assert::AreEqual ((Byte) 0xCF, buffer[entry + 0x07]);   // O
        Assert::AreEqual ((Byte) 0xA0, buffer[entry + 0x08]);   // padding
        Assert::AreEqual ((Byte) 2,    buffer[entry + 0x21]);

        // TS list points at the one data sector.
        Assert::AreEqual ((Byte) 18, buffer[Sector (18, 15) + 0x0C]);
        Assert::AreEqual ((Byte) 14, buffer[Sector (18, 15) + 0x0D]);

        // Data sector: length 8, then the tokenized 10 REM.
        Assert::AreEqual ((Byte) 0x08, buffer[Sector (18, 14) + 0]);
        Assert::AreEqual ((Byte) 0xB2, buffer[Sector (18, 14) + 6]);

        // Bitmap: T18 loses sectors 15 and 14, keeps the rest.
        Assert::AreEqual ((Byte) 0x3F, buffer[Sector (17, 0) + 0x38 + 18 * 4]);
        Assert::AreEqual ((Byte) 0xFF, buffer[Sector (17, 0) + 0x38 + 18 * 4 + 1]);

        // Other tracks' bitmap entries are untouched.
        Assert::AreEqual ((Byte) 0xFF, buffer[Sector (17, 0) + 0x38 + 19 * 4]);

        // Nothing else on the file's track was touched.
        for (i = 0x0E; i < 256; i++)
        {
            Assert::AreEqual ((Byte) 0, buffer[Sector (18, 15) + i]);
        }
    }


    //  A volume with PRODOS and BASIC.SYSTEM files, in place of the User's Disk.
    static vector<Byte> MakeSyntheticUsersDisk()
    {
        vector<Byte>  volume = ProDosVolumeFixtures::MakeVolume ("USERS");
        vector<Byte>  written;
        FilePayload   payload;



        payload.bytes      = ProDosVolumeFixtures::MakePattern (600);
        payload.type       = 0xFF;
        payload.auxType    = 0x2000;
        payload.hasAuxType = true;

        AssertSucceeded (ProDosVolume (volume).Write (FilePath::FromName ("PRODOS"), payload, written));
        volume = written;
        AssertSucceeded (ProDosVolume (volume).Write (FilePath::FromName ("BASIC.SYSTEM"), payload, written));

        return written;
    }


    TEST_METHOD (Build_BootableProDos_PutsTheClockDriverAheadOfBasicSystem)
    {
        BlankDiskSpec  spec    = MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos, true);
        BootPayload    payload;
        vector<Byte>   proDosOrder;
        vector<Byte>   image;
        VolumeListing  listing;
        size_t         driver  = SIZE_MAX;
        size_t         basic   = SIZE_MAX;
        size_t         i       = 0;



        spec.volumeName         = "NEW";
        payload.proDosUsersDisk = MakeSyntheticUsersDisk();

        AssertSucceeded (BlankDiskBuilder::Build (spec, payload, proDosOrder));
        StockDisk800K::ToDosOrder (proDosOrder, image);
        AssertSucceeded (ProDosVolume (image).Enumerate (listing));

        for (i = 0; i < listing.entries.size(); i++)
        {
            if (listing.entries[i].name == "CASSONSC.SYSTEM") { driver = i; }
            if (listing.entries[i].name == "BASIC.SYSTEM")    { basic  = i; }
        }

        Assert::IsTrue (driver != SIZE_MAX, L"the disk has the clock driver");
        Assert::IsTrue (basic  != SIZE_MAX, L"the disk has BASIC.SYSTEM");
        Assert::IsTrue (driver < basic,     L"ProDOS runs the driver first");
    }


    TEST_METHOD (Build_BootableDos33_InstallsDosAndHello)
    {
        BlankDiskSpec  spec  = MakeSpec (DiskFormat::Woz, BlankDiskContents::Dos33, true);
        BootPayload    payload;
        vector<Byte>   woz;
        vector<Byte>   readBack;
        DiskImage      img;
        size_t         entry = Sector (17, 15) + 0x0B;
        size_t         i     = 0;



        payload.dosMasterSectors = MakeSyntheticMaster();

        AssertSucceeded (BlankDiskBuilder::Build (spec, payload, woz));
        AssertSucceeded (WozLoader::Load (woz, img));
        AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, readBack));

        // The DOS image landed in tracks 0-2...
        for (i = 0; i < (size_t) (3 * 16 * 256); i++)
        {
            if (readBack[i] != payload.dosMasterSectors[i])
            {
                Assert::Fail (L"bootable disk must carry the master's DOS tracks");
            }
        }

        // ...and the HELLO greeting is cataloged.
        Assert::AreEqual ((Byte) 0xC8, readBack[entry + 0x03]);
    }


    TEST_METHOD (Dos33Skeleton_RejectsWrongBufferSize)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        vector<Byte>                        tooSmall (100, 0);



        AssertFailed (Dos33Skeleton::Write (tooSmall, 254));
        expect.RequireCount (1);
    }

    TEST_METHOD (ValidateSpec_ProDosVolumeNameRules)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        BlankDiskSpec                       spec   = MakeSpec (DiskFormat::Po, BlankDiskContents::ProDos);



        spec.volumeName = "NEWDISK";
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (spec));

        spec.volumeName = "A.LONG.OK.NAME1";      // 15 chars, legal set
        AssertSucceeded (BlankDiskBuilder::ValidateSpec (spec));

        spec.volumeName = "";                     // empty
        AssertFailed (BlankDiskBuilder::ValidateSpec (spec));

        spec.volumeName = "1LEADINGDIGIT";        // must start with a letter
        AssertFailed (BlankDiskBuilder::ValidateSpec (spec));

        spec.volumeName = "HAS SPACE";            // illegal character
        AssertFailed (BlankDiskBuilder::ValidateSpec (spec));

        spec.volumeName = "WAY.TOO.LONG.NAME1";   // 17 chars
        AssertFailed (BlankDiskBuilder::ValidateSpec (spec));

        expect.RequireCount (4);
    }


    static void  BuildAndLoad (const BlankDiskSpec & spec, vector<Byte> & outBytes, DiskImage & outImage)
    {
        BootPayload  payload;

        AssertSucceeded (BlankDiskBuilder::Build (spec, payload, outBytes), L"the disk must build");
        AssertSucceeded (WozLoader::Load (outBytes, outImage), L"and load back");
    }

    static bool  IsFluxTrack (const DiskImage & image, int track)
    {
        int  slot = image.ResolveQuarterTrack (track * DiskImage::kQuarterTracksPerWholeTrack);

        return slot >= 0 && image.GetTrackKind (slot) == TrackKind::Flux;
    }

    TEST_METHOD (Flux_NeedsAWozContainer)
    {
        BlankDiskSpec  spec = MakeSpec (DiskFormat::Dsk, BlankDiskContents::Dos33);

        spec.fluxTrackMask = 1;
        Assert::IsTrue (BlankDiskVerdict::FluxNeedsWoz == BlankDiskBuilder::CheckSpec (spec));

        spec.format = DiskFormat::Nib;
        Assert::IsTrue (BlankDiskVerdict::FluxNeedsWoz == BlankDiskBuilder::CheckSpec (spec));

        spec.format = DiskFormat::Woz;
        Assert::IsTrue (BlankDiskVerdict::Ok == BlankDiskBuilder::CheckSpec (spec));
    }

    TEST_METHOD (Flux_EveryTrackIsFluxAndReadsTheSameSectors)
    {
        BlankDiskSpec       bitSpec  = MakeSpec (DiskFormat::Woz, BlankDiskContents::Dos33);
        BlankDiskSpec       fluxSpec = bitSpec;
        vector<Byte>        bitBytes;
        vector<Byte>        fluxBytes;
        DiskImage           bitImage;
        DiskImage           fluxImage;
        vector<Byte>        bitSectors;
        vector<Byte>        fluxSectors;
        SectorDecodeReport  report;
        int                 track    = 0;

        fluxSpec.fluxTrackMask = BlankDiskBuilder::kAllFluxTracks;

        BuildAndLoad (bitSpec,  bitBytes,  bitImage);
        BuildAndLoad (fluxSpec, fluxBytes, fluxImage);

        for (track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Assert::IsTrue (IsFluxTrack (fluxImage, track), L"every track is flux");
        }

        AssertSucceeded (VolumeImage::Load (bitBytes,  "bit.woz",  bitSectors,  report));
        AssertSucceeded (VolumeImage::Load (fluxBytes, "flux.woz", fluxSectors, report));
        Assert::IsTrue (bitSectors == fluxSectors, L"and holds the same sectors as the bit-track disk");
    }

    TEST_METHOD (Flux_OnlyTheListedTracksAreFlux)
    {
        BlankDiskSpec  spec  = MakeSpec (DiskFormat::Woz, BlankDiskContents::Dos33);
        vector<Byte>   bytes;
        DiskImage      image;
        int            track = 0;

        spec.fluxTrackMask = 0x7ull | (1ull << 17);

        BuildAndLoad (spec, bytes, image);

        for (track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            bool  listed = track <= 2 || track == 17;

            Assert::AreEqual (listed, IsFluxTrack (image, track),
                              std::format (L"track {} must be flux only if listed", track).c_str());
        }
    }

    TEST_METHOD (Flux_UnformattedTracksHoldOneTransitionEach)
    {
        BlankDiskSpec  spec  = MakeSpec (DiskFormat::Woz, BlankDiskContents::Unformatted);
        vector<Byte>   bytes;
        DiskImage      image;

        spec.fluxTrackMask = BlankDiskBuilder::kAllFluxTracks;

        BuildAndLoad (spec, bytes, image);

        Assert::IsTrue (IsFluxTrack (image, 0));
        Assert::AreEqual (static_cast<size_t> (1), image.GetFluxTrack (0).GetTransitionCount());
    }

    TEST_METHOD (Flux_OnlyWozCanHoldIt)
    {
        size_t              count      = 0;
        const DiskFormat *  containers = BlankDiskBuilder::GetWritableContainers (count);
        size_t              i          = 0;

        for (i = 0; i < count; i++)
        {
            Assert::AreEqual (containers[i] == DiskFormat::Woz, BlankDiskBuilder::CanHoldFlux (containers[i]));
        }
    }




    //  A DOS 3.3 disk with a distinct byte in every sector past the catalog,
    //  so a sector read back from the wrong place differs.
    static vector<Byte> MakePatternedDisk()
    {
        vector<Byte>  disk   = MakeDos33Buffer();
        size_t        offset = 0;

        for (offset = 18 * 16 * 256; offset < disk.size(); offset++)
        {
            disk[offset] = (Byte) ((offset * 7 + offset / 256) & 0xFF);
        }

        return disk;
    }




    TEST_METHOD (WrapInContainer_EachFormat_LoadsBackTheSectors)
    {
        vector<Byte>  disk = MakePatternedDisk();

        struct Case
        {
            DiskFormat    format;
            const char *  path;
            size_t        trackSize;
            size_t        imageSize;
        };

        const Case  cases[] =
        {
            { DiskFormat::Dsk, "out.dsk", 0,                               NibbleFormat::kImageByteSize },
            { DiskFormat::Do,  "out.do",  0,                               NibbleFormat::kImageByteSize },
            { DiskFormat::Po,  "out.po",  0,                               NibbleFormat::kImageByteSize },
            { DiskFormat::Nib, "out.nib", NibbleImageCodec::kNibTrackSize, NibbleImageCodec::kNibImageSize   },
            { DiskFormat::Nib, "out.nb2", NibbleImageCodec::kNb2TrackSize, NibbleImageCodec::kNb2ImageSize   },
            { DiskFormat::Woz, "out.woz", 0,                               0                                 },
        };

        for (const Case & c : cases)
        {
            vector<Byte>        bytes;
            vector<Byte>        sectors;
            SectorDecodeReport  report;
            std::wstring        label (c.path, c.path + strlen (c.path));

            AssertSucceeded (BlankDiskBuilder::WrapInContainer (c.format, c.trackSize, false, 0, disk, bytes));
            AssertSucceeded (VolumeImage::Load (bytes, c.path, sectors, report));

            Assert::IsTrue (sectors == disk, (label + L" loads back the disk").c_str());

            if (c.imageSize != 0)
            {
                Assert::AreEqual (c.imageSize, bytes.size(), (label + L" is its format's size").c_str());
            }
        }
    }




    TEST_METHOD (WrapInContainer_DskAndDo_AreTheSectorsInDosOrder_AndPoIsReordered)
    {
        vector<Byte>  disk = MakePatternedDisk();
        vector<Byte>  dsk;
        vector<Byte>  doImage;
        vector<Byte>  po;

        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Dsk, 0, false, 0, disk, dsk));
        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Do,  0, false, 0, disk, doImage));
        AssertSucceeded (BlankDiskBuilder::WrapInContainer (DiskFormat::Po,  0, false, 0, disk, po));

        Assert::IsTrue  (dsk == disk);
        Assert::IsTrue  (doImage == disk);
        Assert::IsFalse (po == disk, L"a .po is in ProDOS order");
    }
};
