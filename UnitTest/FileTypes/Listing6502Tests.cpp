#include "Pch.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502Tests
//
//  Programs built in each test at $2000, listed as 65C02 code through the
//  preview's disassembly.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Listing6502Tests)
{
public:

    static std::vector<std::wstring> List (const std::vector<Byte> & bytes)
    {
        std::vector<std::wstring>  lines;



        PreviewDecoder::RenderDisassembly (bytes, 0x2000, VolumeKind::ProDos, false, lines, DisassemblyCpu::Wdc65C02);
        return lines;
    }


    TEST_METHOD (DataAfterAReturn_IsZerosAndText)
    {
        std::vector<std::wstring>  lines = List ({ 0xA9, 0x00, 0x60, 0, 0, 0, 0, 0, 0xC8, 0xC5, 0xCC, 0xCC, 0xCF, 'h', 'e', 'y', '!', '!', 0xC5, 0xCC, 0xAF, 0xA3, 0xA1 });



        Assert::AreEqual ((size_t) 6, lines.size());
        Assert::IsTrue   (lines[2].ends_with (L"DS 5"),           lines[2].c_str());
        Assert::IsTrue   (lines[3].ends_with (L"ASC \"HELLO\""),  L"text with the high bit set is between double quotes");
        Assert::IsTrue   (lines[4].ends_with (L"ASC 'hey!!'"),    L"and without it between single quotes");
        Assert::IsTrue   (lines[5].ends_with (L"HEX C5CCAFA3A1"), L"Mostly punctuation is not text");
    }


    //  LDA #$01, then a BNE past STA $E100BD, which the 6502 decodes as SAX
    //  and the first byte of an SBC that the branch goes into, then RTS.
    TEST_METHOD (BranchIntoAnInstruction_SkipsA65816Instruction)
    {
        std::vector<Byte>          bytes = { 0xA9, 0x01, 0xD0, 0x04, 0x8F, 0xBD, 0x00, 0xE1, 0x60 };
        std::vector<std::wstring>  lines;



        PreviewDecoder::RenderDisassembly (bytes, 0x2000, VolumeKind::ProDos, false, lines, DisassemblyCpu::Mos6502Undocumented);

        Assert::AreEqual ((size_t) 5, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"BNE L2008"),                  lines[1].c_str());
        Assert::IsTrue   (lines[2].find (L"STA $E100BD") != std::wstring::npos, lines[2].c_str());
        Assert::IsTrue   (lines[2].ends_with (L"65816"),                      lines[2].c_str());
        Assert::IsTrue   (lines[4].ends_with (L"RTS"),                        lines[4].c_str());
    }


    TEST_METHOD (BranchTarget_IsALabel)
    {
        std::vector<std::wstring>  lines = List ({ 0xA2, 0x03, 0xCA, 0xD0, 0xFD, 0x60 });



        Assert::AreEqual ((size_t) 5, lines.size());
        Assert::AreEqual (std::wstring (L"      L2002"),  lines[1]);
        Assert::IsTrue   (lines[3].ends_with (L"BNE L2002"), lines[3].c_str());
    }


    //  BBR0 $12, then a branch address past the NOP.
    TEST_METHOD (BitBranchTarget_IsALabel)
    {
        std::vector<std::wstring>  lines = List ({ 0x0F, 0x12, 0x01, 0xEA, 0x60 });



        Assert::AreEqual ((size_t) 4, lines.size());
        Assert::IsTrue   (lines[0].ends_with (L"BBR0 $12,L2004"), lines[0].c_str());
        Assert::AreEqual (std::wstring (L"      L2004"), lines[2]);
    }


    TEST_METHOD (CodeAfterAReturn_IsTriedAndKept)
    {
        std::vector<std::wstring>  lines = List ({ 0x60, 0xA9, 0x01, 0x60 });



        Assert::AreEqual ((size_t) 3, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"LDA #$01"), lines[1].c_str());
    }


    TEST_METHOD (CallOutsideTheProgramAndRom_IsData)
    {
        std::vector<std::wstring>  lines = List ({ 0x60, 0x20, 0x34, 0x12, 0x60 });



        Assert::AreEqual ((size_t) 2, lines.size());
        Assert::IsTrue   (lines[1].ends_with (L"HEX 20341260"), lines[1].c_str());
    }


    TEST_METHOD (MliCall_ParameterListIsALabel)
    {
        std::vector<std::wstring>  lines = List ({ 0x20, 0x00, 0xBF, 0xC8, 0x07, 0x20, 0x60, 0x01 });



        Assert::IsTrue (lines[1].find (L"DFB $C8") != std::wstring::npos, lines[1].c_str());
        Assert::IsTrue (lines[2].ends_with (L"DW L2007"),                  lines[2].c_str());
        Assert::IsTrue (lines[3].ends_with (L"RTS"),                       lines[3].c_str());
        Assert::AreEqual (std::wstring (L"      L2007"),                  lines[4]);
    }
};
