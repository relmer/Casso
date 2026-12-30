#include "Pch.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalTargetMemory.h"
#include "DebuggerTests/MockDebugTarget.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRig
//
//  A mock machine stopped at the fetch of an instruction in procedure 2 of
//  segment 1.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    struct PascalRig
    {
        static constexpr Word  kCode   = 0x8000;
        static constexpr Word  kMp     = 0x7000;
        static constexpr int   kOffset = 2;

        const PascalInterpreterTable::Row  & row;
        MockDebugTarget                      target;
        PascalTargetMemory                   memory;
        PascalMachine                        machine;
        PascalImageBuilder                   builder;
        Word                                 seg = 0;

        explicit PascalRig (const PascalInterpreterTable::Row & interpreter)
            : row (interpreter), memory (target), machine (memory), builder (target, interpreter.info)
        {
            BuiltFrame  frame;



            frame.mp    = kMp;
            frame.words = { 11, 22 };

            builder.PutInterpreter (row);
            seg = builder.LoadSegment (MakeSegment (5), kCode);
            builder.PutFrame (frame);
            builder.Run (seg, 2, kOffset, kMp);
            target.registers.sp = frame.sp;

            Assert::IsTrue (machine.Update (false));
        }

        static BuiltSegment MakeSegment (Byte constant)
        {
            BuiltSegment  segment;



            segment.number             = 1;
            segment.name               = "LOOPS";
            segment.procedures         = { PascalImageBuilder::MakeProcedure (0), PascalImageBuilder::MakeProcedure (1) };
            segment.procedures[1].code[1] = constant;

            return segment;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalMachineTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalMachineTests)
    {
    public:

        TEST_METHOD (Every_register_is_read_and_written)
        {
            PascalRig  rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));



            for (int i = 0; i < (int) PascalRegister::Count_; i++)
            {
                PascalRegister   which = (PascalRegister) i;
                Word             value = (which == PascalRegister::Sp) ? (Word) 0x01C4 : (Word) (0x4000 + i * 0x101);
                PascalRegisters  registers;

                Assert::AreNotEqual ("", PascalMachine::GetName (which));
                Assert::IsTrue      (rig.machine.TrySetRegister (which, value));
                Assert::IsTrue      (rig.machine.TryGetRegisters (registers));
                Assert::AreEqual    (value, registers.Get (which));
            }

            Assert::AreEqual ((Byte) 0xC4, rig.target.registers.sp);
            Assert::IsFalse  (rig.machine.TrySetRegister (PascalRegister::Sp, 0x2000), L"SP is in page 1");
        }

        TEST_METHOD (The_location_is_from_SEG_JTAB_and_IPC_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                PascalRig       rig (row);
                PascalLocation  location;

                Assert::IsTrue   (rig.machine.TryGetLocation (location));
                Assert::AreEqual (1, location.segment);
                Assert::AreEqual (2, location.procedure);
                Assert::AreEqual (1, location.lexLevel);
                Assert::AreEqual (PascalRig::kOffset, location.offset);
                Assert::AreEqual (4, location.data);
                Assert::IsTrue   (rig.machine.IsAtFetch());

                rig.target.registers.pc++;
                Assert::IsFalse (rig.machine.IsAtFetch());
            }
        }

        TEST_METHOD (A_register_outside_the_procedure_is_no_location)
        {
            PascalRig       rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_11));
            PascalLocation  location;



            Assert::IsTrue  (rig.machine.TrySetRegister (PascalRegister::Ipc, 0x1234));
            Assert::IsFalse (rig.machine.TryGetLocation (location));

            rig.builder.Run (rig.seg, 2, 0, PascalRig::kMp);
            Assert::IsTrue  (rig.machine.TryGetLocation (location));
            Assert::IsTrue  (rig.machine.TrySetRegister (PascalRegister::Jtab, (Word) (rig.builder.GetJtab (rig.seg, 2) + 1)));
            Assert::IsFalse (rig.machine.TryGetLocation (location));
        }

        TEST_METHOD (The_stack_is_what_the_procedure_pushed_newest_first)
        {
            PascalRig                     rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_10));
            std::vector<PascalStackWord>  words;



            rig.machine.GetStack (words);
            Assert::AreEqual ((size_t) 0, words.size());

            rig.builder.Push (0x1111);
            rig.builder.Push (0x2222);
            rig.machine.GetStack (words);

            Assert::AreEqual ((size_t) 2, words.size());
            Assert::AreEqual ((Word) 0x2222, words[0].value);
            Assert::AreEqual ((Word) 0x1111, words[1].value);

            Assert::IsTrue  (rig.machine.TrySetStackWord (1, 0x3333));
            Assert::IsFalse (rig.machine.TrySetStackWord (2, 0));
            rig.machine.GetStack (words);
            Assert::AreEqual ((Word) 0x3333, words[1].value);
        }

        TEST_METHOD (ROM_over_the_interpreter_leaves_it_found_and_a_reset_does_not)
        {
            PascalRig  rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_12));



            std::fill (rig.target.memory.begin() + 0xD000, rig.target.memory.end(), (Byte) 0);
            rig.target.isCardRamMapped = false;
            Assert::IsTrue (rig.machine.Update (false));

            rig.machine.Clear();
            Assert::IsFalse (rig.machine.Update (false));
        }

        TEST_METHOD (With_no_interpreter_every_query_is_empty)
        {
            MockDebugTarget                   target;
            PascalTargetMemory                memory  (target);
            PascalMachine                     machine (memory);
            PascalRegisters                   registers;
            PascalLocation                    location;
            std::vector<PascalStackWord>      words;
            std::vector<PascalLoadedSegment>  segments;



            Assert::IsFalse (machine.Update (true));
            Assert::IsFalse (machine.HasInterpreter());
            Assert::IsFalse (machine.IsAtFetch());
            Assert::IsFalse (machine.TryGetRegisters (registers));
            Assert::IsFalse (machine.TrySetRegister (PascalRegister::Mp, 0));
            Assert::IsFalse (machine.TryGetLocation (location));

            machine.GetStack (words);
            PascalSegmentTable::Read (machine, segments);
            Assert::IsTrue (words.empty() && segments.empty());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalSegmentTableTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalSegmentTableTests)
    {
    public:

        static PascalCodeImage ReadFile (const BuiltSegment & segment)
        {
            PascalCodeImage  image;
            std::string      error;
            HRESULT          hr = PascalCodeImage::Read (PascalImageBuilder::MakeCodeFile ({ &segment, 1 }), image, error);



            Assert::AreEqual (S_OK, hr);

            return image;
        }

        TEST_METHOD (Loaded_segments_have_the_hash_of_their_file_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                PascalRig                         rig (row);
                BuiltSegment                      released = PascalRig::MakeSegment (9);
                std::vector<PascalLoadedSegment>  segments;

                released.number = 5;
                rig.builder.LoadSegment (released, 0x5000);
                rig.builder.SetCount (5, 0);

                PascalSegmentTable::Read (rig.machine, segments);

                Assert::AreEqual ((size_t) 1, segments.size());
                Assert::AreEqual (1, segments[0].code.number);
                Assert::AreEqual (rig.seg, segments[0].last);
                Assert::AreEqual (PascalRig::kCode, segments[0].first);
                Assert::AreEqual (ReadFile (PascalRig::MakeSegment (5)).GetSegments()[0].hash, segments[0].code.hash);
                Assert::AreNotEqual (ReadFile (PascalRig::MakeSegment (6)).GetSegments()[0].hash, segments[0].code.hash);
            }
        }

        TEST_METHOD (A_segment_is_matched_to_the_file_with_its_code)
        {
            PascalRig                rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true));
            PascalLoadedSegment      segment;
            PascalCodeFiles          files;
            DebugMountedDisk         disk;
            const PascalCodeImage  * found = nullptr;



            Assert::IsTrue (PascalSegmentTable::TryRead (rig.machine, rig.seg, segment));
            Assert::IsNull (files.FindSegment (1, segment.code.hash), L"no disk");

            disk.sectors = PascalImageBuilder::MakeDisk ("WORK");
            PascalImageBuilder::AddCode (disk.sectors, "OTHER.CODE", PascalRig::MakeSegment (6));
            PascalImageBuilder::AddCode (disk.sectors, "LOOPS.CODE", PascalRig::MakeSegment (5));
            files.SetDisks ({ disk });

            Assert::AreEqual ((size_t) 2, files.GetFiles().size());
            found = files.FindSegment (1, segment.code.hash);
            Assert::IsNotNull (found);
            Assert::AreEqual  (std::string ("LOOPS.CODE"), found->GetId().file);
            Assert::AreEqual  (std::string ("WORK"), found->GetId().volume);
        }
    };
}
