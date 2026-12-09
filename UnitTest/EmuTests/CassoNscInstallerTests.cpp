#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Assets/AssetFetcher.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "ProDosVolumeFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstallerTests
//
//  The no-slot clock driver's assembly, its placement on a ProDOS volume, and
//  the decision to change the stock ProDOS 2.4.3 disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoNscInstallerTests)
{
public:

    static constexpr size_t  kBasicSystemBytes = 600;
    static constexpr Byte    kTypeSystem       = 0xFF;
    static constexpr Word    kBasicAuxType     = 0x2000;



    //  A blank volume with BASIC.SYSTEM on it, as the stock disk has.
    static vector<Byte> MakeVolumeWithBasicSystem()
    {
        vector<Byte>  volumeBytes = ProDosVolumeFixtures::MakeVolume ("STOCK");
        vector<Byte>  written;
        FilePayload   payload;



        payload.bytes      = ProDosVolumeFixtures::MakePattern (kBasicSystemBytes);
        payload.type       = kTypeSystem;
        payload.auxType    = kBasicAuxType;
        payload.hasAuxType = true;

        AssertSucceeded (ProDosVolume (volumeBytes).Write (FilePath::FromName ("BASIC.SYSTEM"), payload, written));

        return written;
    }





    //  The same volume in ProDOS sector order, as the stock disk's .po file is.
    static vector<Byte> MakeStockFile()
    {
        vector<Byte>  proDosOrder;



        CassoNscInstaller::ToProDosOrder (MakeVolumeWithBasicSystem(), proDosOrder);

        return proDosOrder;
    }





    TEST_METHOD (Assemble_Driver_ResidentRoutineFitsTheLanguageCardWindow)
    {
        vector<Byte>  bytes;
        std::string   errors;
        size_t        resident = 0;



        AssertSucceeded (CassoNscInstaller::Assemble (bytes, resident, errors));

        Assert::IsTrue (bytes.size() > 0,    L"The driver assembles to some bytes");
        Assert::IsTrue (resident > 0,        L"The resident routine has a size");
        Assert::IsTrue (resident <= 125,     std::format (L"The resident routine is {} bytes", resident).c_str());
    }





    TEST_METHOD (Install_IntoAVolume_PutsTheDriverAheadOfBasicSystem)
    {
        vector<Byte>   image    = MakeVolumeWithBasicSystem();
        vector<Byte>   driver;
        std::string    errors;
        size_t         resident = 0;
        VolumeListing  listing;
        FilePayload    payload;



        AssertSucceeded (CassoNscInstaller::Install (image));
        AssertSucceeded (CassoNscInstaller::Assemble (driver, resident, errors));
        AssertSucceeded (ProDosVolume (image).Enumerate (listing));

        Assert::AreEqual (size_t (2), listing.entries.size());
        Assert::AreEqual (std::string ("CASSONSC.SYSTEM"), listing.entries[0].name);
        Assert::AreEqual (std::string ("BASIC.SYSTEM"),    listing.entries[1].name);
        Assert::AreEqual (kTypeSystem, listing.entries[0].type);
        Assert::AreEqual (Word (0x2000), listing.entries[0].auxType);

        AssertSucceeded (ProDosVolume (image).Read (FilePath::FromName ("CASSONSC.SYSTEM"), payload));
        Assert::IsTrue (payload.bytes == driver, L"The file contains the assembled driver");
    }





    TEST_METHOD (Install_Twice_ChangesNothing)
    {
        vector<Byte>  image = MakeVolumeWithBasicSystem();
        vector<Byte>  first;



        AssertSucceeded (CassoNscInstaller::Install (image));

        first = image;

        AssertSucceeded (CassoNscInstaller::Install (image));

        Assert::IsTrue (image == first, L"The volume is the same after a second install");
    }





    TEST_METHOD (Install_OverAnOlderDriver_ReplacesIt)
    {
        vector<Byte>  image     = MakeVolumeWithBasicSystem();
        vector<Byte>  written;
        vector<Byte>  expected;
        FilePayload   older;
        FilePayload   installed;
        size_t        resident  = 0;
        std::string   errors;



        older.bytes      = ProDosVolumeFixtures::MakePattern (kBasicSystemBytes);
        older.type       = kTypeSystem;
        older.auxType    = CassoNscInstaller::kLoadAddress;
        older.hasAuxType = true;

        AssertSucceeded (ProDosVolume (image).Write (FilePath::FromName (CassoNscInstaller::kpszFileName), older, written));
        AssertSucceeded (CassoNscInstaller::Install (written));
        AssertSucceeded (CassoNscInstaller::Assemble (expected, resident, errors));
        AssertSucceeded (ProDosVolume (written).Read (FilePath::FromName (CassoNscInstaller::kpszFileName), installed));

        Assert::IsTrue (installed.bytes == expected, L"The driver is this build's");
    }





    TEST_METHOD (Install_LocksAndDatesTheDriver)
    {
        vector<Byte>  image     = MakeVolumeWithBasicSystem();
        FilePayload   installed;
        SYSTEMTIME    when      = {};



        when.wYear   = 2026;
        when.wMonth  = 12;
        when.wDay    = 9;
        when.wHour   = 14;
        when.wMinute = 37;

        AssertSucceeded (CassoNscInstaller::Install (image, when));
        AssertSucceeded (ProDosVolume (image).Read (FilePath::FromName (CassoNscInstaller::kpszFileName), installed));

        Assert::AreEqual (CassoNscInstaller::kLockedAccess, installed.access, L"The driver is locked");
        Assert::AreEqual ((Word) 0x3589,                    installed.modifiedDate);
        Assert::AreEqual ((Word) 0x0E25,                    installed.modifiedTime);
        Assert::AreEqual ((Word) 0x3589,                    installed.createdDate);
    }





    TEST_METHOD (Install_OverALockedOlderDriver_ReplacesIt)
    {
        vector<Byte>  image     = MakeVolumeWithBasicSystem();
        vector<Byte>  written;
        vector<Byte>  expected;
        FilePayload   older;
        FilePayload   installed;
        size_t        resident  = 0;
        std::string   errors;



        older.bytes      = ProDosVolumeFixtures::MakePattern (kBasicSystemBytes);
        older.type       = kTypeSystem;
        older.auxType    = CassoNscInstaller::kLoadAddress;
        older.hasAuxType = true;
        older.access     = CassoNscInstaller::kLockedAccess;
        older.hasAccess  = true;

        AssertSucceeded (ProDosVolume (image).Write (FilePath::FromName (CassoNscInstaller::kpszFileName), older, written));
        AssertSucceeded (CassoNscInstaller::Install (written));
        AssertSucceeded (CassoNscInstaller::Assemble (expected, resident, errors));
        AssertSucceeded (ProDosVolume (written).Read (FilePath::FromName (CassoNscInstaller::kpszFileName), installed));

        Assert::IsTrue (installed.bytes == expected, L"The driver is this build's");
    }





    TEST_METHOD (PatchStockDisk_MatchingHash_InstallsTheDriver)
    {
        vector<Byte>  stock  = MakeStockFile();
        std::string   pinned = AssetFetcher::ComputeSha256Hex (stock);
        vector<Byte>  patched;
        vector<Byte>  dosOrder;
        VolumeListing listing;



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (stock, pinned, true, patched) == CassoNscInstaller::StockDiskAction::Install);

        StockDisk800K::ToDosOrder (patched, dosOrder);
        AssertSucceeded (ProDosVolume (dosOrder).Enumerate (listing));

        Assert::AreEqual (size_t (2), listing.entries.size());
        Assert::AreEqual (std::string ("CASSONSC.SYSTEM"), listing.entries[0].name);
    }





    TEST_METHOD (PatchStockDisk_DosOrderDisk_InstallsTheDriver)
    {
        vector<Byte>  stock  = MakeVolumeWithBasicSystem();
        std::string   pinned = AssetFetcher::ComputeSha256Hex (stock);
        vector<Byte>  patched;
        VolumeListing listing;



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (stock, pinned, false, patched) == CassoNscInstaller::StockDiskAction::Install);

        AssertSucceeded (ProDosVolume (patched).Enumerate (listing));

        Assert::AreEqual (size_t (2), listing.entries.size());
        Assert::AreEqual (std::string ("CASSONSC.SYSTEM"), listing.entries[0].name);
    }





    TEST_METHOD (PatchStockDisk_OtherHash_SkipsTheDisk)
    {
        vector<Byte>  stock = MakeVolumeWithBasicSystem();
        vector<Byte>  patched (1, 0);



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (stock, std::string (64, '0'), true, patched) == CassoNscInstaller::StockDiskAction::Skip);
        Assert::IsTrue (patched.empty(), L"A skipped disk has no output bytes");
    }





    TEST_METHOD (PatchStockDisk_NoPinnedHash_SkipsTheDisk)
    {
        vector<Byte>  stock = MakeVolumeWithBasicSystem();
        vector<Byte>  patched;



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (stock, std::string(), true, patched) == CassoNscInstaller::StockDiskAction::Skip);
    }





    TEST_METHOD (PatchStockDisk_AlreadyPatchedDisk_SkipsTheDisk)
    {
        vector<Byte>  stock  = MakeStockFile();
        std::string   pinned = AssetFetcher::ComputeSha256Hex (stock);
        vector<Byte>  first;
        vector<Byte>  second;



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (stock, pinned, true, first)  == CassoNscInstaller::StockDiskAction::Install);
        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (first, pinned, true, second) == CassoNscInstaller::StockDiskAction::Skip);
    }





    TEST_METHOD (PatchStockDisk_MatchingHashButNotAProDosVolume_Fails)
    {
        vector<Byte>  junk (143360, 0x55);
        std::string   pinned = AssetFetcher::ComputeSha256Hex (junk);
        vector<Byte>  patched;



        Assert::IsTrue (CassoNscInstaller::PatchStockDisk (junk, pinned, true, patched) == CassoNscInstaller::StockDiskAction::Failed);
    }
};




