#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/ElfDebugFileBuilder.h"
#include "Debugger/DebugFile.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilderTests
//
//  An llvm-mos ELF built in memory, turned into a DebugFile: one unit,
//  bounce.c, whose line program has line 5 at $2003-$2004, line 6 at $2005 as
//  a statement, and line 6 again at $2006-$2008 not as a statement; and .symtab
//  with main in a section, ball as an object, and __rc0 as an absolute
//  symbol.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    using Value = DwarfImageBuilder::Value;



    TEST_CLASS (ElfDebugFileBuilderTests)
    {
    public:

        static constexpr uint64_t  kUnitCode       = 1;
        static constexpr Byte      kSymbolObject   = 1;
        static constexpr Byte      kSymbolFunction = 2;
        static constexpr Byte      kBindGlobal     = 1;
        static constexpr uint16_t  kTextSection    = 1;

        static Value N (uint64_t n) { return Value::MakeNumber (n); }

        static void AddSymbols (DwarfImageBuilder & b)
        {
            b.AddSymbol ("main",  0x2003, 6, kSymbolFunction, kBindGlobal, kTextSection);
            b.AddSymbol ("ball",  0x0300, 4, kSymbolObject,   kBindGlobal, kTextSection);
            b.AddSymbol ("__rc0", 0x0002, 0, 0,               kBindGlobal);
            b.AddSymbol ("__stack", 0xBF00, 0, 0,             kBindGlobal);
        }

        static std::vector<Byte> MakeImage (const std::string & sourceName, Byte md5Fill = 0, bool hasLineZero = false)
        {
            DwarfImageBuilder                   b;
            DwarfImageBuilder::LineProgramSpec  spec;
            uint64_t                            lines = 0;



            spec.directories = { "." };
            spec.files       = { { sourceName, 0 } };
            spec.hasMd5      = md5Fill != 0;
            spec.md5Fill     = md5Fill;
            spec.program     = hasLineZero ? std::vector<Byte> {
                DW_LNS_extended_op, 5, DW_LNE_set_address, 0x03, 0x20, 0x00, 0x00,
                DW_LNS_set_file, 0,
                DW_LNS_advance_line, 4, DW_LNS_copy,
                DW_LNS_advance_pc, 2, DW_LNS_advance_line, 0x7B, DW_LNS_copy,
                DW_LNS_advance_pc, 3,
                DW_LNS_extended_op, 1, DW_LNE_end_sequence,
            } : std::vector<Byte> {
                DW_LNS_extended_op, 5, DW_LNE_set_address, 0x03, 0x20, 0x00, 0x00,
                DW_LNS_set_file, 0,
                DW_LNS_advance_line, 4, DW_LNS_copy,
                DW_LNS_advance_pc, 2, DW_LNS_advance_line, 1, DW_LNS_copy,
                DW_LNS_advance_pc, 1, DW_LNS_negate_stmt, DW_LNS_copy,
                DW_LNS_advance_pc, 3,
                DW_LNS_extended_op, 1, DW_LNE_end_sequence,
            };
            lines = b.AddLineProgram (spec);

            b.AddAbbrev (kUnitCode, DW_TAG_compile_unit, false, {
                { DW_AT_name, DW_FORM_strx1 }, { DW_AT_producer, DW_FORM_strx1 }, { DW_AT_stmt_list, DW_FORM_sec_offset },
                { DW_AT_str_offsets_base, DW_FORM_sec_offset }, { DW_AT_addr_base, DW_FORM_sec_offset },
                { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 } });
            b.AddUnit (kUnitCode, { N (b.AddString (sourceName)), N (b.AddString ("clang")), N (lines),
                                    N (DwarfImageBuilder::kStrOffsetsBase), N (DwarfImageBuilder::kAddrBase),
                                    N (b.AddAddress (0x2003)), N (6) });
            AddSymbols (b);
            return b.Build();
        }

        static std::vector<Byte> MakeImageWithoutDwarf()
        {
            DwarfImageBuilder  b;



            AddSymbols (b);
            return b.Build();
        }

        static DebugFile BuildFile (const std::vector<Byte> & image, std::vector<std::string> & notes)
        {
            DebugFile    file;
            std::string  error;



            Assert::AreEqual (S_OK, ElfDebugFileBuilder::Build (image, "bounce.sys.elf", file, notes, error), TextEncoding::NarrowToWide (error).c_str());
            return file;
        }

        static const DebugLine * FindLine (const DebugFile & file, int line, bool isStatement)
        {
            for (const DebugLine & each : file.lines)
            {
                if (each.line == line && each.isStatement == isStatement)
                {
                    return &each;
                }
            }

            return nullptr;
        }

        static const DebugSymbol * FindSymbol (const DebugFile & file, const std::string & name)
        {
            for (const DebugSymbol & each : file.symbols)
            {
                if (each.name == name)
                {
                    return &each;
                }
            }

            return nullptr;
        }



        TEST_METHOD (TheSourceFileComesFromTheLineTable)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("bounce.c"), notes);



            Assert::AreEqual ((size_t) 1, file.files.size());
            Assert::AreEqual (std::string ("bounce.c"), file.files[0].name);
            Assert::IsTrue   (file.cDebugInfo != nullptr);
            Assert::IsTrue   (notes.empty(), L"nothing was skipped");
        }


        TEST_METHOD (TheSourceFileHasTheMd5FromTheLineTable)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("bounce.c", 0xAB), notes);



            Assert::AreEqual ((size_t) 1, file.files.size());
            Assert::AreEqual (std::string ("abababababababababababababababab"), file.files[0].md5);
        }


        TEST_METHOD (ARelativeSourcePathStaysRelativeToTheElfsFolder)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("src\\bounce.c"), notes);



            Assert::AreEqual (std::string ("src/bounce.c"), file.files.at (0).name, L"a debug file's source paths are relative to its folder");
        }


        TEST_METHOD (OneSegmentAtZeroHoldsEverySpan)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("bounce.c"), notes);



            Assert::AreEqual ((size_t) 1, file.segments.size());
            Assert::AreEqual ((uint32_t) 0, file.segments[0].start);
            Assert::AreEqual ((size_t) 3, file.spans.size());
            Assert::AreEqual ((uint32_t) 0x2003, file.spans[0].start);
            Assert::AreEqual ((uint32_t) 2,      file.spans[0].size);
            Assert::AreEqual ((uint32_t) 0x2006, file.spans[2].start);
            Assert::AreEqual ((uint32_t) 3,      file.spans[2].size);
        }


        TEST_METHOD (LinesHaveTheirStatementFlag)
        {
            std::vector<std::string>  notes;
            DebugFile                 file      = BuildFile (MakeImage ("bounce.c"), notes);
            const DebugLine         * five      = FindLine (file, 5, true);
            const DebugLine         * six       = FindLine (file, 6, true);
            const DebugLine         * sixNoStmt = FindLine (file, 6, false);



            Assert::AreEqual ((size_t) 3, file.lines.size());
            Assert::IsNotNull (five);
            Assert::IsNotNull (six);
            Assert::IsNotNull (sixNoStmt);
            Assert::IsTrue    (five->type == DebugLineType::External, L"a C line comes before an assembler line");
            Assert::AreEqual  ((size_t) 1, sixNoStmt->spans.size());
            Assert::AreEqual  ((uint32_t) 0x2006, file.spans[sixNoStmt->spans[0]].start);
        }


        //  The compiler writes a row of line 0 for code with no line of its own. Its
        //  addresses show the line before it, not a gap, and are not a statement.
        TEST_METHOD (ALineZeroRowTakesThePrecedingLineAsANonStatement)
        {
            std::vector<std::string>  notes;
            DebugFile                 file       = BuildFile (MakeImage ("bounce.c", 0, true), notes);
            const DebugLine         * five       = FindLine (file, 5, true);
            const DebugLine         * fiveNoStmt = FindLine (file, 5, false);



            Assert::AreEqual  ((size_t) 2, file.lines.size());
            Assert::IsNotNull (five);
            Assert::IsNotNull (fiveNoStmt);
            Assert::AreEqual  ((uint32_t) 0x2003, file.spans[five->spans[0]].start);
            Assert::AreEqual  ((uint32_t) 0x2005, file.spans[fiveNoStmt->spans[0]].start);
            Assert::AreEqual  ((uint32_t) 3,      file.spans[fiveNoStmt->spans[0]].size);
        }


        TEST_METHOD (TheSoftStackTopIsTheStackSymbol)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("bounce.c"), notes);



            Assert::IsNotNull (file.cDebugInfo.get());
            Assert::IsTrue    (file.cDebugInfo->softStackTop.has_value());
            Assert::AreEqual  ((Word) 0xBF00, *file.cDebugInfo->softStackTop);
        }


        TEST_METHOD (SymbolsComeFromTheSymbolTable)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImage ("bounce.c"), notes);
            const DebugSymbol       * main = FindSymbol (file, "main");
            const DebugSymbol       * ball = FindSymbol (file, "ball");
            const DebugSymbol       * rc0  = FindSymbol (file, "__rc0");



            Assert::IsNotNull (main);
            Assert::IsNotNull (ball);
            Assert::IsNotNull (rc0);
            Assert::AreEqual  ((uint32_t) 0x2003, main->value);
            Assert::AreEqual  (std::string ("lab"), main->type);
            Assert::AreEqual  ((uint32_t) 4, ball->size);
            Assert::AreEqual  (std::string ("equ"), rc0->type, L"an absolute symbol is a value, not an address");
        }


        TEST_METHOD (AnImageWithoutDwarfLoadsSymbolsOnly)
        {
            std::vector<std::string>  notes;
            DebugFile                 file = BuildFile (MakeImageWithoutDwarf(), notes);



            Assert::IsTrue   (file.cDebugInfo == nullptr);
            Assert::IsTrue   (file.lines.empty());
            Assert::AreEqual ((size_t) 4, file.symbols.size());
            Assert::AreEqual ((size_t) 1, notes.size());
            Assert::AreEqual (std::string ("bounce.sys.elf has no DWARF 5 debug info, so only its symbols are loaded. Build with -g for C debugging."), notes[0]);
        }


        TEST_METHOD (BytesThatAreNotAnElfFail)
        {
            std::vector<Byte>         bytes = { 1, 2, 3, 4 };
            std::vector<std::string>  notes;
            DebugFile                 file;
            std::string               error;
            HRESULT                   hr    = S_OK;



            hr = ElfDebugFileBuilder::Build (bytes, "x.elf", file, notes, error);

            Assert::IsTrue  (FAILED (hr));
            Assert::IsFalse (error.empty());
        }
    };
}
