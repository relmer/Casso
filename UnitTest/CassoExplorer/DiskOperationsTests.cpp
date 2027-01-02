#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FakeIntentChannel.h"
#include "../EmuTests/StampDiskFixtures.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/VolumeTypes.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskOperationsTests
//
//  Byte identity with the command line, verb by verb: the runner is given
//  the command line's options over one copy of an image, the facade is asked
//  for the same operation over a second copy, and the two copies -- or the
//  two payloads -- must be identical afterwards. A refusal must have the
//  runner's own words.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskOperationsTests)
{
public:
    TEST_METHOD (DescribeVolumeRefusal_WriteProtect_ExplainsTheReadOnlyMode)
    {
        std::string  text = DiskOperations::DescribeVolumeRefusal (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), VolumeKind::Cpm);



        Assert::AreEqual (std::string ("Casso Explorer opened this disk in read-only mode to prevent further damage"), text);
    }




    using Command   = CommandLineOptions::DiskOptions::Command;
    using Encoding  = CommandLineOptions::DiskOptions::Encoding;
    using Numbering = CommandLineOptions::DiskOptions::Numbering;

    static constexpr const char *  kCliImage    = "C:\\disks\\cli.dsk";
    static constexpr const char *  kFacadeImage = "C:\\disks\\facade.dsk";
    static constexpr const char *  kCliProDos   = "C:\\disks\\cli.po";
    static constexpr const char *  kFacadeProDos = "C:\\disks\\facade.po";
    static constexpr const char *  kHostText    = "C:\\host\\notes.txt";
    static constexpr const char *  kHostBinary  = "C:\\host\\odd.bin";
    static constexpr const char *  kHostListing = "C:\\host\\applesoft.txt";
    static constexpr const char *  kCliOut      = "C:\\out\\cli";
    static constexpr const char *  kFacadeOut   = "C:\\out\\facade";



    static void Seed (FakeDiskFileIo & io, const char * fixture, const char * path)
    {
        FixtureProvider  fixtures;
        vector<Byte>     bytes;

        AssertSucceeded (fixtures.OpenFixture (fixture, bytes));

        io.files[path]  = bytes;
        io.stamps[path] = FileStamp { bytes.size(), 100 };
    }



    static void SeedBoth (FakeDiskFileIo & io)
    {
        Seed (io, "CassoExplorer/dos33.dsk",          kCliImage);
        Seed (io, "CassoExplorer/dos33.dsk",          kFacadeImage);
        Seed (io, "CassoExplorer/prodos.po",          kCliProDos);
        Seed (io, "CassoExplorer/prodos.po",          kFacadeProDos);
        Seed (io, "CassoExplorer/Host/notes.txt",     kHostText);
        Seed (io, "CassoExplorer/Host/odd.bin",       kHostBinary);
        Seed (io, "CassoExplorer/Host/applesoft.txt", kHostListing);
    }



    static DiskCommandResult RunCli (FakeDiskFileIo & io, const CommandLineOptions & options)
    {
        DiskCommandRunner  runner (io);

        return runner.Run (options);
    }



    //  A clean run, or the runner's own diagnostics as the failure text.
    static void AssertCleanCli (const DiskCommandResult & result)
    {
        std::wstring  why = TextEncoding::NarrowToWide (result.diagnostics);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus, why.c_str());
    }



    static void AssertCleanFacade (const DiskOperations::Result & result)
    {
        std::wstring  why = TextEncoding::NarrowToWide (result.message);

        Assert::IsTrue (result.Succeeded(), why.c_str());
    }



    static void AssertImagesIdentical (FakeDiskFileIo & io, const char * cli, const char * facade)
    {
        Assert::IsTrue (io.files[cli] == io.files[facade], L"the two images must be byte identical");
        Assert::IsTrue (io.HasNoTemporaryFiles(), L"no temporary may be left behind");
    }



    //  The runner quotes the image path in every refusal, and the two copies
    //  have different paths by construction; everything after the path must
    //  agree word for word.
    static std::string StripImagePath (const std::string & message, const char * imagePath)
    {
        std::string  text = message;
        size_t       at   = 0;

        while ((at = text.find (imagePath)) != std::string::npos)
        {
            text.replace (at, strlen (imagePath), "<image>");
        }

        return text;
    }



    TEST_METHOD (ListAndRead_ALargeProDosImage_ReadOnlyTheBlocksTouched)
    {
        FakeDiskFileIo     io;
        DiskOperations     ops (io);
        vector<Byte>       volume ((size_t) 65535 * ProDosSkeleton::kBlockByteSize, 0);
        vector<Byte>       written;
        FilePayload        payload;
        FilePayload        back;
        VolumeListing      listing;
        VolumeKind         kind = VolumeKind::Unknown;

        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (5000, 0x5A);

        AssertSucceeded (ProDosSkeleton::Write (volume, "BIG"));
        AssertSucceeded (ProDosVolume (volume).Write (FilePath::Parse ("PROG"), payload, written));

        io.files["C:\\big.po"]  = written;
        io.stamps["C:\\big.po"] = FileStamp { written.size(), 1 };

        AssertSucceeded (ops.List ("C:\\big.po", listing, kind).hr);

        Assert::IsTrue   (kind == VolumeKind::ProDos);
        Assert::AreEqual (size_t (1), listing.entries.size());
        Assert::AreEqual (0, io.wholeReads);
        Assert::IsTrue   (io.bytesReadAt < (uint64_t) 1024 * 1024);

        AssertSucceeded (ops.Read ("C:\\big.po", "PROG", back, 0).hr);

        Assert::IsTrue   (back.bytes == payload.bytes);
        Assert::AreEqual (0, io.wholeReads);

        DiskOperations::Result  got = ops.Get ("C:\\big.po", "PROG", DiskOperations::Encoding::Verbatim, "", 0);

        AssertSucceeded (got.hr);
        Assert::IsTrue   (got.payload == payload.bytes);
        Assert::AreEqual (0, io.wholeReads);
    }


    TEST_METHOD (Get_EveryEncoding_ProducesTheSameFile)
    {
        const Encoding  encodings[] = { Encoding::Verbatim, Encoding::Text, Encoding::Basic };
        const char *    names[]     = { "PICTURE", "NOTES", "HELLO" };
        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        size_t          i = 0;

        SeedBoth (io);

        for (i = 0; i < std::size (encodings); i++)
        {
            CommandLineOptions      options   = DiskOperations::MakeOptions (Command::Get, kCliImage);
            DiskCommandResult       cli;
            DiskOperations::Result  facade;
            std::string             cliOut    = std::string (kCliOut) + std::to_string (i);
            std::string             facadeOut = std::string (kFacadeOut) + std::to_string (i);

            options.disk.path     = names[i];
            options.disk.encoding = encodings[i];
            options.disk.hostFile = cliOut;

            cli    = RunCli (io, options);
            facade = ops.Get (kFacadeImage, names[i], encodings[i], facadeOut);

            Assert::AreEqual (DiskCommandResult::kClean, cli.exitStatus);
            Assert::IsTrue   (facade.Succeeded());
            Assert::IsTrue   (io.files[cliOut] == io.files[facadeOut], L"the extracted files must match");
            Assert::AreEqual (cli.diagnostics, facade.message);
        }
    }



    TEST_METHOD (Get_WithoutAFile_YieldsTheSamePayload)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        CommandLineOptions      options = DiskOperations::MakeOptions (Command::Get, kCliImage);
        DiskCommandResult       cli;
        DiskOperations::Result  facade;

        SeedBoth (io);

        options.disk.path     = "HELLO";
        options.disk.encoding = Encoding::Basic;

        cli    = RunCli (io, options);
        facade = ops.Get (kFacadeImage, "HELLO", Encoding::Basic, "");

        Assert::IsTrue (cli.hasPayload);
        Assert::IsTrue (cli.payload == facade.payload);
    }



    TEST_METHOD (Put_TextBinaryAndBasic_ProduceTheSameImage)
    {
        FakeDiskFileIo  io;
        DiskOperations  ops (io);

        SeedBoth (io);

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::Put, kCliImage);

            options.disk.hostFile = kHostText;
            options.disk.path     = "NEWTEXT";
            options.disk.encoding = Encoding::Text;

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.Put (kFacadeImage, kHostText, "NEWTEXT", "", false, 0, Encoding::Text));
        }

        AssertImagesIdentical (io, kCliImage, kFacadeImage);

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::Put, kCliImage);

            options.disk.hostFile       = kHostBinary;
            options.disk.path           = "NEWBIN";
            options.disk.typeName       = "B";
            options.disk.hasLoadAddress = true;
            options.disk.loadAddress    = 0x6000;

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.Put (kFacadeImage, kHostBinary, "NEWBIN", "B", true, 0x6000, Encoding::Verbatim));
        }

        AssertImagesIdentical (io, kCliImage, kFacadeImage);

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::Put, kCliProDos);

            options.disk.hostFile = kHostListing;
            options.disk.path     = "NEWPROG";
            options.disk.encoding = Encoding::Basic;

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.Put (kFacadeProDos, kHostListing, "NEWPROG", "", false, 0, Encoding::Basic));
        }

        AssertImagesIdentical (io, kCliProDos, kFacadeProDos);
    }



    TEST_METHOD (Delete_ProducesTheSameImageAndTheSameRefusal)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        CommandLineOptions      options = DiskOperations::MakeOptions (Command::Delete, kCliImage);
        DiskCommandResult       cli;
        DiskOperations::Result  facade;

        SeedBoth (io);

        options.disk.path = "NOTES";

        AssertCleanCli (RunCli (io, options));
        AssertCleanFacade (ops.Delete (kFacadeImage, "NOTES"));

        AssertImagesIdentical (io, kCliImage, kFacadeImage);

        options.disk.path = "NOTES";   // gone now

        cli    = RunCli (io, options);
        facade = ops.Delete (kFacadeImage, "NOTES");

        Assert::AreEqual (DiskCommandResult::kNoOutput, cli.exitStatus);
        Assert::IsFalse  (facade.Succeeded());
        Assert::AreEqual (StripImagePath (cli.diagnostics, kCliImage), StripImagePath (facade.message, kFacadeImage),
                          L"the refusal repeats the runner's words");
    }



    TEST_METHOD (Boot_RefusesIdentically)
    {
        //  The fixture has no operating system, so both paths refuse; the
        //  refusal text is what is compared.
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        CommandLineOptions      options = DiskOperations::MakeOptions (Command::Boot, kCliImage);
        DiskCommandResult       cli;
        DiskOperations::Result  facade;

        SeedBoth (io);

        options.disk.path = "HELLO";

        cli    = RunCli (io, options);
        facade = ops.Boot (kFacadeImage, "HELLO");

        Assert::AreEqual (cli.exitStatus, facade.exitStatus);
        Assert::AreEqual (StripImagePath (cli.diagnostics, kCliImage), StripImagePath (facade.message, kFacadeImage));
        AssertImagesIdentical (io, kCliImage, kFacadeImage);
    }



    //  One format per container that can hold it: a DOS-order container
    //  takes DOS 3.3 or unformatted, a ProDOS-order one takes ProDOS, and
    //  the create path picks the container from the new name's extension.
    struct NewDiskCase
    {
        const char *  format;
        const char *  createCli;
        const char *  createFacade;
        const char *  initCli;
        const char *  initFacade;
    };

    TEST_METHOD (CreateAndInit_EveryFormat_ProduceTheSameImage)
    {
        const NewDiskCase  cases[] =
        {
            { "dos33",  "C:\\new\\cli.dsk", "C:\\new\\facade.dsk", kCliImage,  kFacadeImage  },
            { "prodos", "C:\\new\\cli.po",  "C:\\new\\facade.po",  kCliProDos, kFacadeProDos },
            { "none",   "C:\\new\\cli.woz", "C:\\new\\facade.woz", kCliImage,  kFacadeImage  },
        };
        FakeDiskFileIo     io;
        DiskOperations     ops (io);

        for (const NewDiskCase & one : cases)
        {
            CommandLineOptions              create = DiskOperations::MakeOptions (Command::Create, one.createCli);
            CommandLineOptions              init   = DiskOperations::MakeOptions (Command::Init, one.initCli);
            DiskOperations::NewDiskRequest  request;

            SeedBoth (io);

            request.formatName     = one.format;
            create.disk.formatName = one.format;
            init.disk.formatName   = one.format;

            AssertCleanCli (RunCli (io, create));
            AssertCleanFacade (ops.Create (one.createFacade, request));
            AssertImagesIdentical (io, one.createCli, one.createFacade);

            AssertCleanCli (RunCli (io, init));
            AssertCleanFacade (ops.Init (one.initFacade, request));
            AssertImagesIdentical (io, one.initCli, one.initFacade);

            io.files.clear();
            io.stamps.clear();
        }
    }



    TEST_METHOD (SectorAndBlockReadWrite_ProduceTheSameBytes)
    {
        FakeDiskFileIo  io;
        DiskOperations  ops (io);

        SeedBoth (io);

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::SectorRead, kCliImage);

            options.disk.numbering = Numbering::Logical;
            options.disk.track     = 17;
            options.disk.sector    = 0;
            options.disk.count     = 2;
            options.disk.hostFile  = "C:\\out\\cli.sec";

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.SectorRead (kFacadeImage, Numbering::Logical, 17, 0, 2, "C:\\out\\facade.sec"));
            Assert::IsTrue   (io.files["C:\\out\\cli.sec"] == io.files["C:\\out\\facade.sec"]);
        }

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::SectorWrite, kCliImage);

            options.disk.hostFile  = kHostBinary;
            options.disk.numbering = Numbering::Physical;
            options.disk.track     = 3;
            options.disk.sector    = 5;

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.SectorWrite (kFacadeImage, kHostBinary, Numbering::Physical, 3, 5));
            AssertImagesIdentical (io, kCliImage, kFacadeImage);
        }

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::BlockRead, kCliProDos);

            options.disk.block    = 2;
            options.disk.count    = 4;
            options.disk.hostFile = "C:\\out\\cli.blk";

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.BlockRead (kFacadeProDos, 2, 4, "C:\\out\\facade.blk"));
            Assert::IsTrue   (io.files["C:\\out\\cli.blk"] == io.files["C:\\out\\facade.blk"]);
        }

        {
            CommandLineOptions  options = DiskOperations::MakeOptions (Command::BlockWrite, kCliProDos);

            options.disk.hostFile = kHostBinary;
            options.disk.block    = 100;

            AssertCleanCli (RunCli (io, options));
            AssertCleanFacade (ops.BlockWrite (kFacadeProDos, kHostBinary, 100));
            AssertImagesIdentical (io, kCliProDos, kFacadeProDos);
        }
    }



    TEST_METHOD (WritePayload_MatchesARawPutOfTheSameBytes)
    {
        //  A copy between two disks lays the bytes down through the volume
        //  with no conversion; a command-line put of the same bytes with the
        //  same type and address must land identically.
        FakeDiskFileIo      io;
        DiskOperations      ops (io);
        FilePayload         payload;
        CommandLineOptions  options = DiskOperations::MakeOptions (Command::Put, kCliImage);

        SeedBoth (io);

        Assert::IsTrue (ops.Read (kFacadeImage, "ODD", payload).Succeeded());

        io.files["C:\\host\\raw.bin"]  = payload.bytes;
        io.stamps["C:\\host\\raw.bin"] = FileStamp { payload.bytes.size(), 1 };

        options.disk.hostFile       = "C:\\host\\raw.bin";
        options.disk.path           = "COPY";
        options.disk.typeName       = "B";
        options.disk.hasLoadAddress = true;
        options.disk.loadAddress    = payload.loadAddress;

        AssertCleanCli (RunCli (io, options));
        AssertCleanFacade (ops.WritePayload (kFacadeImage, "COPY", payload));

        AssertImagesIdentical (io, kCliImage, kFacadeImage);
    }



    static constexpr const char *  kPascalImage = "C:\\disks\\scenario.dsk";

    //  An Apple Pascal disk with one 1,000-byte file.
    static void SeedPascal (FakeDiskFileIo & io)
    {
        std::vector<Byte>  blank (143360, 0);
        std::vector<Byte>  image;
        FilePayload        payload;

        PascalVolume::WriteBlank ("WIZ", 0, blank);

        payload.bytes.assign (1000, 0x11);

        AssertSucceeded (PascalVolume (blank).Write (FilePath::Parse ("SCENARIO.DATA"), payload, image));

        io.files[kPascalImage]  = image;
        io.stamps[kPascalImage] = FileStamp { image.size(), 100 };
    }



    TEST_METHOD (ReadSectors_ReturnsTheDiskInDosOrder)
    {
        FakeDiskFileIo     io;
        DiskOperations     ops (io);
        std::vector<Byte>  sectors;

        SeedPascal (io);

        Assert::IsTrue  (ops.ReadSectors (kPascalImage, sectors).Succeeded());
        Assert::IsTrue  (sectors == io.files[kPascalImage]);
        Assert::IsFalse (ops.ReadSectors ("C:\\disks\\missing.dsk", sectors).Succeeded());
        Assert::IsTrue  (sectors.empty());
    }



    static constexpr const char *  kRawImage         = "C:\\disks\\raw.dsk";
    static constexpr const char *  kRawThirteenImage = "C:\\disks\\raw.d13";
    static constexpr const char *  kRawWozImage      = "C:\\disks\\raw.woz";

    static constexpr int           kEditedTrack      = 3;
    static constexpr int           kOtherTrack       = 4;
    static constexpr int           kEditedSector     = 5;
    static constexpr size_t        kSectorBytes      = 256;



    static void SeedBytes (FakeDiskFileIo & io, const char * path, const vector<Byte> & bytes)
    {
        io.files[path]  = bytes;
        io.stamps[path] = FileStamp { bytes.size(), 100 };
    }



    static void SeedWoz (FakeDiskFileIo & io, const DiskImage & image)
    {
        vector<Byte>  woz;

        AssertSucceeded (WozLoader::Serialize (image, woz));
        SeedBytes (io, kRawWozImage, woz);
    }



    //  Overwrites the data prolog of one sector on a track, so that sector
    //  can't be read.
    static void DamageSector (DiskImage & image, int track)
    {
        const Byte  prolog[] = { 0xD5, 0xAA, 0xAD };
        const Byte  sync[]   = { 0xFF, 0xFF, 0xFF };

        Assert::AreEqual (1, StampDiskFixtures::ReplaceProlog (image, track, prolog, sync, 1));
    }



    //  Bytes with no structure of any file system in them.
    static vector<Byte> MakeRawSectors (size_t size)
    {
        vector<Byte>  sectors (size);
        size_t        i = 0;

        for (i = 0; i < size; i++)
        {
            sectors[i] = (Byte) ((i / kSectorBytes) * 3 + i);
        }

        return sectors;
    }



    //  Complements each byte of one sector.
    static void EditSector (vector<Byte> & sectors, int track, int sector, int sectorsPerTrack)
    {
        size_t  at = ((size_t) track * (size_t) sectorsPerTrack + (size_t) sector) * kSectorBytes;
        size_t  i  = 0;

        for (i = 0; i < kSectorBytes; i++)
        {
            sectors[at + i] = (Byte) ~sectors[at + i];
        }
    }



    //  Reads the disk, writes it with one sector changed, and reads it again.
    static void AssertEditIsWritten (FakeDiskFileIo & io, const char * path, int sectorsPerTrack)
    {
        DiskOperations  ops (io);
        vector<Byte>    before;
        vector<Byte>    edited;
        vector<Byte>    after;
        size_t          fileBytes = io.files[path].size();

        AssertCleanFacade (ops.ReadRawSectors (path, before));
        Assert::AreEqual ((size_t) StampDiskFixtures::kTracks * (size_t) sectorsPerTrack * kSectorBytes, before.size());

        edited = before;
        EditSector (edited, kEditedTrack, kEditedSector, sectorsPerTrack);

        AssertCleanFacade (ops.WriteSectors (path, edited));
        AssertCleanFacade (ops.ReadRawSectors (path, after));

        Assert::IsTrue   (after == edited, L"the edited sector is on the disk, and every other sector is as it was");
        Assert::AreEqual (fileBytes, io.files[path].size());
        Assert::AreEqual (1, io.replaceCount);
        Assert::IsTrue   (io.HasNoTemporaryFiles());
    }



    TEST_METHOD (ReadRawSectors_AnyDisk_ReturnsItsSectors)
    {
        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        vector<Byte>    raw = MakeRawSectors (NibbleFormat::kImageByteSize);
        vector<Byte>    sectors;
        vector<Byte>    expected;

        SeedBoth (io);
        SeedBytes (io, kRawImage, raw);

        Assert::IsTrue  (ops.IsUnrecognized (kRawImage));
        Assert::IsFalse (ops.ReadSectors (kRawImage, sectors).Succeeded());

        AssertCleanFacade (ops.ReadRawSectors (kRawImage, sectors));
        Assert::IsTrue (sectors == raw);

        AssertCleanFacade (ops.ReadSectors (kFacadeProDos, expected));
        AssertCleanFacade (ops.ReadRawSectors (kFacadeProDos, sectors));
        Assert::IsTrue (sectors == expected);

        Assert::IsFalse (ops.ReadRawSectors ("C:\\disks\\missing.dsk", sectors).Succeeded());
        Assert::IsTrue  (sectors.empty());
    }



    TEST_METHOD (WriteSectors_NoFileSystem_ChangesOnlyTheEditedSectors)
    {
        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        vector<Byte>    edited = MakeRawSectors (NibbleFormat::kImageByteSize);

        SeedBytes (io, kRawImage, edited);

        EditSector (edited, kEditedTrack, kEditedSector, NibbleFormat::kSectorsPerTrack);
        EditSector (edited, kOtherTrack,  0,             NibbleFormat::kSectorsPerTrack);

        AssertCleanFacade (ops.WriteSectors (kRawImage, edited));

        Assert::IsTrue (io.files[kRawImage] == edited);
        Assert::IsTrue (io.HasNoTemporaryFiles());
    }



    TEST_METHOD (WriteSectors_ProDosOrder_ReadsBackAsEdited)
    {
        FakeDiskFileIo  io;

        SeedBoth (io);
        AssertEditIsWritten (io, kFacadeProDos, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (WriteSectors_AnotherSize_FailsWithNoWrite)
    {
        const size_t    sizes[] = { 0, NibbleFormat::kImageByteSize - 1, NibbleFormat::kImageByteSize + kSectorBytes, ThirteenSectorCodec::kImageByteSize };
        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        vector<Byte>    before  = MakeRawSectors (NibbleFormat::kImageByteSize);

        SeedBytes (io, kRawImage, before);

        for (size_t size : sizes)
        {
            DiskOperations::Result  result = ops.WriteSectors (kRawImage, vector<Byte> (size, 0));

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), result.hr);
            Assert::IsFalse  (result.message.empty());
            Assert::AreEqual (0, io.writeCount);
            Assert::IsTrue   (io.files[kRawImage] == before);
        }
    }



    TEST_METHOD (WriteSectors_AFailedCommit_LeavesTheImageAndReportsTheReason)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        vector<Byte>            before = MakeRawSectors (NibbleFormat::kImageByteSize);
        vector<Byte>            edited = before;
        DiskOperations::Result  result;

        SeedBytes (io, kRawImage, before);
        EditSector (edited, kEditedTrack, kEditedSector, NibbleFormat::kSectorsPerTrack);

        io.failNextReplace  = true;
        io.nextReplaceError = HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);

        result = ops.WriteSectors (kRawImage, edited);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), result.hr);
        Assert::IsTrue   (result.message.find ("is write-protected") != std::string::npos);
        Assert::IsTrue   (io.files[kRawImage] == before);
        Assert::IsTrue   (io.HasNoTemporaryFiles());
    }



    TEST_METHOD (WriteSectors_AD13File_ReadsBackAsEdited)
    {
        FakeDiskFileIo  io;

        SeedBytes (io, kRawThirteenImage, MakeRawSectors (ThirteenSectorCodec::kImageByteSize));
        AssertEditIsWritten (io, kRawThirteenImage, ThirteenSectorCodec::kSectorsPerTrack);
    }



    TEST_METHOD (WriteSectors_AThirteenSectorWoz_ReadsBackAsEdited)
    {
        FakeDiskFileIo  io;
        DiskImage       image;

        StampDiskFixtures::MakeThirteenSector (image);
        SeedWoz (io, image);
        AssertEditIsWritten (io, kRawWozImage, ThirteenSectorCodec::kSectorsPerTrack);
    }



    TEST_METHOD (WriteSectors_ASixteenSectorWoz_ReadsBackAsEdited)
    {
        FakeDiskFileIo  io;
        DiskImage       image;

        StampDiskFixtures::MakeSixteenSector (image);
        SeedWoz (io, image);
        AssertEditIsWritten (io, kRawWozImage, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (WriteSectors_AnUnreadableSectorOnAnotherTrack_DoesNotStopTheWrite)
    {
        FakeDiskFileIo  io;
        DiskImage       image;

        StampDiskFixtures::MakeSixteenSector (image);
        DamageSector (image, kOtherTrack);
        SeedWoz (io, image);
        AssertEditIsWritten (io, kRawWozImage, NibbleFormat::kSectorsPerTrack);
    }



    TEST_METHOD (WriteSectors_AnUnreadableSectorOnTheChangedTrack_FailsWithNoWrite)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        DiskImage               image;
        vector<Byte>            before;
        vector<Byte>            edited;
        DiskOperations::Result  result;

        StampDiskFixtures::MakeSixteenSector (image);
        DamageSector (image, kEditedTrack);
        SeedWoz (io, image);
        before = io.files[kRawWozImage];

        AssertCleanFacade (ops.ReadRawSectors (kRawWozImage, edited));
        Assert::AreEqual ((size_t) NibbleFormat::kImageByteSize, edited.size());
        EditSector (edited, kEditedTrack, kEditedSector, NibbleFormat::kSectorsPerTrack);

        result = ops.WriteSectors (kRawWozImage, edited);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED), result.hr);
        Assert::IsTrue   (result.message.find ("track 3 does not decode") != std::string::npos);
        Assert::AreEqual (0, io.writeCount);
        Assert::IsTrue   (io.files[kRawWozImage] == before);
    }



    TEST_METHOD (RewriteFile_CommitsTheNewBytes)
    {
        FakeDiskFileIo     io;
        DiskOperations     ops (io);
        std::vector<Byte>  bytes (1000, 0x22);
        FilePayload        read;

        SeedPascal (io);

        AssertCleanFacade (ops.RewriteFile (kPascalImage, "SCENARIO.DATA", bytes));

        Assert::IsTrue (ops.Read (kPascalImage, "SCENARIO.DATA", read).Succeeded());
        Assert::IsTrue (read.bytes == bytes);
        Assert::IsTrue (io.HasNoTemporaryFiles());
    }



    TEST_METHOD (RewriteFile_ARefusedCommitLeavesTheImage)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        std::vector<Byte>       bytes (1000, 0x22);
        std::vector<Byte>       before;
        DiskOperations::Result  result;

        SeedPascal (io);
        before             = io.files[kPascalImage];
        io.failNextReplace = true;

        result = ops.RewriteFile (kPascalImage, "SCENARIO.DATA", bytes);

        Assert::IsFalse (result.Succeeded());
        Assert::IsTrue  (io.files[kPascalImage] == before);
        Assert::IsTrue  (io.HasNoTemporaryFiles());
    }



    TEST_METHOD (RewriteFile_RefusesADiskThatIsNotPascal)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        std::vector<Byte>       before;
        DiskOperations::Result  result;

        SeedBoth (io);
        before = io.files[kFacadeImage];

        result = ops.RewriteFile (kFacadeImage, "HELLO", std::vector<Byte> (10, 0));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), result.hr);
        Assert::IsTrue   (io.files[kFacadeImage] == before);
    }



    TEST_METHOD (ListReadAndRename_GoThroughTheVolume)
    {
        FakeDiskFileIo          io;
        DiskOperations          ops (io);
        VolumeListing           listing;
        VolumeKind              kind = VolumeKind::Unknown;
        DiskOperations::Result  result;

        SeedBoth (io);

        AssertCleanFacade (ops.List (kFacadeImage, listing, kind));
        Assert::IsTrue   (kind == VolumeKind::Dos33);
        Assert::AreEqual ((size_t) 7, listing.entries.size());

        AssertCleanFacade (ops.Rename (kFacadeImage, "NOTES", "MEMO"));
        AssertCleanFacade (ops.List (kFacadeImage, listing, kind));
        Assert::AreEqual (std::string ("MEMO"), listing.entries[1].name);

        result = ops.Rename (kFacadeImage, "MEMO", "HELLO");

        Assert::IsFalse (result.Succeeded());
        Assert::IsTrue  (result.message.find ("Unable to rename MEMO to HELLO: another file on this volume has that name") != std::string::npos);
        Assert::IsTrue  (io.HasNoTemporaryFiles());
    }


    TEST_METHOD (EveryWrite_TellsARunningEmulatorToReload)
    {
        FakeDiskFileIo     io;
        FakeIntentChannel  channel;
        DiskOperations     ops (io);
        VolumeListing      listing;
        VolumeKind         kind = VolumeKind::Unknown;

        SeedBoth (io);
        ops.SetIntentChannel (&channel);

        AssertCleanFacade (ops.List (kFacadeImage, listing, kind));
        Assert::IsTrue (channel.stated.empty(), L"Reading changes nothing");

        //  Through the runner, through the volume layer, and a new directory.
        AssertCleanFacade (ops.Delete (kFacadeImage, "NOTES"));
        AssertCleanFacade (ops.Rename (kFacadeImage, "HELLO", "GREETING"));
        AssertCleanFacade (ops.Mkdir  (kFacadeProDos, "NEWDIR"));

        Assert::AreEqual ((size_t) 3, channel.stated.size());

        for (const FakeIntentChannel::Stated & stated : channel.stated)
        {
            Assert::IsTrue (stated.intent == ExternalChangeIntent::ReloadInPlace);
        }

        Assert::AreEqual (std::string (kFacadeProDos), channel.stated[2].imagePath);
    }

    //  Reads that follow one another on a large image read its catalog once,
    //  and a write between them opens the image again.
    TEST_METHOD (Read_ReusesALargeImageUntilAWrite)
    {
        constexpr size_t  k40MBSectors = 81920;
        constexpr size_t  kFileBytes   = 4096;

        FakeDiskFileIo  io;
        DiskOperations  ops (io);
        vector<Byte>    image;
        FilePayload     source;
        FilePayload     read;
        uint64_t        firstRead  = 0;
        uint64_t        secondRead = 0;
        HRESULT         hrGone     = S_OK;



        AssertSucceeded (HfsWriter::Format (image, k40MBSectors, "Big"));

        source.bytes.assign (kFileBytes, 0x5A);
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("A"), source));
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("B"), source));

        io.files["big.hdv"]  = image;
        io.stamps["big.hdv"] = FileStamp { image.size(), 100 };

        AssertCleanFacade (ops.Read ("big.hdv", "A", read));
        firstRead = io.bytesReadAt;

        AssertCleanFacade (ops.Read ("big.hdv", "B", read));
        secondRead = io.bytesReadAt - firstRead;

        Assert::IsTrue (read.bytes == source.bytes);
        Assert::IsTrue (secondRead <= kFileBytes * 2, L"the second read reads only the file");

        AssertCleanFacade (ops.Delete ("big.hdv", "A"));
        hrGone = ops.Read ("big.hdv", "A", read).hr;
        Assert::IsTrue (FAILED (hrGone), L"the deleted file is gone");
    }
};