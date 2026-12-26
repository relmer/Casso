#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/GuestSession.h"
#include "CassoLink/CassoLinkSearch.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Session/CassoLinkSessionTypes.h"
#include "ProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SessionDeadlineTests
//
//  The PC's deadlines against the time the Apple's code takes, measured in
//  the machine's cycles on an emulated //c: the time between resyncs
//  against the idle program's Ready after one, the search's reply time against
//  the shim's answer to Hello, and the connect timeout against the link
//  disk's boot. Each failure has both numbers. The bootstrap's pace, the
//  prompt probe's wait and the loader's wait are checked by the tests that
//  type the bootstrap at those values.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SessionDeadlineTests)
{
public:

    static constexpr double    kCyclesPerMs = CassoLinkHost::kCpuCyclesPerMs;
    static constexpr uint64_t  kStepCycles  = 1'000;
    static constexpr Byte      kFastControl = 0x10;     // 115,200 baud

    static uint64_t  ToCycles (DWORD ms)
    {
        return (uint64_t) ((double) ms * kCyclesPerMs);
    }

    //  The machine run until a byte arrives from it, and the cycles that took;
    //  `limit` when none arrives within it.
    static uint64_t  CyclesToNextByte (TestMachine & machine, InProcessByteStream & pcEnd, uint64_t limit)
    {
        Byte      got[256] = {};
        size_t    read     = 0;
        uint64_t  spent    = 0;



        while (pcEnd.GetReadableCount() == 0 && spent < limit)
        {
            machine.GetRunner().RunCycles (kStepCycles);
            spent += kStepCycles;
        }

        AssertSucceeded (pcEnd.Read (got, sizeof (got), 0, read));
        return spent;
    }

    static std::wstring  Measured (const wchar_t * what, uint64_t cycles, uint64_t limit)
    {
        return std::format (L"{}: {} cycles ({:.0f} ms), the limit {} cycles ({:.0f} ms)", what, cycles, cycles / kCyclesPerMs, limit, limit / kCyclesPerMs);
    }



    //  An idle link is checked with a resync, and the next one is kResyncMs
    //  later: the idle program's Ready arrives well before it.
    TEST_METHOD (TheIdleProgramsReadyAfterAResync_IsWithinHalfTheTimeToTheNext)
    {
        const Byte  resync = CassoLinkCodec::kStreamResync;
        ProgramRig  rig ({});
        uint64_t    limit  = ToCycles (CassoLinkHost::kResyncMs);
        uint64_t    taken  = 0;



        AssertSucceeded (rig.host->SetSpeed (kFastControl));

        rig.machine.GetRunner().RunCycles (limit);
        CyclesToNextByte (rig.machine, *rig.pcEnd, limit);

        AssertSucceeded (rig.pcEnd->Write (&resync, 1));
        taken = CyclesToNextByte (rig.machine, *rig.pcEnd, limit);

        Assert::IsTrue (taken < limit / 2, Measured (L"the program's Ready after a resync, under half the limit", taken, limit).c_str());
    }



    //  A port search sends Hello and waits kReplyTimeoutMs for a Ready.
    TEST_METHOD (TheShimsAnswerToHello_IsWithinTheSearchsReplyTime)
    {
        ProgramRig  rig ({});
        uint64_t    limit = ToCycles (CassoLinkSearch::kReplyTimeoutMs);
        uint64_t    taken = 0;



        rig.machine.GetRunner().RunCycles (limit);
        CyclesToNextByte (rig.machine, *rig.pcEnd, limit);

        AssertSucceeded (rig.host->PromptReady());
        taken = CyclesToNextByte (rig.machine, *rig.pcEnd, limit);

        Assert::IsTrue (taken < limit / 2, Measured (L"the shim's Ready after Hello, under half the limit", taken, limit).c_str());
    }



    //  A link waits kConnectTimeoutMs for the Apple's Ready: the link disk,
    //  booted, sends it well within that.
    TEST_METHOD (TheLinkDisksFirstReady_IsWithinTheConnectTimeout)
    {
        TestMachine                           machine { "Apple2c" };
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::vector<Byte>                     boot;
        uint64_t                              limit = ToCycles (CassoLinkSessionTypes::kConnectTimeoutMs);
        uint64_t                              taken = 0;



        AssertSucceeded (LinkProgram::BuildBootDisk (CassoLinkSettings::kDefaultBaud, boot));

        InProcessByteStream::CreateVirtualPair (machineEnd, pcEnd);
        AssertSucceeded (machine.GetConnectors().AttachSerialStream (2, machineEnd));
        GuestSession::Mount (machine, boot);

        taken = CyclesToNextByte (machine, *pcEnd, limit);

        Assert::IsTrue (taken < limit / 2, Measured (L"the link disk's first Ready from boot, under half the limit", taken, limit).c_str());
    }
};
