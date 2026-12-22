#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "PartitionCard.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Core/TextEncoding.h"
#include "Update/ZipArchive.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIoTests
//
//  Disk commands run on a DOS 3.3 image inside a ZIP, through the nested path
//  text, over the fake file I/O: the ZIP on the fake is rebuilt with the
//  image changed, the other member intact, and no temporary file left.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ContainerDiskFileIoTests)
{
public:

    static constexpr const char *  kZip    = "C:\\Disks\\set.zip";
    static constexpr const char *  kNested = "C:\\Disks\\set.zip|disks/blank.dsk";

    static void SeedZip (FakeDiskFileIo & io)
    {
        static constexpr Byte  kEmptyZip[22] = { 0x50, 0x4B, 0x05, 0x06 };

        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  readme = { 'h', 'i' };
        std::vector<Byte>  one;
        std::vector<Byte>  two;



        AssertSucceeded (Dos33Skeleton::Write (image, 254));
        AssertSucceeded (ZipArchive::Replace (kEmptyZip, "readme.txt", readme, one));
        AssertSucceeded (ZipArchive::Replace (one, "disks/blank.dsk", image, two));

        io.files[kZip]  = two;
        io.stamps[kZip] = FileStamp { two.size(), 100 };
    }

    static CommandLineOptions MakeOptions (CommandLineOptions::DiskOptions::Command command)
    {
        CommandLineOptions  options;



        options.subcommand     = CommandLineOptions::Subcommand::Disk;
        options.disk.command   = command;
        options.disk.imagePath = kNested;

        return options;
    }


    TEST_METHOD (Put_WritesTheFileIntoTheImageInTheZip)
    {
        FakeDiskFileIo         fake;
        ContainerDiskFileIo    io (fake);
        DiskCommandRunner      runner (io);
        DiskCommandRunner      reader (io);
        CommandLineOptions     put  = MakeOptions (CommandLineOptions::DiskOptions::Command::Put);
        std::vector<ZipEntry>  entries;



        SeedZip (fake);
        fake.files["GREET"]  = std::vector<Byte> (300, 0x41);
        fake.stamps["GREET"] = FileStamp { 300, 100 };

        put.disk.hostFile       = "GREET";
        put.disk.path           = "GREET";
        put.disk.typeName       = "B";
        put.disk.loadAddress    = 0x2000;
        put.disk.hasLoadAddress = true;

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (put).exitStatus);
        Assert::IsTrue (reader.Run (MakeOptions (CommandLineOptions::DiskOptions::Command::List)).output.find ("GREET") != std::string::npos);

        AssertSucceeded (ZipArchive::Extract (fake.files[kZip], entries));
        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::IsTrue (entries[0].data == std::vector<Byte> { 'h', 'i' });
        Assert::IsTrue (fake.HasNoTemporaryFiles());
    }


    //  The temporary file's name is longer than a ProDOS file name can be.
    TEST_METHOD (Put_WritesTheFileIntoAnImageOnAProDosImage)
    {
        static constexpr const char *  kOuter  = "C:\\Disks\\outer.po";
        static constexpr const char *  kInner  = "C:\\Disks\\outer.po|INNER.DSK";
        static constexpr uint32_t      kBlocks = 1600;

        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        DiskCommandRunner    runner (io);
        DiskCommandRunner    reader (io);
        CommandLineOptions   put    = MakeOptions (CommandLineOptions::DiskOptions::Command::Put);
        CommandLineOptions   list   = MakeOptions (CommandLineOptions::DiskOptions::Command::List);
        DiskCommandResult    result;
        FilePayload          inner;
        std::vector<Byte>    outer  = PartitionCard::MakeProDos (kBlocks, "OUTER");
        std::vector<Byte>    filled;



        inner.bytes.assign (NibbleFormat::kImageByteSize, 0);
        AssertSucceeded (Dos33Skeleton::Write (inner.bytes, 254));
        AssertSucceeded (ProDosVolume (outer).Write (FilePath::Parse ("INNER.DSK"), inner, filled));

        fake.files[kOuter]   = filled;
        fake.stamps[kOuter]  = FileStamp { filled.size(), 100 };
        fake.files["GREET"]  = std::vector<Byte> (300, 0x41);
        fake.stamps["GREET"] = FileStamp { 300, 100 };

        list.disk.imagePath     = kInner;
        put.disk.imagePath      = kInner;
        put.disk.hostFile       = "GREET";
        put.disk.path           = "GREET";
        put.disk.typeName       = "B";
        put.disk.loadAddress    = 0x2000;
        put.disk.hasLoadAddress = true;

        result = runner.Run (put);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());
        Assert::IsTrue   (reader.Run (list).output.find ("GREET") != std::string::npos);
        Assert::IsTrue   (fake.HasNoTemporaryFiles());
    }


    //  The locked flag of a 2IMG image covers the partitions on it.
    TEST_METHOD (Put_IntoAPartitionOfALocked2ImgImage_ChangesNothing)
    {
        static constexpr const char *  kDrive     = "C:\\Disks\\drive.2mg";
        static constexpr const char *  kPartition = "C:\\Disks\\drive.2mg|#2.po";

        std::vector<Byte>  card = PartitionCard::MakeCard();



        card.resize ((size_t) PartitionCard::kCardBlocks * PartitionCard::kBlock);

        for (bool isLocked : { true, false })
        {
            FakeDiskFileIo       fake;
            ContainerDiskFileIo  io (fake);
            DiskCommandRunner    runner (io);
            CommandLineOptions   put    = MakeOptions (CommandLineOptions::DiskOptions::Command::Put);
            DiskCommandResult    result;
            TwoImgHeader         header;
            std::vector<Byte>    file;
            std::wstring         message;



            header.flags      = isLocked ? TwoImgHeader::kFlagLocked : 0;
            header.format     = TwoImgHeader::kFormatProDosOrder;
            header.blockCount = PartitionCard::kCardBlocks;
            TwoImgContainer::Build (header, card, file);

            fake.files[kDrive]   = file;
            fake.stamps[kDrive]  = FileStamp { file.size(), 100 };
            fake.files["GREET"]  = std::vector<Byte> (300, 0x41);
            fake.stamps["GREET"] = FileStamp { 300, 100 };

            put.disk.imagePath      = kPartition;
            put.disk.hostFile       = "GREET";
            put.disk.path           = "GREET";
            put.disk.typeName       = "B";
            put.disk.loadAddress    = 0x2000;
            put.disk.hasLoadAddress = true;

            result  = runner.Run (put);
            message = TextEncoding::NarrowToWide (result.diagnostics);

            Assert::AreEqual (isLocked, result.exitStatus != DiskCommandResult::kClean, message.c_str());
            Assert::AreEqual (isLocked, result.diagnostics.find ("is on a write-protected disk") != std::string::npos, message.c_str());
            Assert::AreEqual (isLocked, fake.files[kDrive] == file);
            Assert::IsTrue   (fake.HasNoTemporaryFiles());
        }
    }


    TEST_METHOD (Paths_PassThroughWhenNotNested)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    bytes;



        fake.files["C:\\plain.dsk"] = { 1, 2, 3 };

        Assert::IsTrue (io.Exists ("C:\\plain.dsk"));
        AssertSucceeded (io.ReadAllBytes ("C:\\plain.dsk", bytes));
        Assert::AreEqual ((size_t) 3, bytes.size());
    }


    TEST_METHOD (CardPartition_IsReadAndWrittenInPlaceByTheInnerIo)
    {
        static constexpr const char *  kPartition = "\\\\.\\PhysicalDrive5|#1.po";

        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    read (1);
        Byte                 one[] = { 9 };



        fake.files[kPartition] = std::vector<Byte> (1024, 0);

        AssertSucceeded (io.WriteAt (kPartition, 512, one));
        AssertSucceeded (io.ReadAt  (kPartition, 512, read));

        Assert::AreEqual ((int) 9, (int) fake.files[kPartition][512]);
        Assert::AreEqual ((int) 9, (int) read[0]);
    }


    TEST_METHOD (NestedFile_ExistsReadsAndStatsTheHost)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    bytes;
        FileStamp            stamp;



        SeedZip (fake);

        Assert::IsTrue  (io.Exists (kNested));
        Assert::IsFalse (io.Exists ("C:\\Disks\\set.zip|disks/missing.dsk"));
        AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, bytes.size());
        AssertSucceeded (io.Stat (kNested, stamp));
        Assert::AreEqual ((int64_t) 100, stamp.modifiedUnix);
    }


    TEST_METHOD (NestedFile_IsReadFromTheHostOnceWhileItIsUnchanged)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    bytes;



        SeedZip (fake);

        AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        Assert::IsTrue  (io.Exists (kNested));

        Assert::AreEqual (1, fake.wholeReads, L"the ZIP is read once");
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, bytes.size());
    }


    TEST_METHOD (NestedFile_IsReadAgainAfterTheHostChanges)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    bytes;



        SeedZip (fake);

        AssertSucceeded (io.ReadAllBytes (kNested, bytes));

        fake.stamps[kZip].modifiedUnix = 200;

        AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        Assert::AreEqual (2, fake.wholeReads, L"a changed ZIP is read again");
    }


    TEST_METHOD (NestedFile_IsReadAgainAfterAWrite)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        std::vector<Byte>    bytes;



        SeedZip (fake);

        AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        AssertSucceeded (io.WriteAllBytes ("C:\\Disks\\other.dsk", bytes));
        AssertSucceeded (io.ReadAllBytes (kNested, bytes));

        Assert::AreEqual (2, fake.wholeReads, L"a write clears the saved ZIP");
    }


    TEST_METHOD (NestedFile_IsReadAgainAfterTheHostGoesUnread)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake, std::chrono::milliseconds (20));
        std::vector<Byte>    bytes;



        SeedZip (fake);

        AssertSucceeded (io.ReadAllBytes (kNested, bytes));

        // The thread that frees the cache can be starved for a while when the
        // machine is busy, so read again every 50 ms for up to a second
        // instead of once after a fixed sleep. Each gap is well past the idle time.
        for (int attempt = 0; attempt < 20 && fake.wholeReads < 2; attempt++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (50));
            AssertSucceeded (io.ReadAllBytes (kNested, bytes));
        }

        Assert::AreEqual (2, fake.wholeReads, L"an unread ZIP is freed after the idle time");
    }


    static CommandLineOptions MakePut (const char * name)
    {
        CommandLineOptions  put = MakeOptions (CommandLineOptions::DiskOptions::Command::Put);



        put.disk.hostFile       = name;
        put.disk.path           = name;
        put.disk.typeName       = "B";
        put.disk.loadAddress    = 0x2000;
        put.disk.hasLoadAddress = true;

        return put;
    }


    TEST_METHOD (Batch_SavesTheHostOnceAtTheEnd)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        DiskCommandRunner    runner (io);
        DiskCommandRunner    reader (io);
        std::string          listing;



        SeedZip (fake);
        fake.files["ONE"] = std::vector<Byte> (300, 0x41);
        fake.files["TWO"] = std::vector<Byte> (300, 0x42);

        io.BeginBatch();

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (MakePut ("ONE")).exitStatus);
        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (MakePut ("TWO")).exitStatus);
        Assert::AreEqual (0, fake.replaceCount, L"nothing is written before the batch ends");

        AssertSucceeded (io.EndBatch());
        Assert::AreEqual (1, fake.replaceCount, L"the ZIP is written once");

        listing = reader.Run (MakeOptions (CommandLineOptions::DiskOptions::Command::List)).output;
        Assert::IsTrue (listing.find ("ONE") != std::string::npos);
        Assert::IsTrue (listing.find ("TWO") != std::string::npos);
        Assert::IsTrue (fake.HasNoTemporaryFiles());
    }


    TEST_METHOD (Batch_SavesAPlainImageOnceAtTheEnd)
    {
        static constexpr const char *  kPlain = "C:\\Disks\\plain.dsk";

        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        DiskCommandRunner    runner (io);
        DiskCommandRunner    reader (io);
        CommandLineOptions   one    = MakePut ("ONE");
        CommandLineOptions   two    = MakePut ("TWO");
        CommandLineOptions   list   = MakeOptions (CommandLineOptions::DiskOptions::Command::List);
        std::vector<Byte>    image (NibbleFormat::kImageByteSize, 0);
        std::string          listing;



        AssertSucceeded (Dos33Skeleton::Write (image, 254));
        fake.files[kPlain]  = image;
        fake.stamps[kPlain] = FileStamp { image.size(), 100 };
        fake.files["ONE"]   = std::vector<Byte> (300, 0x41);
        fake.files["TWO"]   = std::vector<Byte> (300, 0x42);

        one.disk.imagePath  = kPlain;
        two.disk.imagePath  = kPlain;
        list.disk.imagePath = kPlain;

        io.BeginBatch();

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (one).exitStatus);
        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (two).exitStatus);
        Assert::AreEqual (0, fake.replaceCount, L"nothing is written before the batch ends");
        Assert::IsTrue (fake.files[kPlain] == image);

        AssertSucceeded (io.EndBatch());
        Assert::AreEqual (1, fake.replaceCount, L"the image is written once");

        listing = reader.Run (list).output;
        Assert::IsTrue (listing.find ("ONE") != std::string::npos);
        Assert::IsTrue (listing.find ("TWO") != std::string::npos);
        Assert::IsTrue (fake.HasNoTemporaryFiles());
    }


    TEST_METHOD (Batch_IsNotSavedOverAHostChangedMeanwhile)
    {
        FakeDiskFileIo       fake;
        ContainerDiskFileIo  io (fake);
        DiskCommandRunner    runner (io);
        std::vector<Byte>    before;



        SeedZip (fake);
        fake.files["ONE"] = std::vector<Byte> (300, 0x41);

        io.BeginBatch();
        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (MakePut ("ONE")).exitStatus);

        fake.stamps[kZip].modifiedUnix = 200;
        before                         = fake.files[kZip];

        Assert::AreEqual (STG_E_NOTCURRENT, io.EndBatch());
        Assert::IsTrue (fake.files[kZip] == before);
    }


    TEST_METHOD (Parse_InfersEachStepsKind)
    {
        ContainerPath  path = ContainerPath::Parse ("C:\\a.zip|b/c.shk.gz|DOCS/README");



        Assert::AreEqual ((size_t) 4, path.steps.size());
        Assert::IsTrue (path.steps[0].kind == ContainerStep::Kind::HostFile);
        Assert::IsTrue (path.steps[1].kind == ContainerStep::Kind::ZipMember);
        Assert::IsTrue (path.steps[2].kind == ContainerStep::Kind::Gzip);
        Assert::IsTrue (path.steps[3].kind == ContainerStep::Kind::ImageFile);
        Assert::AreEqual (std::string ("C:\\a.zip|b/c.shk.gz|DOCS/README"), path.ToString());
    }
};
