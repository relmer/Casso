#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Devices/Disk/FilePath.h"
#include "DiskRunnerFixtures.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCommandFileTests
//
//  The disk commands on volumes with files: get to standard output and to a
//  host file, with and without a conversion, the DOS 3.3 and ProDOS
//  listings, and a verbatim put over a file. The volumes are built in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCommandFileTests)
{
public:

    static constexpr const char *  kBinaryName       = "MAKE DUMP";
    static constexpr const char *  kTextName         = "T.SENDMSG";
    static constexpr const char *  kSmallName        = "MERLIN";
    static constexpr const char *  kSlashName        = "/HELLO";
    static constexpr const char *  kSystemName       = "MERLIN.SYSTEM";
    static constexpr const char *  kKernelName       = "PRODOS";
    static constexpr size_t        kBinaryBytes      = 589;       // with its 4-byte header, three sectors and a track/sector list
    static constexpr size_t        kSystemBytes      = 18432;     // 36 blocks and an index block
    static constexpr size_t        kSmallBytes       = 600;
    static constexpr Word          kBinaryAddress    = 0x9000;
    static constexpr Word          kSystemAddress    = 0x2000;
    static constexpr Byte          kHighBit          = 0x80;
    static constexpr size_t        kBootSectorBytes  = 256;
    static constexpr size_t        kBootSectors      = 3 * 16;    // tracks 0 to 2



    static void WriteDos (vector<Byte> & ioImage, const char * name, const FilePayload & payload)
    {
        vector<Byte>  next;



        AssertSucceeded (Dos33Volume (ioImage).Write (FilePath::Parse (name), payload, next));

        ioImage = std::move (next);
    }



    static void WriteProDos (vector<Byte> & ioImage, const char * path, const FilePayload & payload)
    {
        vector<Byte>  next;



        AssertSucceeded (ProDosVolume (ioImage).Write (FilePath::Parse (path), payload, next));

        ioImage = std::move (next);
    }



    static FilePayload MakeFile (Byte type, size_t bytes, Word loadAddress = 0)
    {
        FilePayload  payload;



        payload.bytes          = DiskRunnerFixtures::MakePayload (bytes);
        payload.type           = type;
        payload.loadAddress    = loadAddress;
        payload.hasLoadAddress = loadAddress != 0;

        return payload;
    }



    //  Two lines of text as an Apple II editor stores them: each character
    //  with its high bit set, and a carriage return after each line.
    static FilePayload MakeAppleText()
    {
        FilePayload  payload;



        payload.type = Dos33Volume::kTypeText;

        for (char ch : std::string_view ("SEND A MESSAGE\rTO THE PRINTER\r"))
        {
            payload.bytes.push_back ((Byte) (ch | kHighBit));
        }

        return payload;
    }



    //  A DOS 3.3 disk with a binary, a text file, a small binary and a
    //  program whose name starts with a slash. Tracks 0 to 2 aren't empty,
    //  as on a disk with DOS.
    static void SeedDos33 (FakeDiskFileIo & io)
    {
        vector<Byte>  image = DiskRunnerFixtures::MakeBlankDos33Image();



        std::fill_n (image.begin(), kBootSectors * kBootSectorBytes, (Byte) 0xA9);

        WriteDos (image, kBinaryName, MakeFile (Dos33Volume::kTypeBinary, kBinaryBytes, kBinaryAddress));
        WriteDos (image, kTextName,   MakeAppleText());
        WriteDos (image, kSmallName,  MakeFile (Dos33Volume::kTypeBinary, kSmallBytes, kBinaryAddress));
        WriteDos (image, kSlashName,  MakeFile (Dos33Volume::kTypeApplesoft, kSmallBytes));

        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, image);
    }



    //  A ProDOS disk with PRODOS and a locked system program.
    static void SeedProDos (FakeDiskFileIo & io)
    {
        vector<Byte>  image  = DiskRunnerFixtures::MakeBlankProDosDsk();
        FilePayload   system = MakeFile (ProDosVolume::kTypeSystem, kSystemBytes);



        system.auxType    = kSystemAddress;
        system.hasAuxType = true;
        system.access     = FilePayload::kAccessLocked;
        system.hasAccess  = true;

        WriteProDos (image, kKernelName, MakeFile (ProDosVolume::kTypeSystem, kSmallBytes));
        WriteProDos (image, kSystemName, system);

        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kImage, image);
    }



    static DiskCommandResult RunGet (FakeDiskFileIo                             & io,
                                     const char                                 * name,
                                     const char                                 * hostFile = "",
                                     CommandLineOptions::DiskOptions::Encoding    encoding = CommandLineOptions::DiskOptions::Encoding::Verbatim)
    {
        CommandLineOptions  options = DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::Get);



        options.disk.path     = name;
        options.disk.hostFile = hostFile;
        options.disk.encoding = encoding;

        return DiskCommandRunner (io).Run (options);
    }



    static DiskCommandResult RunList (FakeDiskFileIo & io, bool recurse = false)
    {
        CommandLineOptions  options = DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::List);



        options.disk.recurse = recurse;

        return DiskCommandRunner (io).Run (options);
    }



    static void MakeDirectories (FakeDiskFileIo & io, const char * path)
    {
        CommandLineOptions  options = DiskRunnerFixtures::MakeOptions (CommandLineOptions::DiskOptions::Command::Mkdir);



        options.disk.path = path;

        Assert::AreEqual (DiskCommandResult::kClean, DiskCommandRunner (io).Run (options).exitStatus);
    }



    //  The options for a put of the host file over the binary, unconverted.
    static CommandLineOptions MakeVerbatimPut()
    {
        CommandLineOptions  options = DiskRunnerFixtures::MakePutOptions (DiskRunnerFixtures::kImage, DiskRunnerFixtures::kHostFile, kBinaryName);



        options.disk.typeName       = "B";
        options.disk.loadAddress    = kBinaryAddress;
        options.disk.hasLoadAddress = true;
        options.disk.encoding       = CommandLineOptions::DiskOptions::Encoding::Verbatim;

        return options;
    }



    //  The free-space report at the end of a listing, after a blank line.
    static std::string GetFreeSpaceLine (const std::string & listing)
    {
        size_t  at = listing.rfind ("\n\n");



        Assert::IsTrue (at != std::string::npos, L"the listing has a free-space report");

        return listing.substr (at);
    }



    TEST_METHOD (Get_WithNoOutputFile_ReturnsPayloadForStandardOutput)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunGet (io, kBinaryName);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.hasPayload, L"the payload is returned for the caller to write");
        Assert::IsTrue   (result.payload == DiskRunnerFixtures::MakePayload (kBinaryBytes));
        Assert::AreEqual ((size_t) 1, io.files.size(), L"no file was written to the host");
    }



    TEST_METHOD (Get_WithOutputFile_WritesThroughTheSeam)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunGet (io, kBinaryName, "C:\\out.bin");

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsFalse  (result.hasPayload, L"a file written to the host isn't written to standard output too");
        Assert::AreEqual ((size_t) 1, io.files.count ("C:\\out.bin"));
        Assert::IsTrue   (io.files["C:\\out.bin"] == DiskRunnerFixtures::MakePayload (kBinaryBytes));
    }



    //  On the diagnostic stream, the load address doesn't mix with a file
    //  piped from standard output.
    TEST_METHOD (Get_ReportsTheLoadAddressOnTheErrorStream)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunGet (io, kBinaryName);

        Assert::IsTrue (result.diagnostics.find ("$9000") != std::string::npos, L"the load address is reported");
        Assert::IsTrue (result.output.empty(), L"standard output has the file and nothing else");
    }



    TEST_METHOD (Get_WithText_ConvertsFromAppleTextToHostText)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  verbatim;
        DiskCommandResult  converted;
        std::string        text;



        SeedDos33 (io);

        verbatim  = RunGet (io, kTextName);
        converted = RunGet (io, kTextName, "", CommandLineOptions::DiskOptions::Encoding::Text);

        Assert::AreEqual (DiskCommandResult::kClean, verbatim.exitStatus);
        Assert::AreEqual (DiskCommandResult::kClean, converted.exitStatus);
        Assert::IsTrue   (verbatim.payload == MakeAppleText().bytes, L"a get with no conversion returns the stored bytes");

        text.assign (converted.payload.begin(), converted.payload.end());
        std::erase (text, '\r');

        Assert::AreEqual (std::string ("SEND A MESSAGE\nTO THE PRINTER\n"), text);
    }



    TEST_METHOD (Get_WithBasicOnAFileThatIsNoProgram_IsRefusedRatherThanRenderingGarbage)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunGet (io, kTextName, "", CommandLineOptions::DiskOptions::Encoding::Basic);

        Assert::AreEqual (DiskCommandResult::kNoOutput, result.exitStatus);
        Assert::IsFalse  (result.hasPayload, L"a failed conversion doesn't return a file");
        Assert::IsTrue   (result.diagnostics.find ("--basic") != std::string::npos, L"the message includes the flag");

        DiskRunnerFixtures::AssertNamesNoPlatformCode (result.diagnostics);
    }



    TEST_METHOD (Get_WithText_ToAHostFile_ConvertsThereToo)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  piped;
        DiskCommandResult  written;



        SeedDos33 (io);

        piped   = RunGet (io, kTextName, "",            CommandLineOptions::DiskOptions::Encoding::Text);
        written = RunGet (io, kTextName, "C:\\out.txt", CommandLineOptions::DiskOptions::Encoding::Text);

        Assert::AreEqual (DiskCommandResult::kClean, written.exitStatus);
        Assert::AreEqual ((size_t) 1, io.files.count ("C:\\out.txt"));
        Assert::IsFalse  (piped.payload.empty());
        Assert::IsTrue   (piped.payload != MakeAppleText().bytes, L"the text is converted");
        Assert::IsTrue   (io.files["C:\\out.txt"] == piped.payload, L"the same conversion for a file and for standard output");
    }



    //  A recursive listing's name column is as wide as its longest path, so
    //  every type is in the same column.
    TEST_METHOD (List_Recurse_AlignsTheColumnsToTheLongestPath)
    {
        FakeDiskFileIo      io;
        DiskCommandResult   result;
        std::istringstream  lines;
        std::string         line;
        size_t              column = std::string::npos;
        size_t              type   = 0;
        size_t              rows   = 0;



        SeedProDos (io);
        MakeDirectories (io, "GRAPHICS.FOLDER/PRINTSHOP.ITEMS");

        result = RunList (io, true);
        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);

        lines.str (result.output);

        while (std::getline (lines, line))
        {
            type = line.find (" $");

            if (line.find ("eof=") != std::string::npos)
            {
                Assert::IsTrue (column == std::string::npos || type == column, TextEncoding::NarrowToWide (line).c_str());
                Assert::IsTrue (line.find ("PRINTSHOP.ITEMSDIR") == std::string::npos);

                column = type;
                rows++;
            }
        }

        Assert::IsTrue (rows > 2);
    }



    TEST_METHOD (List_WithRecurse_WritesAFullPathPerRow)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedProDos (io);
        MakeDirectories (io, "GRAPHICS.FOLDER/ITEMS");

        result = RunList (io, true);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.output.find ("GRAPHICS.FOLDER/ITEMS") != std::string::npos, L"a row in a directory has the path to it");
    }



    //  DOS 3.3 has no directories, so a leading slash is part of the name.
    TEST_METHOD (ADos33NameKeepsItsSlashes)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunGet (io, kSlashName);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.hasPayload);
        Assert::IsTrue   (result.payload == DiskRunnerFixtures::MakePayload (kSmallBytes));
        Assert::IsTrue   (result.diagnostics.find ("this image is") == std::string::npos, L"the name isn't read as a volume");
    }



    TEST_METHOD (List_SaysNotBootable_OnlyWhenTheBootTracksAreEmpty)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunList (io);
        Assert::IsTrue (result.output.find ("Not bootable") == std::string::npos, L"tracks 0 to 2 aren't empty");

        std::fill_n (io.files[DiskRunnerFixtures::kImage].begin(), kBootSectors * kBootSectorBytes, (Byte) 0);

        result = RunList (io);
        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.output.find ("sectors free of 560") != std::string::npos);
        Assert::IsTrue   (result.output.find ("Not bootable: no DOS on tracks 0 to 2") != std::string::npos);
    }



    TEST_METHOD (List_ProDosVolume_HasItsNameAndCountsBlocks)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedProDos (io);

        result = RunList (io);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.output.find ("/MERLIN") != std::string::npos);
        Assert::IsTrue   (result.output.find ("blocks free of 280") != std::string::npos);
        Assert::IsTrue   (result.output.find ("Not bootable") == std::string::npos, L"the volume has PRODOS");
    }



    //  A whole row, so each column is checked in its place.
    TEST_METHOD (List_OfAProDosVolume_HasTheLengthAndAuxTypeWithNoFlag)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedProDos (io);

        result = RunList (io);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.output.find ("*MERLIN.SYSTEM        $FF    37  eof=18432 aux=$2000\n") != std::string::npos, TextEncoding::NarrowToWide (result.output).c_str());

        DiskRunnerFixtures::AssertEveryLineFitsEightyColumns (result.output);
    }



    TEST_METHOD (List_OfADos33Volume_HasNoProDosColumns)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  result;



        SeedDos33 (io);

        result = RunList (io);

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);
        Assert::IsTrue   (result.output.find (" B 004 MERLIN\n") != std::string::npos, L"the row DOS 3.3's CATALOG prints");
        Assert::IsTrue   (result.output.find ("eof=") == std::string::npos);
    }



    //  The file is compared, not the image: its last sector has bytes past
    //  the file's length, and a replaced file can go to other sectors.
    TEST_METHOD (PutVerbatim_RoundTripsTheFileBytes_NotTheImageBytes)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  extracted;
        DiskCommandResult  result;
        DiskCommandResult  readBack;



        SeedDos33 (io);

        extracted = RunGet (io, kBinaryName);
        Assert::AreEqual (DiskCommandResult::kClean, extracted.exitStatus);

        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kHostFile, extracted.payload);

        result = DiskCommandRunner (io).Run (MakeVerbatimPut());
        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus, TextEncoding::NarrowToWide (result.diagnostics).c_str());

        readBack = RunGet (io, kBinaryName);

        Assert::AreEqual (DiskCommandResult::kClean, readBack.exitStatus);
        Assert::AreEqual (kBinaryBytes, readBack.payload.size());
        Assert::IsTrue   (readBack.payload == DiskRunnerFixtures::MakePayload (kBinaryBytes));
        Assert::IsTrue   (RunList (io).output.find (" B 004 MAKE DUMP\n") != std::string::npos, L"four sectors for a 589-byte file");
    }



    TEST_METHOD (PutVerbatim_ReusesTheSectorsItFreed)
    {
        FakeDiskFileIo     io;
        DiskCommandResult  extracted;
        std::string        before;



        SeedDos33 (io);

        before    = RunList (io).output;
        extracted = RunGet (io, kBinaryName);

        Assert::IsTrue (before.find ("sectors free of 560") != std::string::npos);

        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kHostFile, extracted.payload);

        Assert::AreEqual (DiskCommandResult::kClean, DiskCommandRunner (io).Run (MakeVerbatimPut()).exitStatus);
        Assert::AreEqual (GetFreeSpaceLine (before), GetFreeSpaceLine (RunList (io).output), L"the same free space after the file is replaced");
    }
};
