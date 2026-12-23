#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CatalogDiskBuilder.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "DiskRunnerFixtures.h"
#include "FakeDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCommandBootTests
//
//  The disk command that sets a disk's startup program, on DOS 3.3 and on
//  ProDOS, and the create command's --bootable for a ProDOS volume larger
//  than a floppy. The disks are built by CatalogDiskBuilder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCommandBootTests)
{
public:

    static constexpr const char *  kNewProgram = "BOOTME";
    static constexpr const char *  kNewSystem  = "CASSO.SYSTEM";
    static constexpr const char *  kLargeImage = "big.hdv";
    static constexpr const char *  kMaster     = "master.dsk";



    static std::string GetGreetingName (const std::vector<Byte> & image)
    {
        size_t       at   = CatalogDiskBuilder::GetGreetingOffset();
        std::string  name;



        for (size_t i = 0; i < CatalogDiskBuilder::kNameFieldBytes; i++)
        {
            name += (char) (image[at + i] & ~CatalogDiskBuilder::kHighBit);
        }

        while (!name.empty() && name.back() == ' ')
        {
            name.pop_back();
        }

        return name;
    }



    //  The field byte for byte: a booting DOS compares it with the names in
    //  the catalog, which are high ASCII padded with high-ASCII spaces.
    static void AssertGreetingField (const std::vector<Byte> & image, const std::string & name)
    {
        size_t  at = CatalogDiskBuilder::GetGreetingOffset();



        for (size_t i = 0; i < CatalogDiskBuilder::kNameFieldBytes; i++)
        {
            Byte  expected = i < name.size() ? (Byte) (name[i] | CatalogDiskBuilder::kHighBit) : CatalogDiskBuilder::kHighSpace;

            Assert::AreEqual ((int) expected, (int) image[at + i], std::format (L"byte {} of the startup program's name", i).c_str());
        }
    }



    static DiskCommandResult RunBoot (FakeDiskFileIo & io, const char * image, const char * path)
    {
        DiskCommandRunner   runner  (io);
        CommandLineOptions  options = DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::Boot, image);



        options.disk.path = path;

        return runner.Run (options);
    }



    //  A new file on the image, of the type given.
    static void Put (FakeDiskFileIo & io, const char * image, const char * name, const char * type)
    {
        constexpr size_t  kProgramBytes = 60;

        DiskCommandRunner   runner  (io);
        CommandLineOptions  options = DiskRunnerFixtures::MakePutOptions (image, DiskRunnerFixtures::kHostFile, name);



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kHostFile, DiskRunnerFixtures::MakePayload (kProgramBytes));

        options.disk.typeName = type;

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (options).exitStatus, L"the program is on the disk");
    }



    //  Both names must be in the listing, in this order.
    static void AssertListedBefore (const std::string & listing, const std::string & first, const std::string & second)
    {
        size_t  firstAt  = listing.find (first);
        size_t  secondAt = listing.find (second);



        Assert::IsTrue (firstAt  != std::string::npos, L"the first name is in the listing");
        Assert::IsTrue (secondAt != std::string::npos, L"the second name is in the listing");
        Assert::IsTrue (firstAt < secondAt,            L"the names are in order");
    }



    //  A command that failed, with the disk as it was.
    static void AssertFailedAndUnwritten (FakeDiskFileIo & io, const DiskCommandResult & result, const char * image, const std::vector<Byte> & original)
    {
        Assert::AreEqual (DiskCommandResult::kNoOutput, result.exitStatus);
        DiskRunnerFixtures::AssertNamesNoPlatformCode (result.diagnostics);
        DiskRunnerFixtures::AssertImageMatches (io, image, original);
    }



    static DiskCommandResult RunCreateBootable (FakeDiskFileIo & io, const char * size, const char * format)
    {
        DiskCommandRunner   runner  (io);
        CommandLineOptions  options = DiskRunnerFixtures::MakeCreate (kLargeImage);



        DiskRunnerFixtures::SeedFile (io, kMaster, CatalogDiskBuilder::MakeProDosMaster());

        options.disk.sizeName     = size;
        options.disk.formatName   = format;
        options.disk.bootable     = true;
        options.disk.bootableFrom = kMaster;

        return runner.Run (options);
    }



    static void CheckBootableVolume (const char * size)
    {
        constexpr size_t  kBootBytes = 2 * 512;

        FakeDiskFileIo     io;
        DiskCommandResult  made    = RunCreateBootable (io, size, "prodos");
        std::string        listing;



        Assert::AreEqual (DiskCommandResult::kClean, made.exitStatus, TextEncoding::NarrowToWide (made.output + made.diagnostics).c_str());
        Assert::IsTrue   (made.output.find (", bootable") != std::string::npos, TextEncoding::NarrowToWide (made.output).c_str());

        for (size_t i = 0; i < kBootBytes; i++)
        {
            Byte  expected = CatalogDiskBuilder::GetLoaderByte ((int) (i / 512), i % 512);

            Assert::AreEqual ((int) expected, (int) io.files[kLargeImage][i], L"the boot blocks are the master's");
        }

        listing = DiskRunnerFixtures::ListCommittedImage (io, kLargeImage);

        AssertListedBefore (listing, CatalogDiskBuilder::kKernel, CatalogDiskBuilder::kBasicSystem);
        Assert::IsTrue     (listing.find ("Not bootable") == std::string::npos);
    }



    TEST_METHOD (Boot_Dos33_SetsTheNameABootingDosReads)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, CatalogDiskBuilder::MakeDos33());
        Put (io, DiskRunnerFixtures::kImage, kNewProgram, "A");

        Assert::AreEqual (std::string (CatalogDiskBuilder::kHello), GetGreetingName (io.files[DiskRunnerFixtures::kImage]));

        result = RunBoot (io, DiskRunnerFixtures::kImage, kNewProgram);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::AreEqual (std::string(), result.diagnostics);
        Assert::IsTrue   (io.HasNoTemporaryFiles());

        AssertGreetingField (io.files[DiskRunnerFixtures::kImage], kNewProgram);

        Assert::IsTrue (DiskRunnerFixtures::ListCommittedImage (io, DiskRunnerFixtures::kImage).find (" A 004 HELLO") != std::string::npos,
                        L"the earlier startup program is on the disk");
    }



    //  DOS 3.3 starts its startup program with RUN, so a disk set to start a
    //  binary boots without running it.
    TEST_METHOD (Boot_Dos33_ABinary_IsAnError)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  original = CatalogDiskBuilder::MakeDos33();
        DiskCommandResult  result;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, original);

        result = RunBoot (io, DiskRunnerFixtures::kImage, CatalogDiskBuilder::kBinary);

        AssertFailedAndUnwritten (io, result, DiskRunnerFixtures::kImage, original);
        Assert::IsTrue (result.diagnostics.find ("RUN") != std::string::npos);
        Assert::IsTrue (result.diagnostics.find (CatalogDiskBuilder::kBinary) != std::string::npos);
    }



    TEST_METHOD (Boot_Dos33_AMissingFile_IsAnErrorWithItsName)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  original = CatalogDiskBuilder::MakeDos33();
        DiskCommandResult  result;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, original);

        result = RunBoot (io, DiskRunnerFixtures::kImage, "NOSUCHFILE");

        AssertFailedAndUnwritten (io, result, DiskRunnerFixtures::kImage, original);
        Assert::IsTrue (result.diagnostics.find ("NOSUCHFILE") != std::string::npos);
        Assert::IsTrue (result.diagnostics.find (DiskRunnerFixtures::kImage) != std::string::npos);
        Assert::IsTrue (result.diagnostics.find ("is not on this volume") != std::string::npos);
    }



    //  ProDOS starts the first system program in the volume directory, so a
    //  file of another type moved to the front would be passed over.
    TEST_METHOD (Boot_ProDos_AFileThatIsNoSystemProgram_IsAnError)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  original = CatalogDiskBuilder::MakeProDos();
        DiskCommandResult  result;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kProImage, original);

        result = RunBoot (io, DiskRunnerFixtures::kProImage, CatalogDiskBuilder::kDataFile);

        AssertFailedAndUnwritten (io, result, DiskRunnerFixtures::kProImage, original);
        Assert::IsTrue (result.diagnostics.find (CatalogDiskBuilder::kDataFile) != std::string::npos);
        Assert::IsTrue (result.diagnostics.find ("type SYS") != std::string::npos);
    }



    TEST_METHOD (Boot_ProDos_MovesANewSystemProgramAheadOfTheFirst)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;
        std::string        listing;



        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kProImage, CatalogDiskBuilder::MakeProDos());
        Put (io, DiskRunnerFixtures::kProImage, kNewSystem, "SYS");

        AssertListedBefore (DiskRunnerFixtures::ListCommittedImage (io, DiskRunnerFixtures::kProImage), CatalogDiskBuilder::kFirstSystem, kNewSystem);

        result = RunBoot (io, DiskRunnerFixtures::kProImage, kNewSystem);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::AreEqual (std::string(), result.diagnostics);
        Assert::IsTrue   (io.HasNoTemporaryFiles());

        listing = DiskRunnerFixtures::ListCommittedImage (io, DiskRunnerFixtures::kProImage);

        AssertListedBefore (listing, kNewSystem, CatalogDiskBuilder::kFirstSystem);
        Assert::IsTrue     (listing.find (CatalogDiskBuilder::kDataFile) != std::string::npos, L"every other file is on the disk");
    }



    TEST_METHOD (Create_Bootable_AnEightHundredKVolume)
    {
        CheckBootableVolume ("800K");
    }



    //  The largest volume, which a hard drive card starts from.
    TEST_METHOD (Create_Bootable_AThirtyTwoMegabyteVolume)
    {
        CheckBootableVolume ("32M");
    }



    TEST_METHOD (Create_Bootable_AnHfsVolume_IsAnError)
    {
        FakeDiskFileIo  io;



        Assert::AreEqual (DiskCommandResult::kNoOutput, RunCreateBootable (io, "800K", "hfs").exitStatus);
        Assert::IsFalse  (io.Exists (kLargeImage));
    }
};
