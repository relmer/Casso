#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/OmfFile.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  OmfFileTests
//
//  A version 2.1 segment built with a CONST, a cRELOC, a GLOBAL and an EXPR,
//  then listed. The code segment's bytes are listed as 65816 code.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (OmfFileTests)
{
public:

    static std::vector<Byte> MakeSegment()
    {
        std::vector<Byte>  bytes (0x30, 0);



        bytes[14] = 4;
        bytes[15] = 2;
        bytes[17] = 0x01;
        bytes[21] = 0x80;
        bytes[34] = 1;
        bytes[40] = 0x30;
        bytes[42] = 0x30 + 10 + 5;

        bytes.insert (bytes.end(), 10, ' ');
        bytes.insert (bytes.end(), { 4, 'M', 'A', 'I', 'N' });
        bytes.insert (bytes.end(), { 0x03, 0xA9, 0x00, 0x60 });
        bytes.insert (bytes.end(), { 0xF5, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00 });
        bytes.insert (bytes.end(), { 0xE6, 0x01, 'X', 0x01, 0x00, 'N', 0x00 });
        bytes.insert (bytes.end(), { 0xEB, 0x02, 0x83, 0x01, 'X', 0x81, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00 });
        bytes.insert (bytes.end(), { 0x00 });

        bytes[0] = (Byte) bytes.size();
        bytes[8] = 3;

        return bytes;
    }


    //  The cRELOC makes the LDA's operand the segment's start, so it is a
    //  label; the GLOBAL labels the EXPR's zeros, which are notes.
    TEST_METHOD (Decode_ListsTheHeaderAndTheCode)
    {
        std::vector<Byte>  bytes = MakeSegment();
        DecodedFile        file;
        std::wstring       error;



        Assert::IsTrue (OmfFile::Check (bytes));
        AssertSucceeded (OmfFile::Decode (bytes, FileFacts(), DecodeOptions(), file, error));

        Assert::IsTrue   (file.disassembly, L"colored as code");
        Assert::AreEqual ((size_t) 9, file.lines.size());
        Assert::AreEqual (std::wstring (L"; Segment 1: \"MAIN\", load name \"\", code, dynamic, version 2.1"), file.lines[0]);
        Assert::AreEqual (std::wstring (L"      L0000"),                                file.lines[2]);
        Assert::AreEqual (std::wstring (L"0000  A9 00 00     LDA #L0000"),              file.lines[3], L"a code segment starts with a 16-bit accumulator");
        Assert::AreEqual (std::wstring (L"; GLOBAL X, length 1, type 'N'"),             file.lines[4]);
        Assert::AreEqual (std::wstring (L"; EXPR 2 bytes: X $4 +"),                     file.lines[5]);
        Assert::AreEqual (std::wstring (L"      X"),                                    file.lines[6]);
        Assert::IsTrue   (file.lines[7].ends_with (L"HEX 0000"),                     L"the EXPR's zeros are data");
        Assert::IsTrue   (file.notes.empty());
    }


    //  A SUPER RELOC2 record's offsets are in pages: a count less one, then
    //  that many offsets, and a byte with the high bit set skips pages.
    TEST_METHOD (Decode_SuperRelocationsAreLabels)
    {
        std::vector<Byte>  bytes = MakeSegment();
        DecodedFile        file;
        std::wstring       error;
        size_t             end   = bytes.size() - 1;



        //  The CONST becomes PEA $0000 / PEA $0002, then the SUPER marks the
        //  second PEA's operand, at offset 4, as a two-byte relocation.
        bytes.erase (bytes.begin() + 0x30 + 15, bytes.begin() + (ptrdiff_t) end);
        bytes.insert (bytes.begin() + 0x30 + 15, { 0x07, 0xF4, 0x00, 0x00, 0xF4, 0x06, 0x00, 0x60,
                                                   0xF7, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04 });
        bytes[0] = (Byte) bytes.size();
        bytes[8] = 7;

        AssertSucceeded (OmfFile::Decode (bytes, FileFacts(), DecodeOptions(), file, error));

        Assert::IsTrue (std::ranges::find (file.lines, std::wstring (L"0003  F4 06 00     PEA L0006")) != file.lines.end(), L"The relocated operand is a label");
        Assert::IsTrue (std::ranges::find (file.lines, std::wstring (L"      L0006")) != file.lines.end(),                   L"with a line of its own");
    }


    TEST_METHOD (Check_FailsAHeaderThatDoesNotRead)
    {
        std::vector<Byte>  bytes = MakeSegment();



        bytes[14] = 2;
        Assert::IsFalse (OmfFile::Check (bytes), L"A number length other than 4");

        bytes     = MakeSegment();
        bytes[0]  = 0xFF;
        Assert::IsFalse (OmfFile::Check (bytes), L"A segment longer than the file");
    }


    TEST_METHOD (DescribeKind_TypeAndAttributes)
    {
        Assert::AreEqual (std::wstring (L"direct page and stack, static"),      OmfFile::DescribeKind (0x0012));
        Assert::AreEqual (std::wstring (L"data, dynamic, private, skip"),       OmfFile::DescribeKind (0xD001));
    }
};
