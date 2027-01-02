#include "Pch.h"

#include "HResultAssert.h"
#include "EmuTests/InlineWorkQueue.h"
#include "EmuTests/ReverseSessionRig.h"
#include "EmuTests/TestMachine.h"
#include "Debugger/Reverse/ReverseController.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kSeekFrames     = 12;
static constexpr uint64_t  s_kSeekBackFrames = 5;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeQueueSeekTests
//
//  A seek on a machine whose newest keyframes are not packed yet.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyframeQueueSeekTests)
{
public:

    TEST_METHOD (ASeekWaitsForTheKeyframesInFlight)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        InlineWorkQueue    queue;
        ReverseResult      result;
        uint64_t           target     = 0;
        uint64_t           expected   = 0;
        HRESULT            hr         = S_OK;



        ReverseSessionRig::Prepare (machine);

        controller.GetCapturer().SetWorkQueue (&queue);

        hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles * (s_kSeekFrames - s_kSeekBackFrames));

        target   = machine.GetRunner().GetPosition();
        expected = ReverseSessionRig::Checksum (machine);

        machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles * s_kSeekBackFrames);

        Assert::IsTrue (queue.GetPendingCount() > 0, L"keyframes are still in flight");

        hr = controller.GetSeeker().SeekToPosition (target, result);
        AssertSucceeded (hr, L"SeekToPosition");

        Assert::AreEqual<size_t> (0, queue.GetPendingCount(), L"the seek ran them first");
        Assert::AreEqual<size_t> (0, controller.GetKeyframes().GetArena().GetUnplacedCount());
        Assert::AreEqual<uint64_t> (target, result.position);
        Assert::AreEqual<uint64_t> (expected, ReverseSessionRig::Checksum (machine), L"the machine is as it was there");
    }
};
