#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../EmuTests/FileMapTestImages.h"
#include "CassoLink/Diagnostics/AffectedFiles.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorInterleave.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AffectedFilesTests
//
//  The files with errors on a ProDOS and a DOS 3.3 disk, errors in free space,
//  and a disk whose catalog can't be read.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AffectedFilesTests)
{
public:

    //  A disk's sectors by physical sector, from an image in DOS order.
    static AffectedFiles::SectorList  GetSectors (const std::vector<Byte> & image)
    {
        AffectedFiles::SectorList  sectors = {};



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = image.data() + (at / 16 * 16 + (size_t) SectorInterleave::kDsk_PhysicalToFile[at % 16]) * 256;
        }

        return sectors;
    }


    static std::vector<Byte>  MakeProDos()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  bytes (3000, 0x5A);



        AssertSucceeded (ProDosSkeleton::Write (image, "TEST"));
        AssertSucceeded (ProDosFileWriter::WriteFile (image, "NOTES", 0x04, 0, bytes));

        return image;
    }


    static std::vector<Byte>  MakeDos33()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (Dos33Skeleton::Write (image, 254));
        AssertSucceeded (Dos33FileWriter::WriteHello (image));

        return image;
    }


    static size_t  FindOwner (const SectorOwners & owners, Word owner)
    {
        auto  found = std::find (owners.owners.begin(), owners.owners.end(), owner);



        Assert::IsTrue (found != owners.owners.end(), L"a sector has the owner");

        return (size_t) (found - owners.owners.begin());
    }


    //  An error in the disk's file, in free space, and in the catalog.
    static void  AssertEachPlace (const std::vector<Byte> & image, const std::string & name, const std::string & volumeName)
    {
        SectorOwners               owners  = AffectedFiles::FindOwners (GetSectors (image));
        AffectedFiles::ClassList   classes = {};
        AffectedFiles::Result      result;
        size_t                     inFile  = 0;



        Assert::IsTrue (owners.isKnown);
        Assert::AreEqual<size_t> (1, owners.files.size());
        Assert::AreEqual (name, owners.files[0]);
        Assert::AreEqual (volumeName, owners.volumeName);

        inFile = FindOwner (owners, 0);

        classes.fill (ReadClass::Good);
        classes[FindOwner (owners, SectorOwners::kFree)] = ReadClass::Unreadable;
        result = AffectedFiles::Find (owners, classes);
        Assert::IsTrue (result.IsOnlyFreeSpace());
        Assert::AreEqual (1, result.freeErrors);

        classes[inFile] = ReadClass::Weak;
        result = AffectedFiles::Find (owners, classes);
        Assert::IsFalse (result.IsOnlyFreeSpace());
        Assert::AreEqual<size_t> (1, result.files.size());
        Assert::AreEqual (name, result.files[0].name);
        Assert::AreEqual (1, result.files[0].weak);
        Assert::AreEqual (0, result.files[0].unreadable);

        classes.fill (ReadClass::Good);
        classes[FindOwner (owners, SectorOwners::kCatalog)] = ReadClass::Unreadable;
        result = AffectedFiles::Find (owners, classes);
        Assert::AreEqual (1, result.catalogErrors);
        Assert::IsFalse (result.IsOnlyFreeSpace());
    }


    TEST_METHOD (ProDosDisk_EachPlace)
    {
        AssertEachPlace (MakeProDos(), "NOTES", "/TEST");
    }


    TEST_METHOD (Dos33Disk_EachPlace)
    {
        AssertEachPlace (MakeDos33(), "HELLO", "DOS 3.3 volume 254");
    }


    //  An empty folder is one block, which is two sectors.
    TEST_METHOD (Folder_HasItsSectors)
    {
        std::vector<Byte>  image = MakeProDos();
        std::vector<Byte>  withFolder;
        ReadTestData       data;



        AssertSucceeded (ProDosVolume (image).CreateDirectory (FilePath::Parse ("GAMES"), withFolder));

        data.classes.fill (ReadClass::Good);
        data.status = DiagnosticStatus::Complete;
        data.owners = AffectedFiles::FindOwners (GetSectors (withFolder));

        Assert::AreEqual<size_t> (2, data.owners.files.size());
        Assert::AreEqual<std::string> ("GAMES", data.owners.files[1]);
        Assert::AreEqual<std::wstring> (L"2 sectors", ReadTestVerdict::GetRows (data)[1].value);

        data.classes[FindOwner (data.owners, 1)] = ReadClass::Weak;
        Assert::AreEqual<std::string> ("GAMES", AffectedFiles::Find (data.owners, data.classes).files[0].name);
    }


    //  With the catalog's sectors missing, the files aren't known, and the
    //  verdict has the rest.
    TEST_METHOD (UnreadableCatalog_HasNoKnownFiles)
    {
        for (const std::vector<Byte> & image : { MakeProDos(), MakeDos33() })
        {
            AffectedFiles::SectorList  sectors = GetSectors (image);
            SectorOwners               owners  = AffectedFiles::FindOwners (sectors);
            ReadTestData               data;



            data.classes.fill (ReadClass::Good);
            data.status = DiagnosticStatus::Complete;

            for (size_t at = 0; at < sectors.size(); at++)
            {
                if (owners.owners[at] == SectorOwners::kCatalog)
                {
                    sectors[at]      = nullptr;
                    data.classes[at] = ReadClass::Unreadable;
                }
            }

            data.owners = AffectedFiles::FindOwners (sectors);

            Assert::IsFalse (data.owners.isKnown);
            Assert::AreEqual<size_t> (1, ReadTestVerdict::GetRows (data).size());
            Assert::AreEqual<std::wstring> (L"Couldn't be checked", ReadTestVerdict::GetRows (data)[0].value);
            Assert::IsFalse (ReadTestVerdict::GetHeading (data).empty());
        }
    }


    TEST_METHOD (DiskWithNoFileSystem_HasNoKnownFiles)
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0x5A);



        Assert::IsFalse (AffectedFiles::FindOwners (GetSectors (image)).isKnown);
        Assert::IsFalse (AffectedFiles::FindOwners (AffectedFiles::SectorList()).isKnown);
    }
};





