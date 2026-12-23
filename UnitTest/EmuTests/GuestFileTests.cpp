#include "Pch.h"

#include "GuestProgramRig.h"
#include "AppleTextCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestFileTests
//
//  Files Casso placed on a disk, read by DOS 3.3 and by ProDOS's BASIC.SYSTEM:
//  their catalog rows, a binary's load address, an Applesoft program, and both
//  forms of text. A mistake in both Casso's writer and its reader fails here.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestFileTests)
{
public:

    static constexpr const char *  kPlaced       = "PROG";
    static constexpr Word          kLoadAddress  = 0x6000;
    static constexpr size_t        kPayloadBytes = 512;


    //  A binary's load address and length are in its first sector, so 512
    //  bytes take three data sectors and a track/sector list. The greeting is
    //  locked, and DOS puts an asterisk in front of a locked file.
    TEST_METHOD (Dos33_APlacedBinary_IsInTheCatalogAndLoadsAtItsAddress)
    {
        constexpr const char *  kGreeting = "HELLO";

        TestMachine               machine ("Apple2e", TestMachine::Slots::DiskOnly);
        std::vector<Byte>         image   = GuestProgramRig::MakeDos33Disk();
        std::vector<Byte>         next;
        std::vector<std::string>  rows;
        FileAttributes            locked;



        GuestProgramRig::WriteDos33Basic (image, kGreeting, std::format ("10 PRINT CHR$(4)\"CATALOG\"\n"
                                                                         "20 PRINT CHR$(4)\"BLOAD PROG\"\n"
                                                                         "30 {}\n", GuestProgramRig::kSign));
        locked.hasAccess = true;
        AssertSucceeded (Dos33Volume (image).SetAttributes (FilePath::Parse (kGreeting), locked, next));
        image = std::move (next);

        PutBinary (image, "B");
        GuestProgramRig::StartDos33 (machine, image);
        AssertLoads (machine);

        rows = GuestProgramRig::GetRows (machine);
        Assert::IsTrue (GuestSession::AnyRowIs (rows, std::format ("DISK VOLUME {:03}", NibbleFormat::kDefaultVolume)), L"DOS printed its catalog");
        GuestSession::AssertTheOnlyRowsMentioning (rows, kPlaced,   " B 004 PROG");
        GuestSession::AssertTheOnlyRowsMentioning (rows, kGreeting, "*A 002 HELLO");
    }


    //  The 80-column catalog, since only that one has the auxiliary type,
    //  where ProDOS stores a binary's load address. BLOAD has no address, so
    //  the file loads at its auxiliary type.
    TEST_METHOD (ProDos_APlacedBinary_IsInTheCatalogAndLoadsAtItsAuxType)
    {
        std::vector<Byte>         image = GuestProgramRig::MakeProDosDisk();
        std::vector<std::string>  rows;



        GuestProgramRig::WriteProDosBasic (image, "STARTUP", std::format ("10 PRINT CHR$(4)\"PR#3\"\n"
                                                                          "20 PRINT CHR$(4)\"CATALOG\"\n"
                                                                          "30 PRINT CHR$(4)\"BLOAD PROG\"\n"
                                                                          "40 {}\n", GuestProgramRig::kSign));
        PutBinary (image, "BIN");

        GuestHardDisk  disk (image);

        AssertLoads (disk.GetMachine());

        rows = GuestProgramRig::GetRows (disk.GetMachine());
        Assert::IsTrue (GuestSession::AnyRowIs (rows, std::string ("/") + GuestProgramRig::kVolumeName), L"ProDOS printed the volume's catalog");
        GuestSession::AssertTheOnlyRowsMentioning (rows, kPlaced, " PROG            BIN       1  <NO DATE>        <NO DATE>            512 A=$6000");
    }


    //  The listing has a string, a compound line, and a TO and a NEXT with no
    //  space in front of them once tokenized. DOS runs the file at boot, so
    //  its type, its length and its line links are right. LIST then prints it.
    TEST_METHOD (Dos33_APlacedListing_RunsAndLists)
    {
        constexpr uint64_t  kListCap = 5'000'000ULL;

        TestMachine                      machine ("Apple2e", TestMachine::Slots::DiskOnly);
        std::vector<Byte>                image   = GuestProgramRig::MakeDos33Disk();
        std::vector<std::string>         rows;
        CommandLineOptions::DiskOptions  basic;
        const std::string                listing = "10 HOME\n"
                                                   "20 PRINT \"CASSO\"\n"
                                                   "30 FOR I = 1 TO 3: PRINT I: NEXT\n"
                                                   "40 END\n";



        basic.path     = kPlaced;
        basic.encoding = CommandLineOptions::DiskOptions::Encoding::Basic;
        GuestProgramRig::Put        (image, std::vector<Byte> (listing.begin(), listing.end()), basic);
        GuestProgramRig::SetStartup (image, kPlaced);

        GuestProgramRig::StartDos33 (machine, image);
        GuestRun::RunUntil (machine, [&machine] () { return GuestRun::IsOnScreen (machine, "CASSO") && GuestSession::IsAtBarePrompt (machine); },
                            GuestProgramRig::kBootCap, L"DOS runs the program, which ends at the prompt");

        rows = GuestProgramRig::GetRows (machine);
        rows.resize (std::min<size_t> (rows.size(), 4));
        Assert::IsTrue (rows == std::vector<std::string> { "CASSO", "1", "2", "3" }, L"the program printed its lines and no error");

        GuestProgramRig::Type  (machine, "LIST\r");
        GuestRun::RunUntilText (machine, "40  END", kListCap, L"LIST prints the last line");

        rows = GuestProgramRig::GetRows (machine);
        GuestSession::AssertTheOnlyRowsMentioning (rows, "HOME",    "10  HOME");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "\"CASSO", "20  PRINT \"CASSO\"");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "FOR",     "30  FOR I = 1 TO 3: PRINT I: NEXT");
        GuestSession::AssertTheOnlyRowsMentioning (rows, "END",     "40  END");
    }


    //  Casso writes ProDOS text as plain ASCII with $0D line ends, and DOS 3.3
    //  text with the high bit set. BASIC.SYSTEM reads both, and writes the
    //  first. The period after each line read is on its row only when the line
    //  end wasn't read as part of the text.
    TEST_METHOD (BasicSystem_ReadsPlainAndHighBitText_AndWritesPlainText)
    {
        constexpr const char *  kText    = "HELLO FROM CASSO\nSECOND LINE\n";
        constexpr const char *  kWritten = "WRITTEN BY BASIC\r";

        std::vector<Byte>         image = GuestProgramRig::MakeProDosDisk();
        std::vector<Byte>         after;
        std::vector<std::string>  rows;
        FilePayload               written;



        PutText (image, "PLAIN", kText, AppleTextConvention::PlainAscii);
        PutText (image, "HIGH",  kText, AppleTextConvention::HighAscii);

        GuestProgramRig::WriteProDosBasic (image, "STARTUP", std::format ("10 D$ = CHR$ (4)\n"
                                                                          "20 PRINT D$\"OPEN PLAIN\": PRINT D$\"READ PLAIN\": INPUT A$: PRINT D$\"CLOSE\"\n"
                                                                          "30 PRINT D$\"OPEN HIGH\": PRINT D$\"READ HIGH\": INPUT B$: PRINT D$\"CLOSE\"\n"
                                                                          "40 PRINT D$\"OPEN OUT\": PRINT D$\"WRITE OUT\": PRINT \"WRITTEN BY BASIC\": PRINT D$\"CLOSE\"\n"
                                                                          "50 PRINT \"P=\"A$\".\": PRINT \"H=\"B$\".\"\n"
                                                                          "60 {}\n", GuestProgramRig::kSign));

        GuestHardDisk  disk (image);

        GuestProgramRig::RunUntilSigned (disk.GetMachine(), L"the program reads and writes its files");

        rows = GuestProgramRig::GetRows (disk.GetMachine());
        Assert::IsTrue (GuestSession::AnyRowIs (rows, "P=HELLO FROM CASSO."), L"BASIC.SYSTEM reads plain ASCII with $0D line ends");
        Assert::IsTrue (GuestSession::AnyRowIs (rows, "H=HELLO FROM CASSO."), L"and high-bit text with $8D line ends");

        after = disk.ReadVolume();
        AssertSucceeded  (ProDosVolume (after).Read (FilePath::Parse ("OUT"), written));
        Assert::AreEqual (std::string (kWritten), std::string (written.bytes.begin(), written.bytes.end()), L"BASIC.SYSTEM writes plain ASCII with $0D line ends");
    }


