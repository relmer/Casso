#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestSession.h"
#include "RomBasicRig.h"
#include "ApplesoftTokenizer.h"
#include "BasicRenumber.h"
#include "IntegerBasicDetokenizer.h"
#include "IntegerBasicTokenizer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleBasicToolsTests
//
//  The BASIC tools checked against the BASIC in the machine.
//
//  A listing typed at the prompt is tokenized by the ROM, and the bytes in the
//  guest's memory are compared with the tokenizer's bytes for the same text.
//
//  A renumbered program is listed, typed into the machine after NEW and run.
//  Its output is compared with the output of the program it was made from. The
//  sample programs branch with GOTO, GOSUB and IF ... THEN, so a reference
//  left pointing at an old line number changes the output or stops the run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleBasicToolsTests)
{
public:

    //  Applesoft's start of program and end of program.
    static constexpr Word  kTxtTab = 0x0067;
    static constexpr Word  kVarTab = 0x0069;

    //  Integer BASIC's start of program and end of memory.
    static constexpr Word  kProgramPointer = 0x00CA;
    static constexpr Word  kHimem          = 0x004C;

    static constexpr uint32_t  kRenumberStart = 1000;
    static constexpr uint32_t  kRenumberStep  = 5;


    static std::string ApplesoftListing()
    {
        return "10 T = 0\n"
               "20 FOR I = 1 TO 3\n"
               "30 GOSUB 100\n"
               "40 NEXT I\n"
               "50 IF T > 5 THEN 70\n"
               "60 PRINT \"LOW\"\n"
               "70 PRINT \"SUM \";T\n"
               "80 ON 2 GOTO 60,200\n"
               "100 T = T + I\n"
               "110 RETURN\n"
               "200 PRINT \"DONE\"\n"
               "210 END\n";
    }


    static std::string IntegerListing()
    {
        return "10 A=0\n"
               "20 FOR I=1 TO 3\n"
               "30 GOSUB 100\n"
               "40 NEXT I\n"
               "50 IF A>5 THEN 70\n"
               "60 PRINT \"LOW\"\n"
               "70 PRINT \"SUM \";A\n"
               "80 GOTO 200\n"
               "100 A=A+I\n"
               "110 RETURN\n"
               "200 PRINT \"DONE\"\n"
               "210 END\n";
    }


    static std::wstring Hex (const std::vector<Byte> & bytes)
    {
        std::wstring  out;



        for (Byte value : bytes)
        {
            out += std::format (L"{:02X} ", value);
        }

        return out;
    }


    static void AssertSameBytes (const std::vector<Byte> & guest, const std::vector<Byte> & casso, const wchar_t * what)
    {
        Assert::IsTrue (guest == casso, std::format (L"{}\n  guest: {}\n  Casso: {}", what, Hex (guest), Hex (casso)).c_str());
    }


    static void AssertTheSampleRan (const std::vector<std::string> & output)
    {
        Assert::IsTrue (GuestSession::AnyRowIs (output, "SUM 6"), L"the loop and its subroutine ran");
        Assert::IsTrue (GuestSession::AnyRowIs (output, "DONE"),  L"the last branch was taken");
        Assert::IsFalse (GuestSession::AnyRowIs (output, "LOW"),  L"the IF skipped its line");
    }


    //  Types a listing at the Applesoft prompt and returns the program bytes
    //  in the guest's memory and the output of RUN. The byte count is the
    //  tokenizer's, because the end of program pointer is past the last byte
    //  of the program.
    static void RunInApplesoft (RomBasicRig               & rig,
                                const std::string         & listing,
                                size_t                      programBytes,
                                std::vector<Byte>         & outProgram,
                                std::vector<std::string>  & outOutput)
    {
        Word  txtTab = 0;
        Word  varTab = 0;



        rig.Type ("NEW\n" + listing, false);

        txtTab = rig.ReadWord (kTxtTab);
        varTab = rig.ReadWord (kVarTab);

        Assert::AreEqual ((int) ApplesoftTokenizer::kProgramBase, (int) txtTab, L"the program is at the tokenizer's base");
        Assert::IsTrue (varTab >= txtTab + programBytes, L"the guest's program is at least as long as the tokenizer's");
        Assert::IsTrue (varTab <= txtTab + programBytes + 1, L"and no longer");

        outProgram = GuestSession::GuestBytesAt (rig.GetMachine(), txtTab, programBytes);

        rig.Type ("HOME\nRUN\n");
        outOutput = rig.GetOutputOfRun();
    }


    TEST_METHOD (Applesoft_TokenizedListingMatchesTheGuestAndARenumberedProgramRunsTheSame)
    {
        RomBasicRig               rig ("Apple2e");
        std::vector<Byte>         tokenized;
        std::vector<Byte>         renumbered;
        std::vector<Byte>         guestProgram;
        std::vector<Byte>         guestRenumbered;
        std::vector<std::string>  output;
        std::vector<std::string>  renumberedOutput;
        std::string               renumberedListing;
        std::string               reason;
        ApplesoftListingError     error;



        AssertSucceeded (ApplesoftTokenizer::Tokenize (ApplesoftListing(), tokenized, error), L"the sample tokenizes");

        RunInApplesoft (rig, ApplesoftListing(), tokenized.size(), guestProgram, output);

        AssertSameBytes (guestProgram, tokenized, L"Applesoft's bytes for the sample are the tokenizer's bytes");
        AssertTheSampleRan (output);

        AssertSucceeded (BasicRenumber::Renumber (tokenized, kRenumberStart, kRenumberStep, renumbered, reason), L"the sample renumbers");
        AssertSucceeded (ApplesoftTokenizer::Detokenize (renumbered, renumberedListing, error), L"the renumbered program lists");

        Assert::IsTrue (renumbered != tokenized, L"the renumbered program differs from the sample");

        RunInApplesoft (rig, renumberedListing, renumbered.size(), guestRenumbered, renumberedOutput);

        AssertSameBytes (guestRenumbered, renumbered, L"Applesoft's bytes for the renumbered listing are the renumbered bytes");
        Assert::IsTrue (output == renumberedOutput, L"the renumbered program prints what the sample prints");
    }


    //  Types a listing at the Integer BASIC prompt and returns the program
    //  bytes in the guest's memory and the output of RUN.
    static void RunInIntegerBasic (RomBasicRig               & rig,
                                   const std::string         & listing,
                                   std::vector<Byte>         & outProgram,
                                   std::vector<std::string>  & outOutput)
    {
        Word  programPointer = 0;
        Word  himem          = 0;



        rig.Type ("NEW\n" + listing, false);

        programPointer = rig.ReadWord (kProgramPointer);
        himem          = rig.ReadWord (kHimem);

        Assert::IsTrue (himem > programPointer, L"the guest has a program");

        outProgram = GuestSession::GuestBytesAt (rig.GetMachine(), programPointer, (size_t) (himem - programPointer));

        rig.Type ("CALL -936\nRUN\n");
        outOutput = rig.GetOutputOfRun();
    }


    TEST_METHOD (IntegerBasic_TokenizedListingMatchesTheGuestAndARenumberedProgramRunsTheSame)
    {
        RomBasicRig               rig ("Apple2", true);
        std::vector<Byte>         tokenized;
        std::vector<Byte>         renumbered;
        std::vector<Byte>         guestProgram;
        std::vector<Byte>         guestRenumbered;
        std::vector<std::string>  output;
        std::vector<std::string>  renumberedOutput;
        std::string               renumberedListing;
        std::string               reason;
        ApplesoftListingError     error;
        IntegerBasicListingError  listingError;



        AssertSucceeded (IntegerBasicTokenizer::Tokenize (IntegerListing(), tokenized, error), L"the sample tokenizes");

        RunInIntegerBasic (rig, IntegerListing(), guestProgram, output);

        AssertSameBytes (guestProgram, tokenized, L"Integer BASIC's bytes for the sample are the tokenizer's bytes");
        AssertTheSampleRan (output);

        AssertSucceeded (BasicRenumber::Renumber (tokenized, kRenumberStart, kRenumberStep, renumbered, reason), L"the sample renumbers");
        AssertSucceeded (IntegerBasicDetokenizer::Detokenize (renumbered, renumberedListing, listingError), L"the renumbered program lists");

        Assert::IsTrue (renumbered != tokenized, L"the renumbered program differs from the sample");

        RunInIntegerBasic (rig, renumberedListing, guestRenumbered, renumberedOutput);

        AssertSameBytes (guestRenumbered, renumbered, L"Integer BASIC's bytes for the renumbered listing are the renumbered bytes");
        Assert::IsTrue (output == renumberedOutput, L"the renumbered program prints what the sample prints");
    }
};
