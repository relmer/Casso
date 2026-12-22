#include "Pch.h"

#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Config/HistorySettings.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/LiveCallRecord.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerClosedCostTests
//
//  The host cycles each emulated cycle of a //e costs while no debugger
//  exists, with history recording off and with it on as the shell starts it
//  at the default settings: the keyframes, the call record and the event
//  logs. The workloads:
//
//    boot       power-on to the Applesoft prompt
//    idle       the prompt's keyboard poll
//    writes     STA $1000,X / INX / BNE
//    lcflip     two language card bank switches and a JMP
//    romflip    the card between its ROM and its RAM
//    lcwrites   STA $D000,X / INX / BNE with the card write-enabled
//    calls      a JSR/RTS loop
//    auxflip    RAMWRT on and off, which remaps $0200-$BFFF each time
//
//  Each pass runs both configurations a slice at a time in turn, in the CPU
//  time of this thread. Keyframes are packed on another thread, and that
//  time is not in the figure. To compare builds, pin the test host to one
//  core with the command in MachineRunCostTests, and compare the medians
//  of several runs.
//
//  Times on a shared host vary too much for a bound, so the test checks only
//  that each workload ran. Release only, and not in an AddressSanitizer
//  build, where the checks would be the cost measured.
//
////////////////////////////////////////////////////////////////////////////////

#if defined (NDEBUG) && !defined (__SANITIZE_ADDRESS__)

namespace DebuggerClosedCostTests
{
    enum class Config { HistoryOff, HistoryOn };



    struct Workload
    {
        const char         * label  = nullptr;
        uint64_t             cycles = 0;
        bool                 isBoot = false;
        std::vector<Byte>    code;
    };



    static constexpr int       kConfigCount  = 2;
    static constexpr int       kPasses       = 7;
    static constexpr uint64_t  kFrameCycles  = 17030;
    static constexpr int       kSliceFrames  = 10;
    static constexpr uint64_t  kSettleCycles = 5'000'000ULL;
    static constexpr Word      kCodeStart    = 0x0300;



    ////////////////////////////////////////////////////////////////////////////
    //
    //  Rig
    //
    //  One machine at power-on and, with history on, the parts the shell
    //  starts with it, in the same order.
    //
    ////////////////////////////////////////////////////////////////////////////

    class Rig
    {
    public:
        TestMachine                      machine;
        std::unique_ptr<ReverseHost>     history;
        std::unique_ptr<LiveCallRecord>  calls;
        std::unique_ptr<DebugEventLogs>  logs;



        explicit Rig (Config config) :
            machine ("Apple2e", TestMachine::Slots::Empty)
        {
            HistorySettings  settings;
            HRESULT          hr = S_OK;



            machine.PowerCycle();

            if (config == Config::HistoryOn)
            {
                history = std::make_unique<ReverseHost> (machine);
                hr      = history->StartRecording (ReverseHost::MakeSettings (settings.budgetMb, static_cast<int> (KeyframeSettings::kDefaultFrames)));
                AssertSucceeded (hr, L"StartRecording");

                calls = std::make_unique<LiveCallRecord> (machine);
                calls->Start (history->GetController());
                Assert::IsTrue (calls->IsWhole(), L"the call record began at power-on");

                logs = std::make_unique<DebugEventLogs> (machine);
                logs->Start (&history->GetController());
            }
        }



        //  Whole frames, with the history host called ahead of each one.
        uint64_t RunFrames (uint64_t frames)
        {
            uint64_t  ran = 0;
            HRESULT   hr  = S_OK;



            for (uint64_t frame = 0; frame < frames; frame++)
            {
                if (history != nullptr)
                {
                    hr = history->OnFrame();
                    AssertSucceeded (hr, L"OnFrame");
                }

                ran += machine.GetRunner().RunCycles (kFrameCycles);
            }

            return ran;
        }



        void Prepare (const Workload & workload)
        {
            Cpu6502           * cpu       = machine.GetCpu()->GetCpu6502();
            Cpu6502Registers    registers;



            if (workload.isBoot)
            {
                return;
            }

            RunFrames (kSettleCycles / kFrameCycles);

            if (!workload.code.empty())
            {
                for (size_t i = 0; i < workload.code.size(); i++)
                {
                    machine.GetMemoryBus().WriteByte ((Word) (kCodeStart + i), workload.code[i]);
                }

                registers    = cpu->GetRegisters();
                registers.pc = kCodeStart;
                registers.sp = 0xFF;
                cpu->SetRegisters (registers);
            }
        }
    };



