#include "Pch.h"

#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfLineProgram.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfLineProgramTests
//
//  A DWARF 5 line program built in memory: the file table from
//  .debug_line_str, relative and absolute paths, and the rows the standard,
//  special, and extended opcodes produce.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DwarfLineProgramTests)
    {
    public:

        //  The program, with llvm's header defaults (line_base -5, line_range
        //  14, opcode_base 13):
        //      set_address $2003, set_file 0, advance_line 9, set_column 3, copy
        //      special: address +2, line +1                 (opcode 47)
        //      negate_stmt, special: address +1, line +0    (opcode 32)
        //      negate_stmt, set_file 1, advance_pc 3, copy
        //      const_add_pc (+17), fixed_advance_pc $10, copy
        //      end_sequence
        //      set_address $3000, copy, end_sequence
        static std::vector<Byte> MakeProgram()
        {
            return {
                DW_LNS_extended_op, 5, DW_LNE_set_address, 0x03, 0x20, 0x00, 0x00,
                DW_LNS_set_file, 0,
                DW_LNS_advance_line, 9,
                DW_LNS_set_column, 3,
                DW_LNS_copy,
                47,
                DW_LNS_negate_stmt, 32,
                DW_LNS_negate_stmt, DW_LNS_set_file, 1, DW_LNS_advance_pc, 3, DW_LNS_copy,
                DW_LNS_const_add_pc, DW_LNS_fixed_advance_pc, 0x10, 0x00, DW_LNS_copy,
                DW_LNS_extended_op, 1, DW_LNE_end_sequence,
                DW_LNS_extended_op, 5, DW_LNE_set_address, 0x00, 0x30, 0x00, 0x00,
                DW_LNS_copy,
                DW_LNS_extended_op, 1, DW_LNE_end_sequence,
            };
        }



        static HRESULT Parse (std::vector<Byte> program, DwarfLineProgram & out, std::map<std::string, std::vector<Byte>> & built)
        {
            DwarfImageBuilder                   builder;
            DwarfImageBuilder::LineProgramSpec  spec;
            DwarfSections                       sections;
            std::string                         error;
            uint64_t                            offset = 0;



            builder.AddLineProgram (DwarfImageBuilder::LineProgramSpec());
            spec.directories = { ".", "llvm-mos-sdk\\include" };
            spec.files       = { { "calls.c", 0 }, { "stdint.h", 1 }, { "C:\\abs\\x.h", 1 } };
            spec.program     = std::move (program);
            spec.hasMd5      = true;
            offset           = builder.AddLineProgram (spec);
            built            = builder.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            return DwarfLineProgram::Parse (sections, offset, out, error);
        }



        TEST_METHOD (FileTableComesFromLineStrings)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));
            Assert::AreEqual ((size_t) 2, program.GetDirectories().size());
            Assert::AreEqual ((size_t) 3, program.GetFiles().size());
            Assert::AreEqual (std::string ("calls.c"),  program.GetFiles()[0].name);
            Assert::AreEqual (std::string ("stdint.h"), program.GetFiles()[1].name);
        }



        TEST_METHOD (EachFileHasItsMd5AsHex)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));
            Assert::AreEqual ((size_t) 3, program.GetFiles().size());
            Assert::AreEqual (std::string (32, '0'), program.GetFiles()[0].md5);
        }



        TEST_METHOD (RelativePathJoinsItsDirectoryAndAbsolutePathStandsAlone)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));
            Assert::AreEqual (std::string ("calls.c"),                       program.GetFiles()[0].path, L"directory \".\" adds nothing");
            Assert::AreEqual (std::string ("llvm-mos-sdk\\include\\stdint.h"), program.GetFiles()[1].path);
            Assert::AreEqual (std::string ("C:\\abs\\x.h"),                  program.GetFiles()[2].path);
            Assert::AreEqual (std::string ("src/a.c"), DwarfLineProgram::JoinPath ("src", "a.c"));
            Assert::AreEqual (std::string ("/usr/a.h"), DwarfLineProgram::JoinPath ("src", "/usr/a.h"));
        }



        TEST_METHOD (RowsFollowTheOpcodes)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;
            std::vector<DwarfLineRow>                 rows;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));

            rows = program.GetRows();

            Assert::AreEqual ((size_t) 8, rows.size(), L"six rows and two end-of-sequence rows");

            Assert::AreEqual (0x2003u, rows[0].address);
            Assert::AreEqual (0u,      rows[0].file);
            Assert::AreEqual (10u,     rows[0].line);
            Assert::AreEqual (3u,      rows[0].column);

            Assert::AreEqual (0x2005u, rows[1].address, L"special opcode 47 adds 2 to the address");
            Assert::AreEqual (11u,     rows[1].line,    L"and 1 to the line");

            Assert::AreEqual (0x2006u, rows[2].address);
            Assert::AreEqual (11u,     rows[2].line);

            Assert::AreEqual (0x2009u, rows[3].address);
            Assert::AreEqual (1u,      rows[3].file);

            Assert::AreEqual (0x202au, rows[4].address, L"const_add_pc adds 17, fixed_advance_pc 16");
        }



        TEST_METHOD (IsStmtSetAndClear)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));
            Assert::IsTrue  (program.GetRows()[1].isStatement);
            Assert::IsFalse (program.GetRows()[2].isStatement, L"negate_stmt clears is_stmt");
            Assert::IsTrue  (program.GetRows()[3].isStatement, L"a second negate_stmt sets it again");
        }



        TEST_METHOD (EndOfSequenceEndsTheRunAndResetsTheState)
        {
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            Assert::AreEqual (S_OK, Parse (MakeProgram(), program, built));
            Assert::IsFalse  (program.GetRows()[4].isEndSequence);
            Assert::IsTrue   (program.GetRows()[5].isEndSequence);
            Assert::AreEqual (0x202au, program.GetRows()[5].address);

            Assert::AreEqual (0x3000u, program.GetRows()[6].address);
            Assert::AreEqual (1u,      program.GetRows()[6].line, L"the line restarts at 1");
            Assert::AreEqual (1u,      program.GetRows()[6].file, L"and the file at 1");
            Assert::AreEqual (0u,      program.GetRows()[6].column);
            Assert::IsTrue   (program.GetRows()[6].isStatement);
        }



        TEST_METHOD (ProgramCutShortFails)
        {
            HRESULT  hr = S_OK;
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            hr = Parse ({ DW_LNS_extended_op, 5, DW_LNE_set_address, 0x03 }, program, built);
            Assert::IsTrue (FAILED (hr));
        }



        //  A line program with a header written byte by byte. `tables` is
        //  the directory and file tables, after an opcode_base of 1.
        static HRESULT ParseRaw (const std::vector<Byte> & tables, uint32_t extraHeaderLength, DwarfLineProgram & out, std::string & error)
        {
            constexpr uint32_t  kFieldsBeforeTables = 6;
            constexpr uint32_t  kFieldsBeforeLength = 8;
            std::vector<Byte>   line;
            DwarfSections       sections;
            uint32_t            headerLength        = kFieldsBeforeTables + (uint32_t) tables.size();



            DwarfImageBuilder::AppendUnsigned (line, kFieldsBeforeLength + headerLength, sizeof (uint32_t));
            DwarfImageBuilder::AppendUnsigned (line, DwarfLineProgram::kVersion, sizeof (uint16_t));
            line.push_back (sizeof (uint32_t));
            line.push_back (0);
            DwarfImageBuilder::AppendUnsigned (line, headerLength + extraHeaderLength, sizeof (uint32_t));
            line.insert (line.end(), { 1, 1, 1, 0xfb, 14, 1 });
            line.insert (line.end(), tables.begin(), tables.end());

            sections.line = line;
            return DwarfLineProgram::Parse (sections, 0, out, error);
        }



        //  A length of 2^64 - 11 wraps the cursor back to the opcode itself.
        TEST_METHOD (ExtendedOpcodeLengthThatWrapsFails)
        {
            HRESULT                                   hr      = S_OK;
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            hr = Parse ({ DW_LNS_extended_op, 0xf5, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x80 }, program, built);
            Assert::IsTrue (FAILED (hr));
        }



        TEST_METHOD (SetAddressWiderThanEightBytesFails)
        {
            HRESULT                                   hr      = S_OK;
            DwarfLineProgram                          program;
            std::map<std::string, std::vector<Byte>>  built;



            hr = Parse ({ DW_LNS_extended_op, 10, DW_LNE_set_address, 1, 2, 3, 4, 5, 6, 7, 8, 9, DW_LNS_copy }, program, built);
            Assert::IsTrue (FAILED (hr));
        }



        TEST_METHOD (EntryCountPastTheEndOfTheUnitFails)
        {
            HRESULT            hr      = S_OK;
            DwarfLineProgram   program;
            std::string        error;
            std::vector<Byte>  tables  = { 0, 0xe8, 0x07, 0, 0 };   // no format, 1000 directories



            hr = ParseRaw (tables, 0, program, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find ("1000") != std::string::npos);
        }



        TEST_METHOD (EmptyTablesParse)
        {
            DwarfLineProgram  program;
            std::string       error;



            Assert::AreEqual (S_OK, ParseRaw ({ 0, 0, 0, 0 }, 0, program, error));
            Assert::IsTrue   (program.GetFiles().empty());
        }



        TEST_METHOD (HeaderLengthPastTheEndOfTheUnitFails)
        {
            HRESULT           hr      = S_OK;
            DwarfLineProgram  program;
            std::string       error;



            hr = ParseRaw ({ 0, 0, 0, 0 }, 0x100, program, error);
            Assert::IsTrue (FAILED (hr));
        }
    };
}
