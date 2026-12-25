#include "Pch.h"

#include "FileTypes/ExecutionTrace.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTraceTests
//
//  Trace text as CpuTrace::DumpToFile writes it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExecutionTraceTests)
{
public:

    static HRESULT Read (ExecutionTrace & trace, const std::string & text)
    {
        std::istringstream  input { text };



        return trace.Read (input);
    }


    TEST_METHOD (Read_HasEachAddressWithItsOpcode)
    {
        ExecutionTrace  trace;
        HRESULT         hr    = Read (trace, "Casso CPU execution trace -- 2 instructions (oldest first)\n"
                                             "power-on seed: 0x0000000000000001  (replay with --seed 0x0000000000000001)\n"
                                             "interrupts: 0 IRQ, 0 NMI\n"
                                             "00000000  PC=$FA62  op=$D8 OPS=$20 $84 (CLD)  A=$00 X=$00 Y=$00 SP=$FD P=$34\n"
                                             "00000001  PC=$FA63  op=$20 OPS=$84 $FE (JSR)  A=$00 X=$00 Y=$00 SP=$FD P=$34\n");



        Assert::AreEqual (S_OK, hr);
        Assert::IsTrue   (trace.DidRun (0xFA62, 0xD8));
        Assert::IsTrue   (trace.DidRun (0xFA63, 0x20));
        Assert::IsFalse  (trace.DidRun (0xFA62, 0x20));
        Assert::IsTrue   (trace.DidRunAnyOpcode (0xFA62));
        Assert::IsFalse  (trace.DidRunAnyOpcode (0xFA64));
    }


    //  The interrupt handler's first instruction follows the second RTS, and
    //  is not where that RTS went.
    TEST_METHOD (GetDestinations_LeavesOutAnInterruptHandler)
    {
        ExecutionTrace  trace;
        HRESULT         hr    = Read (trace, "00000000  PC=$6006  op=$60 OPS=$EA $EA (RTS)  A=$00\n"
                                             "00000001  PC=$6010  op=$EA OPS=$EA $EA (NOP)  A=$00\n"
                                             "00000002  PC=$6006  op=$60 OPS=$EA $EA (RTS)  A=$00\n"
                                             "00000003  PC=$FA40  op=$48 OPS=$EA $EA (PHA)  A=$00  [IRQ]\n");



        Assert::AreEqual (S_OK, hr);
        Assert::IsTrue   (trace.GetDestinations (0x6006) == std::set<Word> { 0x6010 });
        Assert::IsTrue   (trace.GetDestinations (0x6010).empty(), L"A NOP is not a jump");
    }


    TEST_METHOD (Read_FailsOnTextWithNoInstructions)
    {
        ExecutionTrace  trace;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), Read (trace, "PC=$60\nPC=$600G  op=$60\nnot a trace\n"));
    }
};