private:

    static std::vector<Byte>  MakePayload()
    {
        constexpr size_t  kStride = 7;
        constexpr size_t  kFirst  = 0x21;

        std::vector<Byte>  bytes (kPayloadBytes);



        for (size_t i = 0; i < bytes.size(); i++)
        {
            bytes[i] = (Byte) (i * kStride + kFirst);
        }

        return bytes;
    }


    static void  PutBinary (std::vector<Byte> & ioImage, const char * typeName)
    {
        CommandLineOptions::DiskOptions  binary;



        binary.path           = kPlaced;
        binary.typeName       = typeName;
        binary.loadAddress    = kLoadAddress;
        binary.hasLoadAddress = true;

        GuestProgramRig::Put (ioImage, MakePayload(), binary);
    }


    static void  PutText (std::vector<Byte> & ioImage, const char * name, const char * text, AppleTextConvention convention)
    {
        FilePayload        payload;
        std::vector<Byte>  next;
        size_t             badOffset = 0;



        AssertSucceeded (AppleTextCodec::Encode (text, convention, payload.bytes, badOffset));
        payload.type = ProDosVolume::kTypeText;

        AssertSucceeded (ProDosVolume (ioImage).Write (FilePath::Parse (name), payload, next));
        ioImage = std::move (next);
    }


    //  Runs the disk's startup program, with the payload in memory after it
    //  and not before.
    static void  AssertLoads (TestMachine & machine)
    {
        const std::vector<Byte>  payload = MakePayload();



        Assert::IsFalse (GuestSession::GuestBytesAt (machine, kLoadAddress, kPayloadBytes) == payload, L"the payload isn't in memory before the load");
        GuestProgramRig::RunUntilSigned (machine, L"the startup program lists the disk and loads the file");
        Assert::IsTrue  (GuestSession::GuestBytesAt (machine, kLoadAddress, kPayloadBytes) == payload, L"every byte is at the load address");
    }
};
