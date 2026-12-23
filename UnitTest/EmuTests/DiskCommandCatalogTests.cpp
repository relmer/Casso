#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CatalogDiskBuilder.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "DiskRunnerFixtures.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCommandCatalogTests
//
//  The disk commands on a DOS 3.3 catalog with section headings: entries
//  that share a name, the index that identifies one of them, and the listing.
//  The disks are built by CatalogDiskBuilder, except in the test that lists
//  the committed Merlin disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCommandCatalogTests)
{
public:

    static constexpr const char *  kNotAllowed = "--index is only allowed when identifying a specific file with a non-unique name";
    static constexpr const char *  kNotUnique  = "the name is not unique";



    static DiskCommandResult RunGet (const std::vector<Byte> & image, const std::string & path, int index)
    {
        FakeDiskFileIo      io;
        DiskCommandRunner   runner  (io);
        CommandLineOptions  options = DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::Get);



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, image);

        options.disk.path     = path;
        options.disk.hasIndex = index != 0;
        options.disk.index    = index;

        return runner.Run (options);
    }



    static std::string List (const std::vector<Byte> & image)
    {
        FakeDiskFileIo  io;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, image);

        return DiskRunnerFixtures::ListCommittedImage (io, DiskRunnerFixtures::kImage);
    }



    static bool Contains (const std::string & text, const std::string & part)
    {
        return text.find (part) != std::string::npos;
    }



    static size_t CountOf (const std::string & text, const std::string & part)
    {
        size_t  count = 0;



        for (size_t at = text.find (part); at != std::string::npos; at = text.find (part, at + 1))
        {
            count++;
        }

        return count;
    }



    TEST_METHOD (Get_ByASharedNameAlone_IsAnError)
    {
        DiskCommandResult  result = RunGet (CatalogDiskBuilder::MakeDos33(), CatalogDiskBuilder::kRule, 0);



        Assert::IsFalse (result.hasPayload);
        Assert::IsTrue  (Contains (result.diagnostics, kNotUnique));
    }



    //  The entry is a heading with no sectors, so what the read returns isn't
    //  checked.
    TEST_METHOD (Get_ByASharedNameAndItsIndex_FindsThatEntry)
    {
        DiskCommandResult  result = RunGet (CatalogDiskBuilder::MakeDos33(), CatalogDiskBuilder::kRule, CatalogDiskBuilder::kRuleIndex);



        Assert::IsFalse (Contains (result.diagnostics, kNotAllowed));
        Assert::IsFalse (Contains (result.diagnostics, kNotUnique));
        Assert::IsFalse (Contains (result.diagnostics, "does not match index"));
    }



    //  A wrong index can't select a different file, because the name is
    //  required and must match.
    TEST_METHOD (Get_ByIndex_RequiresTheEntrysName)
    {
        std::vector<Byte>  image = CatalogDiskBuilder::MakeDos33();



        Assert::IsTrue (Contains (RunGet (image, "", CatalogDiskBuilder::kRuleIndex).diagnostics, "<name>"));
        Assert::IsTrue (Contains (RunGet (image, CatalogDiskBuilder::kBinary, CatalogDiskBuilder::kRuleIndex).diagnostics,
                                  std::format ("{}: does not match index {}", CatalogDiskBuilder::kBinary, CatalogDiskBuilder::kRuleIndex)));
    }



    TEST_METHOD (Get_ByIndex_IsAnErrorForAUniqueName)
    {
        constexpr int  kPastTheCatalog = 500;

        std::vector<Byte>  image  = CatalogDiskBuilder::MakeDos33();
        DiskCommandResult  unique = RunGet (image, CatalogDiskBuilder::kHello, CatalogDiskBuilder::kHelloIndex);



        Assert::IsFalse (unique.hasPayload);
        Assert::IsTrue  (Contains (unique.diagnostics, kNotAllowed));
        Assert::IsTrue  (Contains (RunGet (image, CatalogDiskBuilder::kHello, kPastTheCatalog).diagnostics, kNotAllowed));
    }



    //  Names are unique in a ProDOS directory.
    TEST_METHOD (Get_ByIndex_IsAnErrorOnProDos)
    {
        DiskCommandResult  result = RunGet (CatalogDiskBuilder::MakeProDos(), CatalogDiskBuilder::kKernel, 1);



        Assert::IsFalse (result.hasPayload);
        Assert::IsTrue  (Contains (result.diagnostics, kNotAllowed));
    }



    TEST_METHOD (List_HasAnIndexOnlyBesideASharedName)
    {
        std::string  listing = List (CatalogDiskBuilder::MakeDos33());



        Assert::AreEqual (CatalogDiskBuilder::kSharedEntries, CountOf (listing, "  (index "));
        Assert::IsTrue   (Contains (listing, std::format ("  (index {})", CatalogDiskBuilder::kRuleIndex)));
        Assert::IsFalse  (Contains (listing, "HELLO  (index"));
        Assert::IsFalse  (Contains (listing, "UTILITY DISK  (index"));
    }



    //  A Merlin disk as it was sold, whose catalog was written by DOS 3.3 and
    //  has headings in twenty of its sixty-three entries.
    TEST_METHOD (List_OfTheMerlinDisk_HasEveryEntryWithItsHeadings)
    {
        constexpr size_t  kEntries = 63;

        FixtureProvider    fixtures;
        FakeDiskFileIo     io;
        DiskCommandRunner  runner (io);
        DiskCommandResult  result;
        std::vector<Byte>  image;



        AssertSucceeded (fixtures.OpenFixture ("Disks/Merlin-proDos2.23.dsk", image));
        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, image);

        result = runner.Run (DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::List));

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (Contains (result.output, "DISK VOLUME 254"));
        Assert::IsTrue   (Contains (result.output, "MERLIN PRO - DOS 3.3"), L"a heading is in the listing");
        Assert::IsTrue   (Contains (result.output, "*T 000 "),              L"a heading is a locked text file of no sectors");
        Assert::IsTrue   (Contains (result.output, " A 004 HELLO"));
        Assert::IsTrue   (CountOf  (result.output, "\n") >= kEntries,       L"every catalog entry is in the listing");
    }
};
