#include "Pch.h"

#include "Debugger/Pascal/PascalFrameWalker.h"
#include "DebuggerTests/Pascal/PascalRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWalkerTests
//
//  Mark stacks built in memory, each frame at a lower address than its
//  caller's.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalFrameWalkerTests)
    {
    public:

        static constexpr Word  kOuterMp = 0x7800;

        //  A frame of a procedure that was called from an offset in another.
        static void PutCall (PascalRig & rig, Word mp, Word callerMp, Word callerSeg, int callerProcedure, int callerOffset, Word staticLink)
        {
            BuiltFrame  frame;



            frame.mp          = mp;
            frame.dynamicLink = callerMp;
            frame.staticLink  = staticLink;
            frame.seg         = callerSeg;
            frame.jtab        = rig.builder.GetJtab (callerSeg, callerProcedure);
            frame.ipc         = (Word) (rig.builder.GetEnter (callerSeg, callerProcedure) + callerOffset);
            rig.builder.PutFrame (frame);
        }

        //  The program's frame, whose link is to itself.
        static void PutOutermost (PascalRig & rig)
        {
            PutCall (rig, kOuterMp, kOuterMp, rig.seg, 1, 0, kOuterMp);
        }

        TEST_METHOD (Frames_are_innermost_first_with_their_place)
        {
            PascalRig                 rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            std::vector<PascalFrame>  frames;



            PutOutermost (rig);
            PutCall (rig, PascalRig::kMp, kOuterMp, rig.seg, 1, 3, kOuterMp);

            PascalFrameWalker::Walk (rig.machine, frames);

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual (2, frames[0].location.procedure);
            Assert::AreEqual (PascalRig::kOffset, frames[0].location.offset);
            Assert::IsFalse  (frames[0].isCaller);
            Assert::AreEqual (1, frames[1].location.procedure);
            Assert::AreEqual (3, frames[1].location.offset);
            Assert::AreEqual (kOuterMp, frames[1].mp);
            Assert::IsTrue   (frames[1].isCaller);
        }

        TEST_METHOD (Each_activation_of_a_recursive_procedure_is_a_frame)
        {
            constexpr Word            kStep = 0x100;
            PascalRig                 rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_11));
            std::vector<PascalFrame>  frames;



            PutOutermost (rig);
            PutCall (rig, PascalRig::kMp + 2 * kStep, kOuterMp,                       rig.seg, 1, 3, kOuterMp);
            PutCall (rig, PascalRig::kMp + kStep,     PascalRig::kMp + 2 * kStep,     rig.seg, 2, 5, kOuterMp);
            PutCall (rig, PascalRig::kMp,             PascalRig::kMp + kStep,         rig.seg, 2, 5, kOuterMp);

            PascalFrameWalker::Walk (rig.machine, frames);

            Assert::AreEqual ((size_t) 4, frames.size());

            for (size_t i = 0; i < 3; i++)
            {
                Assert::AreEqual (2, frames[i].location.procedure);
                Assert::AreEqual ((Word) (PascalRig::kMp + i * kStep), frames[i].mp);
            }

            Assert::AreEqual (1, frames[3].location.procedure);
        }

        TEST_METHOD (The_static_link_leads_to_the_enclosing_procedure)
        {
            PascalRig  rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            Word       mp = 0;



            PutOutermost (rig);
            PutCall (rig, PascalRig::kMp, kOuterMp, rig.seg, 1, 3, kOuterMp);

            Assert::IsTrue   (PascalFrameWalker::TryGetOuterFrame (rig.machine, PascalRig::kMp, 0, mp));
            Assert::AreEqual (PascalRig::kMp, mp);
            Assert::IsTrue   (PascalFrameWalker::TryGetOuterFrame (rig.machine, PascalRig::kMp, 1, mp));
            Assert::AreEqual (kOuterMp, mp);
            Assert::IsFalse  (PascalFrameWalker::TryGetOuterFrame (rig.machine, PascalRig::kMp, 2, mp), L"the outermost frame's link is to itself");
        }

        TEST_METHOD (A_caller_in_auxiliary_memory_is_read_from_there)
        {
            constexpr Word            kOther = 0x6000;
            PascalRig                 rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true));
            BuiltSegment              segment = PascalRig::MakeSegment (6);
            std::vector<PascalFrame>  frames;
            Word                      seg     = 0;
            Byte                      value   = 0;



            segment.number = 4;
            seg            = rig.builder.LoadSegment (segment, kOther);

            PutCall (rig, kOuterMp,       kOuterMp, seg, 1, 0, kOuterMp);
            PutCall (rig, PascalRig::kMp, kOuterMp, seg, 1, 3, kOuterMp);

            PascalFrameWalker::Walk (rig.machine, frames);

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual (4, frames[1].location.segment);
            Assert::AreEqual (3, frames[1].location.offset);
            Assert::IsTrue   (rig.target.TryPeek (seg, value));
            Assert::AreEqual ((Byte) 0, value, L"main memory has nothing there");
        }

        TEST_METHOD (A_damaged_link_ends_the_walk_with_what_was_read)
        {
            PascalRig                 rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            std::vector<PascalFrame>  frames;



            PutCall (rig, PascalRig::kMp, PascalRig::kMp - 0x200, rig.seg, 1, 3, 0);
            PascalFrameWalker::Walk (rig.machine, frames);
            Assert::AreEqual ((size_t) 1, frames.size(), L"a link to a lower address");

            PutCall (rig, PascalRig::kMp, kOuterMp, rig.seg, 1, 3, 0);
            rig.builder.PokeData (PascalRig::kMp + PascalMachine::kSavedJtab, 0x1234);
            PascalFrameWalker::Walk (rig.machine, frames);
            Assert::AreEqual ((size_t) 1, frames.size(), L"a caller that is no procedure");
        }
    };
}
