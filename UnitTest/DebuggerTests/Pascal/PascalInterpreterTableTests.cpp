#include "Pch.h"

#include "Debugger/Pascal/PascalInterpreterSearch.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalTargetMemory.h"
#include "DebuggerTests/MockDebugTarget.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTableTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalInterpreterTableTests)
    {
    public:

        TEST_METHOD (Each_row_is_found_by_its_signature_alone)
        {
            std::span<const PascalInterpreterTable::Row>  rows    = PascalInterpreterTable::GetRows();
            int                                           checked = 0;



            for (const PascalInterpreterTable::Row & row : rows)
            {
                MockDebugTarget     target;
                PascalTargetMemory  memory (target);

                PascalImageBuilder (target, row.info).PutInterpreter (row);

                for (const PascalInterpreterTable::Row & other : rows)
                {
                    Assert::AreEqual (&other == &row, PascalInterpreterTable::Matches (other, memory));
                    checked++;
                }

                Assert::IsTrue (PascalInterpreterTable::Find (memory) == &row.info);
            }

            Assert::IsTrue (checked > 0);
        }

        TEST_METHOD (Every_version_has_a_row_and_a_text)
        {
            static constexpr PascalVersion  kVersions[] = { PascalVersion::Apple2_10, PascalVersion::Apple2_11, PascalVersion::Apple2_12, PascalVersion::Apple2_13,
                                                             PascalVersion::Apple3_10, PascalVersion::Apple3_11, PascalVersion::Apple3_12 };
            std::set<std::string>           texts;



            for (PascalVersion version : kVersions)
            {
                PascalImageBuilder::GetRow (version);
            }

            PascalImageBuilder::GetRow (PascalVersion::Apple2_12, true);
            PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true);
            PascalImageBuilder::GetRow (PascalVersion::Apple2_11, false, PascalBuild::RunTime);

            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                texts.insert (PascalInterpreterTable::GetText (row.info));
            }

            Assert::AreEqual (PascalInterpreterTable::GetRows().size(), texts.size(), L"no two rows have the same text");
        }

        TEST_METHOD (No_interpreter_no_row)
        {
            MockDebugTarget     target;
            PascalTargetMemory  memory (target);



            Assert::IsNull (PascalInterpreterTable::Find (memory));
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalInterpreterSearchTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalInterpreterSearchTests)
    {
    public:

        static constexpr Word  kTable = 0x6000;
        static constexpr Word  kFetch = 0x6245;

        static void Put (MockDebugTarget & target, Word address, std::initializer_list<int> bytes)
        {
            for (int value : bytes)
            {
                target.memory[address++] = (Byte) value;
            }
        }

        static void PutRoutine (MockDebugTarget & target, PCodeOp opcode, int count, Word routine)
        {
            for (int i = 0; i < count; i++)
            {
                Put (target, (Word) (kTable + ((int) opcode - PCodeDialect::kFirstOpcode + i) * 2), { routine & 0xFF, routine >> 8 });
            }
        }

        //  An interpreter at $6000 with BASE at $80.
        static void PutInterpreter (MockDebugTarget & target)
        {
            PutRoutine (target, PCodeOp::Sldl, 16, 0x6300);
            PutRoutine (target, PCodeOp::Sldo, 16, 0x6310);
            PutRoutine (target, PCodeOp::Lde,  1,  0x6320);
            PutRoutine (target, PCodeOp::Cxp,  1,  0x6340);

            Put (target, 0x61C0, { 0x8D, 0xE0, 0x5D, 0xA9, 0x00, 0x8D, 0xE1, 0x5D });
            Put (target, kFetch - 2, { 0xA0, 0x00, 0xB1, 0x88, 0x10, 0xEF, 0x0A });
            Put (target, 0x6300, { 0xE9, 0xA3, 0xA8, 0xB1, 0x82, 0x48 });
            Put (target, 0x6310, { 0xE9, 0xC3, 0xA8, 0xB1, 0x80, 0x48 });
            Put (target, 0x6320, { 0xA0, 0x01, 0xB1, 0x88, 0x0A, 0xAA, 0xBD, 0x9E, 0x5D });
            Put (target, 0x6340, { 0xA0, 0x02, 0xB1, 0x88, 0x20, 0x00, 0x64 });
            Put (target, 0x6400, { 0x85, 0x86, 0x0A, 0xA8, 0xB9, 0x1E, 0x5D });
        }

        TEST_METHOD (An_interpreter_at_another_address_is_found)
        {
            MockDebugTarget        target;
            PascalTargetMemory     memory (target);
            PascalInterpreterInfo  info;



            PutInterpreter (target);

            Assert::IsTrue   (PascalInterpreterSearch::TryFind (memory, info));
            Assert::IsTrue   (info.version == PascalVersion::Unknown);
            Assert::AreEqual (kTable,        info.opcodeTable);
            Assert::AreEqual (kFetch,        info.fetch);
            Assert::AreEqual ((Word) 0,      info.otherFetches[0]);
            Assert::AreEqual ((Word) 0x61C0, info.error);
            Assert::AreEqual ((Word) 0x6400, info.loader);
            Assert::AreEqual ((Word) 0x5D9E, info.segmentTable);
            Assert::AreEqual ((Word) 0x5D1E, info.segmentCounts);
            Assert::AreEqual ((Byte) 0x80,   info.base);
            Assert::AreEqual ((Byte) 0x82,   info.mp);
            Assert::AreEqual ((Byte) 0x84,   info.jtab);
            Assert::AreEqual ((Byte) 0x86,   info.seg);
            Assert::AreEqual ((Byte) 0x88,   info.ipc);
            Assert::AreEqual ((Byte) 0x8C,   info.kp);
            Assert::IsFalse  (info.is128K);
        }

        TEST_METHOD (Similar_code_is_not_an_interpreter)
        {
            MockDebugTarget        target;
            PascalTargetMemory     memory (target);
            PascalInterpreterInfo  info;



            Assert::IsFalse (PascalInterpreterSearch::TryFind (memory, info), L"empty memory");

            Put (target, kFetch - 2, { 0xA0, 0x00, 0xB1, 0x88, 0x10, 0xEF, 0x0A });
            Assert::IsFalse (PascalInterpreterSearch::TryFind (memory, info), L"the fetch alone");

            PutInterpreter (target);
            target.memory[0x6304] = 0x70;
            Assert::IsFalse (PascalInterpreterSearch::TryFind (memory, info), L"MP isn't beside IPC");
        }

        TEST_METHOD (The_search_runs_only_on_request)
        {
            MockDebugTarget     target;
            PascalTargetMemory  memory (target);
            PascalMachine       machine (memory);



            PutInterpreter (target);

            Assert::IsFalse (machine.Update (false));
            Assert::IsTrue  (machine.Update (true));
            Assert::IsTrue  (machine.Update (false), L"found before");

            target.memory[kFetch] = 0;
            Assert::IsFalse (machine.Update (false), L"the interpreter is gone");
        }
    };
}
