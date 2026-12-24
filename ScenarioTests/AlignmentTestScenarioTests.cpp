#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestScenarioTests
//
//  A whole alignment run on a centered head: every test track, track 0 again
//  at the end, and every finding green. All eight tracks take longer than a
//  machine test may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AlignmentTestScenarioTests), public AlignmentRunRig
{
public:

    TEST_METHOD (CenteredHead_IsCentered_AndAlignmentIsGood)
    {
        AlignmentResult  result;



        RunAlignment (0, result);

        Assert::IsTrue (result.isUsable, L"usable");
        Assert::AreEqual (std::string ("Head is centered"), AlignmentTest::GetFindingText (result.findings[(size_t) AlignFindingKind::Centering]));
        Assert::IsTrue (AlignmentTest::GetWorstLevel (result) == AlignLevel::Green, L"every finding green");
    }
};
