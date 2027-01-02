#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ModuleFitTests
//
//  The program and each module as assembled: they have no 65C02 instruction.
//  The program ends below $C000, the top of the 48K an Apple II or II Plus
//  has. A module and its buffers are inside the module area, which ends at
//  kModuleAddress + kModuleLimit. The SOS build is not covered: an Apple ///
//  is not a 48K machine.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ModuleFitTests)
{
public:

    static constexpr size_t  kMemoryTop = 0xC000;
    static constexpr size_t  kModuleTop = LinkProgram::kModuleAddress + LinkProgram::kModuleLimit;
    static constexpr size_t  kRawCopies = 26 * 64;   // RPAGES * RCOPY in RawWrite.s

    struct ModuleCase
    {
        const wchar_t *            name;
        std::string                source;
        std::vector<const char *>  buffers;
    };

    static std::vector<LinkChip>  GetChips()
    {
        return { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network };
    }

    static std::vector<ModuleCase>  GetModules()
    {
        return
        {
            { L"capture",         LinkProgram::GetCaptureModuleSource(),        { "CAPBUF", "CAPEND", "CAPCODE" } },
            { L"block",           LinkProgram::GetBlockModuleSource(),          { "BLKBUF", "VFYBUF", "ZPBUF", "DEVTAB", "STBUF" } },
            { L"13-sector",       LinkProgram::GetThirteenSectorModuleSource(), { "NBUF", "NEND", "SBUF" } },
            { L"raw write",       LinkProgram::GetRawWriteModuleSource(),       { "NBUF", "RVALS", "RZERO", "RCODE" } },
            { L"measure",         LinkProgram::GetMeasureModuleSource(),        {} },
            { L"drive test",      LinkProgram::GetDriveTestModuleSource(),      { "DTSTRM", "DTRTAB", "DTTGT", "DTEND" } },
            { L"step test",       LinkProgram::GetStepTestModuleSource(),       { "QRTAB", "QEND" } },
            { L"disk scan",       LinkProgram::GetDiskScanModuleSource(),       { "DTSTRM", "DTRTAB", "DTTGT", "DTEND" } },
        };
    }

    static void  AssertInsideModuleArea (const wchar_t * what, size_t address)
    {
        std::wstring  message = std::format (L"{} is at ${:04X}, outside ${:04X} to ${:04X}",
                                             what, address, (size_t) LinkProgram::kModuleAddress, kModuleTop);



        Assert::IsTrue (address >= LinkProgram::kModuleAddress && address <= kModuleTop, message.c_str());
    }


    TEST_METHOD (Program_EndsBelowTheTopOfMainMemory)
    {
        std::vector<LinkChip>  chips = GetChips();



        Assert::IsTrue (!chips.empty());

        for (LinkChip chip : chips)
        {
            std::vector<Byte>                      bytes;
            std::string                            errors;
            std::unordered_map<std::string, Word>  symbols;
            size_t                                 end = 0;



            AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors, chip));
            AssertSucceeded (LinkProgram::GetProgramSymbols (chip, symbols));

            end = LinkProgram::kProgramAddress + bytes.size();

            Assert::IsTrue (end <= kMemoryTop, std::format (L"The program ends at ${:X} for chip {}", end, (int) chip).c_str());

            for (const char * name : { "RXEND", "TXEND" })
            {
                auto  found = symbols.find (name);

                if (found != symbols.end())
                {
                    Assert::IsTrue (found->second <= kMemoryTop, TextEncoding::NarrowToWide (std::format ("{} is at ${:X} for chip {}", name, found->second, (int) chip)).c_str());
                }
            }
        }
    }


    TEST_METHOD (EveryModule_AndItsBuffers_FitInTheModuleArea)
    {
        std::vector<ModuleCase>  modules = GetModules();
        std::vector<LinkChip>    chips   = GetChips();



        Assert::IsTrue (!modules.empty());
        Assert::IsTrue (!chips.empty());

        for (const ModuleCase & module : modules)
        {
            for (LinkChip chip : chips)
            {
                std::vector<Byte>                      bytes;
                std::string                            errors;
                std::unordered_map<std::string, Word>  symbols;
                size_t                                 end = 0;



                AssertSucceeded (LinkProgram::AssembleModule (module.source, bytes, errors, chip, false, &symbols));

                end = LinkProgram::kModuleAddress + bytes.size();

                AssertInsideModuleArea (std::format (L"The {} module's end for chip {}", module.name, (int) chip).c_str(), end);

                for (const char * name : module.buffers)
                {
                    auto  found = symbols.find (name);

                    Assert::IsTrue (found != symbols.end(), TextEncoding::NarrowToWide (std::format ("The {} module has no symbol {}", TextEncoding::WideToNarrow (module.name), name)).c_str());
                    AssertInsideModuleArea (TextEncoding::NarrowToWide (name).c_str(), found->second);
                }

                //  The raw write's copies of its loop are built at run time
                //  from RCODE, with no symbol at their end.
                if (symbols.contains ("RCODE"))
                {
                    AssertInsideModuleArea (std::format (L"The {} module's loop copies for chip {}", module.name, (int) chip).c_str(), symbols["RCODE"] + kRawCopies);
                }
            }
        }
    }


    //  A module whose only difference is a 65C02 instruction fails to
    //  assemble, so a module that assembles has 6502 instructions only.
    TEST_METHOD (Module_WithA65C02Instruction_DoesNotAssemble)
    {
        static constexpr const char *  kHeader =
            "        .org $5000\n"
            "        .byte 'C', 'M', 7, 3\n"
            "        .word PROGVER\n"
            "        .word modend - $5000\n"
            "        .word 0\n"
            "        .byte 1\n"
            "        .byte $F0\n"
            "        .word echo\n";

        static constexpr const char *  kNmosTail = "echo:   nop\n        jmp p_main\nmodend:\n";
        static constexpr const char *  kCmosTail = "echo:   bra echo\n        jmp p_main\nmodend:\n";

        std::vector<Byte>  bytes;
        std::string        errors;
        HRESULT            nmos = LinkProgram::AssembleModule (std::string (kHeader) + kNmosTail, bytes, errors);
        HRESULT            cmos = LinkProgram::AssembleModule (std::string (kHeader) + kCmosTail, bytes, errors);



        Assert::IsTrue (SUCCEEDED (nmos), TextEncoding::NarrowToWide (errors).c_str());
        Assert::IsTrue (FAILED (cmos),    L"bra assembled, so the instruction set has 65C02 instructions");
    }


    //  The raw write module and the 13-sector module each assemble, and end
    //  below the buffers at $5500.
    TEST_METHOD (TheRawWriteAndThirteenSectorModules_EndBelowTheirBuffers)
    {
        static constexpr size_t  kBufferOffset = 0x500;

        std::vector<Byte>  module;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleModule (LinkProgram::GetRawWriteModuleSource(), module, errors), TextEncoding::NarrowToWide (errors).c_str());
        Assert::IsTrue (module.size() <= kBufferOffset, std::format (L"The raw write module is {} bytes", module.size()).c_str());

        AssertSucceeded (LinkProgram::AssembleModule (LinkProgram::GetThirteenSectorModuleSource(), module, errors), TextEncoding::NarrowToWide (errors).c_str());
        Assert::IsTrue (module.size() <= kBufferOffset, std::format (L"The 13-sector module is {} bytes", module.size()).c_str());
    }
};
