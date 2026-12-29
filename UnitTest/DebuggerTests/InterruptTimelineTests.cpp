#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptLanes.h"
#include "Ui/Debugger/Panes/InterruptTimeline.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimelineTests
//
//  An interrupt's parts and its lanes, from the log's entries.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InterruptTimelineTests)
{
    using Rows = std::vector<IoLogRow>;

    static constexpr Byte  kTimer  = (Byte) IrqDevice::Mockingboard;
    static constexpr Byte  kVbl    = (Byte) IrqDevice::MouseVbl;
    static constexpr Word  kVector = 0x6000;


    static IoLogRow  Row (uint64_t position, const IoEvent & event, DebugLogRowKind kind = DebugLogRowKind::Event)
    {
        return { .kind = kind, .position = position, .cycle = event.cycle, .event = event };
    }


    //  The entries in order, each at the next position.
    static Rows  MakeRows (std::initializer_list<IoEvent> events)
    {
        Rows  rows;



        for (const IoEvent & event : events)
        {
            rows.push_back (Row (rows.size() + 1, event));
        }

        return rows;
    }


    static InterruptTimeline  Build (const Rows & rows)
    {
        InterruptTimeline  timeline;



        for (size_t i = 0; i < rows.size(); i++)
        {
            if (rows[i].kind == DebugLogRowKind::Event)
            {
                (void) timeline.Add (rows, i);
            }
            else
            {
                timeline.Break();
            }
        }

        return timeline;
    }


    static IoEvent  Request (uint64_t cycle, Byte device = kTimer) { return { .cycle = cycle, .kind = IoEventKind::InterruptOn,  .chip = device }; }
    static IoEvent  End     (uint64_t cycle, Byte device = kTimer) { return { .cycle = cycle, .kind = IoEventKind::InterruptOff, .chip = device }; }
    static IoEvent  Mask    (uint64_t cycle, bool isDisabled)      { return { .cycle = cycle, .kind = IoEventKind::InterruptMask, .control = (Byte) (isDisabled ? 0 : 1), .lines = (Byte) (isDisabled ? 1 : 0) }; }
    static IoEvent  Return  (uint64_t cycle, Byte sp, uint16_t stack = 0) { return { .cycle = cycle, .kind = IoEventKind::InterruptReturn, .reg = sp, .control = 1, .length = stack }; }


    static IoEvent  Irq (uint64_t cycle, Byte sp, Byte count = 1)
    {
        return { .cycle = cycle, .kind = IoEventKind::InterruptTaken, .turnedOn = kVector, .chip = count, .reg = sp, .lines = 1 };
    }


    static const CommLane &  GetLane (const std::vector<CommLane> & lanes, const wchar_t * name)
    {
        std::vector<CommLane>::const_iterator  found = std::ranges::find (lanes, name, &CommLane::name);



        Assert::IsTrue (found != lanes.end(), name);
        return *found;
    }


    static std::vector<CommLane>  MakeLanes (const Rows & rows, uint64_t first, uint64_t last)
    {
        std::vector<CommLane>  lanes;



        InterruptLanes::Build (rows, Build (rows), UINT64_MAX, first, last, lanes);
        return lanes;
    }


    static std::wstring  GetNoteAt (const CommLane & lane, uint64_t cycle)
    {
        const CommSegment  * segment = CommGraph::FindSegment (lane, cycle);



        return (segment != nullptr) ? segment->note : lane.restNote;
    }


public:

    TEST_METHOD (AnInterruptsPartsAreMeasuredFromTheHandlersFirstInstruction)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), End (1050), Return (1094, 0xF0, 9) }));
        InterruptRequest   request  = timeline.GetRequests()[0];



        Assert::AreEqual ((uint64_t) 12, *timeline.GetLatency (request));
        Assert::AreEqual ((uint64_t) 38, *timeline.GetAcknowledged (request));
        Assert::AreEqual ((uint64_t) 88, *InterruptTimeline::GetHandlerTime (*timeline.GetService (request)));
    }


    TEST_METHOD (TheRomsPartEndsAtItsJumpToTheHandler)
    {
        IoEvent  irq  = Irq (1005, 0xF0);
        IoEvent  jump = { .cycle = 1060, .kind = IoEventKind::InterruptHandler, .address = 0x0300, .length = 5 };



        irq.turnedOn  = 0xFA40;
        irq.turnedOff = 0x0300;

        InterruptTimeline  waiting = Build (MakeRows ({ Request (1000), irq }));
        InterruptTimeline  jumped  = Build (MakeRows ({ Request (1000), irq, jump }));

        Assert::IsFalse  (waiting.GetLatency (waiting.GetRequests()[0]).has_value(), L"the ROM hasn't jumped to the handler");
        Assert::AreEqual ((uint64_t) 65, *jumped.GetLatency (jumped.GetRequests()[0]));
    }


    TEST_METHOD (AnRtiInsideAHandlerDoesNotEndIt)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), Return (1050, 0xED), Return (1100, 0xF0) }));



        Assert::AreEqual ((uint64_t) 1106, *timeline.GetServices()[0].returned);
    }


    TEST_METHOD (ANestedHandlerIsOneLevelDeeper)
    {
        IoEvent            nmi      = Irq (1040, 0xE8);
        InterruptTimeline  timeline;



        nmi.value = 1;
        timeline  = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), nmi, Return (1060, 0xE8), Return (1100, 0xF0) }));

        Assert::AreEqual (2, timeline.GetServices()[1].depth);
        Assert::AreEqual ((uint64_t) 1066, *timeline.GetServices()[1].returned);
        Assert::AreEqual ((uint64_t) 1106, *timeline.GetServices()[0].returned);
    }


    TEST_METHOD (AHandlerWhoseReturnAddressIsGoneEndsAtTheNextInterrupt)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xE0), End (1010), Request (2000), Irq (2005, 0xF0) }));



        Assert::IsFalse  (timeline.GetServices()[0].returned.has_value());
        Assert::AreEqual ((uint64_t) 2005, *timeline.GetServices()[0].abandoned);
        Assert::AreEqual (1, timeline.GetServices()[1].depth);
    }


    TEST_METHOD (OneIrqIsForEveryRequestThatIsOn)
    {
        Rows                      rows     = MakeRows ({ Request (1000), Request (1002, kVbl), Irq (1005, 0xF0) });
        InterruptTimeline         timeline;
        InterruptTimeline::Added  added;



        (void) timeline.Add (rows, 0);
        (void) timeline.Add (rows, 1);
        added = timeline.Add (rows, 2);

        Assert::AreEqual ((size_t) 0, added.first);
        Assert::IsTrue   (added.others == std::vector<size_t> { 1 }, L"the other request's row changed too");
        Assert::AreEqual ((uint64_t) 10, *timeline.GetLatency (timeline.GetRequests()[1]));
    }


    TEST_METHOD (TheCyclesWithInterruptsDisabledAreCounted)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Mask (1000, true), Mask (1300, false), Mask (2000, true) }));



        Assert::AreEqual ((uint64_t) 300, timeline.GetDisabledCycles (900, 1900));
        Assert::AreEqual ((uint64_t) 100, timeline.GetDisabledCycles (1100, 1200));
        Assert::AreEqual ((uint64_t) 200, timeline.GetDisabledCycles (1200, 2100));
    }


    TEST_METHOD (TheFirstEntryAfterAResetHasTheMaskSinceTheReset)
    {
        Rows               rows     = { Row (1, { .cycle = 500 }, DebugLogRowKind::Reset), Row (2, Request (800)), Row (3, Mask (1000, false)) };
        InterruptTimeline  timeline = Build (rows);



        Assert::AreEqual ((size_t) 1, timeline.GetDisabled().size());
        Assert::AreEqual ((uint64_t) 500,  timeline.GetDisabled()[0].first);
        Assert::AreEqual ((uint64_t) 1000, *timeline.GetDisabled()[0].last);
    }


    TEST_METHOD (AnIrqThatWaitsForCliHasItsOwnColorInTheMaskLane)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Mask (1000, true), Request (1100), Mask (1300, false), Irq (1302, 0xF0) }), 900, 1400);
        const CommLane       & mask  = GetLane (lanes, L"Interrupts disabled");



        Assert::AreEqual (std::wstring (L"no"),                           GetNoteAt (mask, 950));
        Assert::AreEqual (std::wstring (L"yes"),                          GetNoteAt (mask, 1050));
        Assert::AreEqual (std::wstring (L"yes, and an IRQ is waiting"),   GetNoteAt (mask, 1200));
        Assert::AreEqual (0u,                                             CommGraph::FindSegment (mask, 1050)->argb);
        Assert::AreNotEqual (0u,                                          CommGraph::FindSegment (mask, 1200)->argb);
    }


    TEST_METHOD (TheHandlerLaneIsAsHighAsTheHandlersAreDeep)
    {
        IoEvent                nmi = Irq (1040, 0xE8);
        std::vector<CommLane>  lanes;



        nmi.value = 1;
        lanes     = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), nmi, Return (1060, 0xE8), Return (1100, 0xF0) }), 1000, 1200);

        const CommLane  & handler = GetLane (lanes, L"In handler");

        Assert::AreEqual (2, handler.maxLevel);
        Assert::AreEqual (1, CommGraph::FindSegment (handler, 1020)->level);
        Assert::AreEqual (2, CommGraph::FindSegment (handler, 1050)->level);
        Assert::AreEqual (1, CommGraph::FindSegment (handler, 1080)->level, L"the IRQ's handler goes on after the NMI's");
        Assert::IsNull   (CommGraph::FindSegment (handler, 1150));
        Assert::AreEqual (std::wstring (L"In handler 50.5%"), handler.label);
    }


    TEST_METHOD (JitterIsTheChangeInLatency)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), End (1020), Return (1030, 0xF0),
                                                              Request (2000), Irq (2025, 0xF0), End (2040), Return (2050, 0xF0),
                                                              Request (3000), Irq (3005, 0xF0), End (3020), Return (3030, 0xF0) }), 900, 3400);
        const CommLane       & jitter = GetLane (lanes, L"Jitter");



        Assert::AreEqual (std::wstring (L"20 cycles late"),  GetNoteAt (jitter, 2035));
        Assert::AreEqual (std::wstring (L"20 cycles early"), GetNoteAt (jitter, 3015));
        Assert::AreEqual ((size_t) 2, jitter.segments.size(), L"none for the first");
    }


    TEST_METHOD (TheWarningsLaneHasWhatCanBeAMistake)
    {
        IoEvent                unclaimed = Irq (3000, 0xF0, 0);
        IoEvent                memory    = Irq (4000, 0xF0);
        IoEvent                missed    = { .cycle = 5000, .kind = IoEventKind::InterruptMissed, .chip = kTimer };
        IoEvent                end       = End (5100);
        std::vector<CommLane>  lanes;



        memory.length = IoEventLog::kMapAltZp;
        end.length    = 3;

        lanes = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), Return (1100, 0xF0), Irq (1106, 0xF0), End (1150), Return (1200, 0xF0),
                                       unclaimed, Return (3050, 0xF0), memory, Return (4050, 0xF0), Request (4500), missed, end }), 1000, 6000);

        const CommLane  & warnings = GetLane (lanes, L"Warnings");

        Assert::AreEqual ((size_t) 4, warnings.segments.size());
        Assert::IsTrue   (GetNoteAt (warnings, 1106).contains (L"right after an RTI"));
        Assert::IsTrue   (GetNoteAt (warnings, 3000).contains (L"after its request ended"));
        Assert::IsTrue   (GetNoteAt (warnings, 4000).contains (L"(ALTZP)"));
        Assert::AreEqual (std::wstring (L"3 missed timer ticks"), GetNoteAt (warnings, 5000));
    }


    //  The two devices have a request at once, and each handler ends one.
    TEST_METHOD (TwoDevicesOneAfterTheOtherAreNoWarning)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Request (1000), Request (1001, kVbl), Irq (1005, 0xF0), End (1050), Return (1100, 0xF0),
                                                              Irq (1106, 0xF0), End (1150, kVbl), Return (1200, 0xF0) }), 1000, 2000);



        Assert::IsTrue (GetLane (lanes, L"Warnings").segments.empty());
    }


    TEST_METHOD (ABrkAndAResetAreMarkedOnceTheLogHasOne)
    {
        Rows  rows = MakeRows ({ Request (1000) });



        Assert::IsFalse (std::ranges::contains (MakeLanes (rows, 900, 2000), std::wstring (L"BRK and reset"), &CommLane::name));

        rows.push_back (Row (2, { .cycle = 1500, .kind = IoEventKind::InterruptBreak, .address = 0x0812, .turnedOn = kVector, .reg = 0xF0, .lines = 1 }));
        rows.push_back (Row (3, { .cycle = 1800 }, DebugLogRowKind::Reset));

        Assert::AreEqual (std::wstring (L"BRK at $0812"), GetNoteAt (GetLane (MakeLanes (rows, 900, 2000), L"BRK and reset"), 1500));
        Assert::AreEqual (std::wstring (L"reset"),        GetNoteAt (GetLane (MakeLanes (rows, 900, 2000), L"BRK and reset"), 1800));
    }
};
