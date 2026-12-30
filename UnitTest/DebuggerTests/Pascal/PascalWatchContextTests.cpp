#include "Pch.h"

#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalWatchContext.h"
#include "DebuggerTests/Pascal/PascalRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContextTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalWatchContextTests)
    {
    public:

        TEST_METHOD (A_frame_has_its_parameter_and_local_words_in_every_build)
        {
            for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
            {
                PascalRig                     rig (row);
                std::vector<PascalFrame>      frames;
                std::vector<PascalFrameWord>  words;

                PascalFrameWalker::Walk (rig.machine, frames);
                Assert::AreEqual ((size_t) 1, frames.size());

                frames[0].location.parameters = 2;
                frames[0].location.data       = 2;
                PascalWatchContext::GetWords (rig.machine, frames[0], words);

                Assert::AreEqual ((size_t) 2, words.size());
                Assert::AreEqual (1, words[0].number);
                Assert::AreEqual ((Word) 11, words[0].value);
                Assert::IsTrue   (words[0].isParameter);
                Assert::AreEqual (2, words[1].number);
                Assert::AreEqual ((Word) 22, words[1].value);
                Assert::IsFalse  (words[1].isParameter);
                Assert::AreEqual ((Word) (words[0].address + 2), words[1].address);
            }
        }

        TEST_METHOD (A_procedure_with_no_words_has_none)
        {
            PascalRig                     rig (PascalImageBuilder::GetRow (PascalVersion::Apple2_13));
            std::vector<PascalFrame>      frames;
            std::vector<PascalFrameWord>  words;



            PascalFrameWalker::Walk (rig.machine, frames);
            Assert::AreEqual ((size_t) 1, frames.size());
            frames[0].location.data = 0;
            PascalWatchContext::GetWords (rig.machine, frames[0], words);
            Assert::IsTrue (words.empty());
        }
    };
}
