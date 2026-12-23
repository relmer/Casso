#include "Pch.h"
#include "Devices/Disk/DiskImage.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "TestMachine.h"
#include "ApplesoftTokenizer.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/Nibblizer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleBasicTests
//
//  A listing placed through the command line a user types, booted, and read
//  back from what LIST prints. That checks the whole path rather than the
//  conversion: the type byte, the length header, the sector chain and the
//  links all have to be right before a guest prints a line. The tokenized
//  bytes are compared with Applesoft's by BasicCorpusTests.
//
//  A WRONG IMAGE MAKES THE PROCESSOR EXECUTE GARBAGE, which this build traces
//  one line per illegal opcode and which has previously written gigabytes before
//  anybody noticed. So every case asks the cheap structural questions first and
//  only then starts a machine.
//
////////////////////////////////////////////////////////////////////////////////




TEST_CLASS (GuestVisibleBasicTests)
{
public:

    static constexpr const char *  kImagePath = "C:\\disks\\gate.dsk";
    static constexpr const char *  kHostFile  = "C:\\build\\prog.bas";
    static constexpr const char *  kPlacedName = "PROG";

    //  A file the master already carries, so the "still a disk" half of the
    //  pre-boot check is not satisfied by an image holding only what was placed.
    static constexpr const char *  kMasterCarries = "HELLO";


    //
    //  ------------------------------------------------------------------
    //  Material.
    //  ------------------------------------------------------------------
    //

    //  Every rule the tokenizer has, in four lines short enough to type into a
    //  guest: a bare statement, a string, a compound line with an operator and
    //  two keyword collisions in it (`TO` after a digit, `NEXT` after a colon),
    //  and a terminator.
    static std::string Listing()
    {
        return "10 HOME\n"
               "20 PRINT \"CASSO\"\n"
               "30 FOR I = 1 TO 3: PRINT I: NEXT\n"
               "40 END\n";
    }


    static std::vector<Byte> ListingBytes()
    {
        std::string  text = Listing();

        return std::vector<Byte> (text.begin(), text.end());
    }


    static std::vector<Byte> TokenizedListing()
    {
        std::vector<Byte>      bytes;
        ApplesoftListingError  error;

        AssertSucceeded (ApplesoftTokenizer::Tokenize (Listing(), bytes, error),
            L"the listing under test must tokenize");

        Assert::IsTrue (bytes.size() > 20,
            L"and must be a program of some size, or the comparisons below compare almost "
            L"nothing");

        return bytes;
    }


    //
    //  ------------------------------------------------------------------
    //  What the guest LISTs off a disk this tool wrote.
    //  ------------------------------------------------------------------
    //

    static std::vector<Byte> PutListingOnto (const std::vector<Byte>  & image,
                                             DiskCommandResult        & outResult)
    {
        FakeDiskFileIo      io;
        CommandLineOptions  options;

        options.subcommand     = CommandLineOptions::Subcommand::Disk;
        options.disk.command      = CommandLineOptions::DiskOptions::Command::Put;
        options.disk.imagePath = kImagePath;
        options.disk.hostFile  = kHostFile;
        options.disk.path      = kPlacedName;
        options.disk.encoding  = CommandLineOptions::DiskOptions::Encoding::Basic;

        io.files[kImagePath]  = image;
        io.stamps[kImagePath] = FileStamp { image.size(), 100 };
        io.files[kHostFile]   = ListingBytes();
        io.stamps[kHostFile]  = FileStamp { ListingBytes().size(), 100 };

        {
            DiskCommandRunner  runner (io);

            outResult = runner.Run (options);
        }

        Assert::IsTrue (io.HasNoTemporaryFiles(), L"a commit leaves no temporary behind");

        return io.files[kImagePath];
    }


    //  Everything a correct placement implies that costs microseconds, asked
    //  before any processor starts. A mis-written image is reported here rather
    //  than by a 6502 executing whatever it managed to load off it.
    static void AssertTheWrittenImageIsStillADisk (const std::vector<Byte>  & written,
                                                   const std::vector<Byte>  & before)
    {
        DiskImage           image;
        SectorDecodeReport  report;
        std::vector<Byte>   sectors;
        VolumeListing       listing;
        FilePayload         placed;
        bool                foundCarried = false;
        bool                foundPlaced  = false;

        Assert::AreEqual (before.size(), written.size(),
            L"a placement does not change how big the image is");

        Assert::IsFalse (written == before,
            L"and it must actually have changed the image, or nothing was placed");

        AssertSucceeded (Nibblizer::NibblizeDsk (written, image));
        AssertSucceeded (Denibblizer::Denibblize (image, DiskFormat::Dsk, sectors, report));

        {
            Dos33Volume  volume (sectors);

            AssertSucceeded (volume.Enumerate (listing));
            AssertSucceeded (volume.Read (FilePath::Parse (kPlacedName), placed));
        }

        for (const FileEntry & entry : listing.entries)
        {
            if (entry.name == kMasterCarries) { foundCarried = true; }

            if (entry.name == kPlacedName)
            {
                foundPlaced = true;

                Assert::AreEqual ((int) Dos33Volume::kTypeApplesoft, (int) entry.type,
                    L"the placed file must be cataloged as Applesoft, since a tokenized "
                    L"program under any other type is one the guest will not RUN");
            }
        }

        Assert::IsTrue (foundCarried, L"the image must still carry what it carried");
        Assert::IsTrue (foundPlaced,  L"and now carry the placed program");

        Assert::IsTrue (placed.bytes == TokenizedListing(),
            L"whose stored bytes must be the tokenized program, read back off the "
            L"container the DRIVE sees rather than the buffer the writer held");
    }


    TEST_METHOD (Dos33_APlacedListing_IsWhatTheGuestLISTsAndWhatItRUNs)
    {
        TestMachine              machine ("Apple2e");
        DiskCommandResult         put;
        std::vector<Byte>         master  = GuestSession::RequireDos33Master();
        std::vector<Byte>         written = PutListingOnto (master, put);
        std::vector<std::string>  rows;



        Assert::AreEqual (DiskCommandResult::kClean, put.exitStatus,
            L"the placement must succeed");

        Assert::AreEqual (std::string(), put.diagnostics,
            L"with nothing to complain about");

        AssertTheWrittenImageIsStillADisk (written, master);

        GuestSession::BootToPrompt (machine, written);

        GuestSession::TypeAndCollect (machine, "LOAD PROG");

        rows = GuestSession::TypeAndCollect (machine, "LIST");

        // ASKING ONLY WHETHER THE SCREEN CONTAINS THE TEXT IS NOT ENOUGH -- the
        // echo of the line that produced the row satisfies that, and so does a
        // line whose spacing or operands came out wrong. Each row is compared
        // whole, and every row mentioning the needle must be that row.
        GuestSession::AssertTheOnlyRowsMentioning (rows, "HOME",  "10  HOME");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "CASSO", "20  PRINT \"CASSO\"");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "FOR",   "30  FOR I = 1 TO 3: PRINT I: NEXT");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "END",   "40  END");

        // And it is a PROGRAM, not merely something LIST could render: the
        // difference is a line whose tokens are right and whose links are not,
        // which lists perfectly and runs off the end of itself.
        rows = GuestSession::TypeAndCollect (machine, "RUN");

        Assert::IsTrue (GuestSession::AnyRowIs (rows, "CASSO"),
            L"running it must print the string on a line of its own, which the listing "
            L"row containing the same word is not");

        Assert::IsFalse (GuestSession::AnyRowContains (rows, "ERROR"),
            L"and must not report an error");
    }
};
