#include "Pch.h"
#include "FileTypes/IigsCalls.h"
#include "FileTypes/OmfListing.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListingTests
//
//  Segment images built in each test, listed as code or data.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (OmfListingTests)
{
public:

    static std::vector<std::wstring> List (const OmfSegmentImage & image, bool code = true)
    {
        std::vector<std::wstring>  lines;



        OmfListing::List (image, 0, code, DisassemblyContext(), lines);
        return lines;
    }


    static bool HasLine (const std::vector<std::wstring> & lines, const std::wstring & text)
    {
        return std::ranges::find (lines, text) != lines.end();
    }


    static bool HasText (const std::vector<std::wstring> & lines, const std::wstring & text)
    {
        return std::ranges::any_of (lines, [&] (const std::wstring & line) { return line.find (text) != std::wstring::npos; });
    }


    TEST_METHOD (OsCall_NumberAndBlockAreData)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes       = { 0x22, 0xA8, 0x00, 0xE1, 0x29, 0x00, 0x0A, 0x00, 0x00, 0x00, 0x60 };
        image.relocations = { OmfRelocation { 6, 4, 0, 0x0A } };

        lines = List (image);

        Assert::AreEqual ((size_t) 5, lines.size());
        Assert::AreEqual (std::wstring (L"0000  22 A8 00 E1  JSL $E100A8"),     lines[0]);
        Assert::AreEqual (std::wstring (L"0004  29 00        DW $0029  ; QUIT"), lines[1], L"the call number, after the JSL");
        Assert::AreEqual (std::wstring (L"0006  0A 00 00 00  ADRL L000A"),      lines[2], L"the parameter block's address");
        Assert::AreEqual (std::wstring (L"      L000A"),                        lines[3]);
        Assert::IsTrue   (lines[4].ends_with (L"RTS"),                          lines[4].c_str());
    }


    TEST_METHOD (OsCall_WithoutRelocation_IsStillData)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0x22, 0xA8, 0x00, 0xE1, 0x10, 0x20, 0x00, 0x30, 0x00, 0x00 };

        lines = List (image);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"DW $2010  ; Open"), lines[1].c_str());
        Assert::IsTrue   (lines[2].ends_with (L"ADRL $00003000"),   lines[2].c_str());
    }


    TEST_METHOD (ToolCall_IsNamedFromTheLdx)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0xA2, 0x02, 0x09, 0x22, 0x00, 0x00, 0xE1, 0x22, 0x00, 0x00, 0xE1 };

        lines = List (image);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"JSL $E10000  ; NewHandle"), lines[1].c_str());
        Assert::IsTrue   (lines[2].ends_with (L"JSL $E10000"),              L"A JSL with no LDX before it has no name");
    }


    TEST_METHOD (RelocatedPushes_AreTheLabelAndItsBank)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes       = { 0xF4, 0x00, 0x00, 0xF4, 0x07, 0x00, 0x60, 0x02, 'O', 'K' };
        image.relocations = { OmfRelocation { 1, 2, -16, 7 }, OmfRelocation { 4, 2, 0, 7 } };

        lines = List (image);

        Assert::IsTrue (HasText (lines, L"PEA ^L0007"), L"the bank of the address");
        Assert::IsTrue (HasText (lines, L"PEA L0007"),  L"and the address");
        Assert::IsTrue (HasLine (lines, L"      L0007"));
        Assert::IsTrue (HasText (lines, L"STR \"OK\""), L"a label no code jumps to, over a Pascal string");
    }


    TEST_METHOD (JumpTarget_IsNeverAString)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes       = { 0x20, 0x03, 0x00, 0x02, 0x41, 0x42 };
        image.relocations = { OmfRelocation { 1, 2, 0, 3 } };

        lines = List (image);

        Assert::IsTrue  (HasText (lines, L"JSR L0003"));
        Assert::IsFalse (HasText (lines, L"STR"), L"A JSR's target is code");
    }


    TEST_METHOD (Branch_TargetIsALabel)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0x80, 0x01, 0xEA, 0x60 };

        lines = List (image);

        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::IsTrue   (lines[0].ends_with (L"BRA L0003"), lines[0].c_str());
        Assert::AreEqual (std::wstring (L"      L0003"),    lines[2]);
    }


    TEST_METHOD (InstructionOverALabel_IsListedAsBytes)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes  = { 0xA9, 0x34, 0x12 };
        image.labels = { { 1, "MID" } };

        lines = List (image);

        Assert::IsTrue   (lines[0].ends_with (L"HEX A9"), lines[0].c_str());
        Assert::AreEqual (std::wstring (L"      MID"),   lines[1]);
        Assert::IsTrue   (lines[2].ends_with (L"HEX 3412"), L"BIT $12,X runs off the end, so it is data");
    }


    TEST_METHOD (CodeAfterAReturn_IsTriedAndKept)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0x6B, 0xA9, 0x01, 0x00, 0x6B };

        lines = List (image);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"LDA #$0001"), lines[1].c_str());
    }


    TEST_METHOD (UnrelocatedJsr_IsData)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0x60, 0x20, 0x20, 0x20, 0x41, 0x70, 0x70, 0x6C, 0x65, 0x60 };

        lines = List (image);

        Assert::AreEqual ((size_t) 2, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"ASC \"   Apple`\""), lines[1].c_str());
    }


    TEST_METHOD (Zeros_AreStorage)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0x60, 0, 0, 0, 0, 0, 0x12 };

        lines = List (image);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"DS 5"),   lines[1].c_str());
        Assert::IsTrue   (lines[2].ends_with (L"HEX 12"), lines[2].c_str());
    }


    TEST_METHOD (SysFailMgr_DoesNotReturn)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0xA2, 0x03, 0x15, 0x22, 0x00, 0x00, 0xE1, 0x05, 'E', 'r', 'r', 'o', 'r' };

        lines = List (image);

        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[2].ends_with (L"STR \"Error\""), lines[2].c_str());
    }


    TEST_METHOD (Notes_ComeBeforeTheirOffset)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 0xEA, 0xEA };
        image.notes = { { 1, { "GLOBAL X" } }, { 2, { "END" } } };

        lines = List (image);

        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::AreEqual (std::wstring (L"; GLOBAL X"), lines[1]);
        Assert::AreEqual (std::wstring (L"; END"),      lines[3], L"A note past the bytes comes last");
    }


    TEST_METHOD (DataSegment_IsHexEightBytesALine)
    {
        OmfSegmentImage            image;
        std::vector<std::wstring>  lines;



        image.bytes = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };

        lines = List (image, false);

        Assert::AreEqual ((size_t) 2, lines.size());
        Assert::IsTrue   (lines[0].ends_with (L"HEX 0102030405060708"), lines[0].c_str());
        Assert::IsTrue   (lines[1].starts_with (L"0008"),               lines[1].c_str());
        Assert::IsTrue   (lines[1].ends_with (L"HEX 090A"),             lines[1].c_str());
    }


    //  At $2000: JSR $2007, RTS, then a call out of the program as data,
    //  then the subroutine at $2007, LDA $200B and RTS, and a data byte.
    TEST_METHOD (ListFixed_FollowsCallsAndLabelsTargets)
    {
        std::vector<Byte>                     bytes  = { 0x20, 0x07, 0x20, 0x60, 0x20, 0x00, 0x10, 0xAD, 0x0B, 0x20, 0x60, 0x99 };
        std::vector<DisassembledInstruction>  lines;
        std::map<Word, std::string>           labels;



        OmfListing::ListFixed (bytes, 0x2000, false, true, DisassemblyContext(), lines, labels);

        Assert::AreEqual ((size_t) 6, lines.size());
        Assert::AreEqual (std::string ("L2007"), lines[0].operand,  L"the JSR goes to its label");
        Assert::AreEqual (std::string ("HEX"),   lines[2].mnemonic, L"a JSR out of the program is data");
        Assert::AreEqual (std::string ("L200B"), lines[3].operand,  L"an absolute operand in the program is a label");
        Assert::AreEqual (std::string ("HEX"),   lines[5].mnemonic);
        Assert::IsTrue   (labels.contains (0x2007) && labels.contains (0x200B));
    }



    //  At $2000: JSR $FDED, STA $C029, JSL $E10000, RTS.
    TEST_METHOD (ListFixed_NamesAbsoluteAndLongOperands)
    {
        std::vector<Byte>                     bytes   = { 0x20, 0xED, 0xFD, 0x8D, 0x29, 0xC0, 0x22, 0x00, 0x00, 0xE1, 0x60 };
        std::vector<DisassembledInstruction>  lines;
        std::map<Word, std::string>           labels;
        DisassemblyContext                    options;
        std::map<Word, std::string>      names = { { 0xFDED, "COUT" }, { 0xC029, "NEWVIDEO" } };
        std::map<uint32_t, std::string>  longs = { { 0xE10000, "TOOLS" } };



        options.symbols     = &names;
        options.longSymbols = &longs;

        OmfListing::ListFixed (bytes, 0x2000, false, true, options, lines, labels);

        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::AreEqual (std::string ("COUT"),     lines[0].operand);
        Assert::AreEqual (std::string ("NEWVIDEO"), lines[1].operand);
        Assert::AreEqual (std::string ("TOOLS"),    lines[2].operand);
    }



    //  STA $C029, then STAL $E0C029.
    TEST_METHOD (Segment_NamesLongOperandsOnly)
    {
        OmfSegmentImage                  image;
        DisassemblyContext               options;
        std::map<Word, std::string>      names = { { 0xC029, "NEWVIDEO" } };
        std::vector<std::wstring>        lines;



        image.bytes     = { 0x8D, 0x29, 0xC0, 0x8F, 0x29, 0xC0, 0xE0, 0x6B };
        options.symbols = &names;

        OmfListing::List (image, 0, true, options, lines);

        Assert::IsTrue (Contains (lines, L"STA $C029"),    L"a 16-bit operand's bank is unknown");
        Assert::IsTrue (Contains (lines, L"STA NEWVIDEO"), L"a long operand in bank $E0 is I/O");
    }



    //  STAL $E0C029, with a relocation on its field.
    TEST_METHOD (Segment_ARelocatedFieldTakesNoName)
    {
        OmfSegmentImage                  image;
        DisassemblyContext               options;
        std::map<Word, std::string>      names = { { 0xC029, "NEWVIDEO" } };
        std::vector<std::wstring>        lines;



        image.bytes       = { 0x8F, 0x29, 0xC0, 0xE0, 0x6B };
        image.relocations = { { 1, 3, 0, 0x0004, 0 } };
        options.symbols   = &names;

        OmfListing::List (image, 0, true, options, lines);

        Assert::IsFalse (Contains (lines, L"NEWVIDEO"));
    }



    static bool Contains (const std::vector<std::wstring> & lines, const std::wstring & text)
    {
        return std::any_of (lines.begin(), lines.end(), [&] (const std::wstring & line) { return line.find (text) != std::wstring::npos; });
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  IigsCallsTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (IigsCallsTests)
{
public:

    TEST_METHOD (GetToolCallName_TableThenStandardThenSet)
    {
        Assert::AreEqual (std::string ("NewHandle"),                    IigsCalls::GetToolCallName (0x0902));
        Assert::AreEqual (std::string ("MMStartUp"),                    IigsCalls::GetToolCallName (0x0202), L"a standard call, with its set's prefix");
        Assert::AreEqual (std::string ("QuickDraw II function $77"),    IigsCalls::GetToolCallName (0x7704), L"a call not in the table");
        Assert::AreEqual (std::string ("tool set $99 function $05"),    IigsCalls::GetToolCallName (0x0599), L"a set not in the table");
    }


    TEST_METHOD (GetOsCallName_GsOsAndProDos16)
    {
        Assert::AreEqual (std::string ("Open"),  IigsCalls::GetOsCallName (0x2010));
        Assert::AreEqual (std::string ("OPEN"),  IigsCalls::GetOsCallName (0x0010));
        Assert::AreEqual (std::string(),         IigsCalls::GetOsCallName (0x1210), L"neither class");
        Assert::AreEqual (std::string(),         IigsCalls::GetOsCallName (0x2003 + 0x80), L"no such call");
    }
};