    static uint64_t GetThreadCycles()
    {
        ULONG64  cycles = 0;
        BOOL     isRead = FALSE;



        isRead = QueryThreadCycleTime (GetCurrentThread(), &cycles);
        Assert::IsTrue (isRead != FALSE, L"QueryThreadCycleTime failed on the test thread");

        return cycles;
    }



    static double GetMedian (std::vector<double> values)
    {
        std::sort (values.begin(), values.end());
        return values[values.size() / 2];
    }



    //  One pass: the host cycles per emulated cycle of each configuration.
    static std::array<double, kConfigCount> MeasurePass (const Workload & workload)
    {
        std::array<std::unique_ptr<Rig>, kConfigCount>  rigs;
        std::array<uint64_t, kConfigCount>              spent  = {};
        std::array<uint64_t, kConfigCount>              ran    = {};
        std::array<double, kConfigCount>                costs  = {};
        uint64_t                                        start  = 0;
        int                                             index  = 0;



        for (int config = 0; config < kConfigCount; config++)
        {
            rigs[config] = std::make_unique<Rig> ((Config) config);
            rigs[config]->Prepare (workload);
        }

        for (int turn = 0; ran[0] < workload.cycles; turn++)
        {
            for (int k = 0; k < kConfigCount; k++)
            {
                index         = (turn + k) % kConfigCount;
                start         = GetThreadCycles();
                ran[index]   += rigs[index]->RunFrames (kSliceFrames);
                spent[index] += GetThreadCycles() - start;
            }
        }

        for (int config = 0; config < kConfigCount; config++)
        {
            Assert::IsTrue (ran[config] >= workload.cycles, L"the workload ran");
            costs[config] = (double) spent[config] / (double) ran[config];
        }

        return costs;
    }



    TEST_CLASS (DebuggerClosedCostTests)
    {
    public:

        TEST_METHOD (LogsTheCostOfACycleWithTheDebuggerClosed)
        {
            const std::vector<Workload>  workloads =
            {
                { "boot",     5'000'000, true,  {} },
                { "idle",     5'000'000, false, {} },
                { "writes",   5'000'000, false, { 0xA2, 0x00, 0x9D, 0x00, 0x10, 0xE8, 0xD0, 0xFA, 0x4C, 0x02, 0x03 } },
                { "lcflip",   1'000'000, false, { 0xAD, 0x80, 0xC0, 0xAD, 0x88, 0xC0, 0x4C, 0x00, 0x03 } },
                { "romflip",  1'000'000, false, { 0xAD, 0x82, 0xC0, 0xAD, 0x80, 0xC0, 0x4C, 0x00, 0x03 } },
                { "lcwrites", 5'000'000, false, { 0xAD, 0x83, 0xC0, 0xAD, 0x83, 0xC0, 0xA2, 0x00, 0x9D, 0x00, 0xD0, 0xE8, 0xD0, 0xFA, 0x4C, 0x08, 0x03 } },
                { "calls",    5'000'000, false, { 0x20, 0x06, 0x03, 0x4C, 0x00, 0x03, 0x60 } },
                { "auxflip",  1'000'000, false, { 0x8D, 0x05, 0xC0, 0x8D, 0x04, 0xC0, 0x4C, 0x00, 0x03 } },
            };



            for (const Workload & workload : workloads)
            {
                std::array<std::vector<double>, kConfigCount>  costs;
                std::array<double, kConfigCount>               pass  = {};
                double                                         off   = 0.0;
                double                                         on    = 0.0;



                for (int i = 0; i < kPasses; i++)
                {
                    pass = MeasurePass (workload);

                    for (int config = 0; config < kConfigCount; config++)
                    {
                        costs[config].push_back (pass[config]);
                    }
                }

                off = GetMedian (costs[(int) Config::HistoryOff]);
                on  = GetMedian (costs[(int) Config::HistoryOn]);

                Logger::WriteMessage (std::format ("COST {:<9} history off {:8.2f}, on {:8.2f} host cycles per emulated cycle\n", workload.label, off, on).c_str());
            }
        }
    };
}

#endif
