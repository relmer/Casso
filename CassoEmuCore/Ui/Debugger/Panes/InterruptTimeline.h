#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Debugger/IoEventLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptService, InterruptRequest
//
//  An interrupt from the CPU leaving the program to the RTI back to it, and a
//  device's request from its start to its end. Each cycle is in history's
//  count, as a row's event has it.
//
////////////////////////////////////////////////////////////////////////////////

struct InterruptService
{
    enum class Kind { Irq, Nmi, Brk };

    //  Something about it that can be a mistake in the program.
    enum Warning : Byte
    {
        kUnclaimed = 0x01,      // no device had a request when the CPU was interrupted
        kRepeated  = 0x02,      // the handler before it returned with its request on
        kMemory    = 0x04,      // auxiliary memory was mapped
    };

    size_t                   row         = 0;
    Kind                     kind        = Kind::Irq;
    uint64_t                 entered     = 0;       // the CPU begins to push the PC
    std::optional<uint64_t>  handler;               // the first instruction of the program's handler
    std::optional<uint64_t>  finished;              // the end of that handler's RTI, which can be to the ROM
    std::optional<uint64_t>  returned;              // the end of the RTI to the interrupted program
    std::optional<uint64_t>  abandoned;             // or when its return address was no longer on the stack
    Word                     pc          = 0;
    std::array<Byte, 3>      code        = {};
    Word                     vector      = 0;       // the CPU's, or 0 for unknown
    Word                     target      = 0;       // the handler's address, or 0 for unknown
    uint16_t                 memory      = 0;       // IoEventLog::kMap*
    uint16_t                 scanline    = 0;
    uint16_t                 cycleInLine = 0;
    Byte                     sp          = 0;
    std::optional<Byte>      handlerSp;             // the stack pointer at the ROM's jump to the handler
    uint16_t                 stackBytes  = 0;       // the most on the stack, or 0 for unknown
    Byte                     warnings    = 0;
    int                      depth       = 1;       // 1, or 1 more than the handler it interrupted
};

struct InterruptRequest
{
    size_t                   row      = 0;
    uint64_t                 cycle    = 0;
    IoEvent                  event;                 // the device's
    std::optional<uint64_t>  ended;
    std::optional<uint64_t>  since;                 // from the device's request before it
    std::optional<size_t>    service;               // the index of the service it was the first time
    std::optional<uint64_t>  missedAt;              // the first tick missed
    uint16_t                 missed   = 0;          // and how many, at its end
};





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimeline
//
//  The interrupt log's requests and services, from its rows in order. The log's
//  columns and its graph are both from this.
//
//  An IRQ is for every request that hasn't been serviced. An interrupt ends at the
//  RTI that has the stack where it was before the interrupt. The ROM of a //e or
//  a //c pushes an address in the ROM for the program's handler to return to, so
//  that handler ends at an RTI before that one.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptTimeline
{
public:
    using Rows      = std::vector<IoLogRow>;
    using DeviceKey = std::tuple<Byte, Byte, Byte>;     // the slot, the device and its number

    //  The interrupt sequence, and an RTI.
    static constexpr uint64_t  kEntryCycles  = 7;
    static constexpr uint64_t  kReturnCycles = 6;

    //  What a row adds: the first row of the interrupt it is part of, and any
    //  other rows whose interrupts it changed.
    struct Added
    {
        size_t               first = 0;
        std::vector<size_t>  others;
    };

    void   Clear    ();

    //  After a reset, a power cycle, or a stretch that can't be rebuilt.
    void   Break    ();

    Added  Add      (const Rows & rows, size_t index);

    const std::vector<InterruptService>  & GetServices () const { return m_services; }
    const std::vector<InterruptRequest>  & GetRequests () const { return m_requests; }

    //  The request or service that began with a row, or null.
    const InterruptService  * FindService (size_t row) const;
    const InterruptRequest  * FindRequest (size_t row) const;
    const InterruptService  * GetService  (const InterruptRequest & request) const { return request.service.has_value() ? &m_services[*request.service] : nullptr; }

    //  From the request to the handler's first instruction; from there to the end of
    //  the request; and to the end of the handler's RTI. None while it isn't known.
    std::optional<uint64_t>  GetLatency      (const InterruptRequest & request) const;
    std::optional<uint64_t>  GetAcknowledged (const InterruptRequest & request) const;

    static std::optional<uint64_t>  GetHandlerTime (const InterruptService & service);

    //  The cycles in the ROM after the handler's RTI.
    static uint64_t                 GetExitCycles  (const InterruptService & service);

    //  The cycles in [first, last) with interrupts disabled.
    uint64_t  GetDisabledCycles (uint64_t first, uint64_t last) const;

    //  The stretches with interrupts disabled, in order. The last one has no end
    //  while they are.
    struct Stretch
    {
        uint64_t                 first  = 0;
        std::optional<uint64_t>  last;
        uint64_t                 before = 0;       // the cycles of the stretches before it
    };

    const std::vector<Stretch>  & GetDisabled () const { return m_disabled; }

    //  "26 cycles, 25.5 microseconds", or "65,536 cycles, 64.1 ms".
    static std::wstring  FormatCycles (uint64_t cycles);

    static DeviceKey  GetKey (const IoEvent & event) { return { event.slot, event.chip, event.reg }; }

private:
    static constexpr uint64_t  kNmiJumpCycles = 3;          // the JMP at $03FB
    static constexpr uint64_t  kRepeatCycles  = 7;          // an IRQ within one instruction of an RTI
    static constexpr Byte      kPushedBytes   = 3;          // by the CPU, and off the stack after an RTI
    static constexpr Byte      kNone          = 0;

    void      AddRequest    (const IoEvent & event, size_t index);
    void      EndRequest    (const IoEvent & event, Added & added);
    void      AddService    (const IoEvent & event, size_t index, Added & added);
    void      AddHandler    (const IoEvent & event, Added & added);
    void      AddReturn     (const IoEvent & event, Added & added);
    void      AddRequestRow (size_t service, size_t row, Added & added) const;
    void      SetDisabled   (bool isDisabled, uint64_t cycle);
    void      LearnMask     (const Rows & rows, size_t index);
    Byte      GetWarnings   (const IoEvent & event) const;

    std::vector<InterruptService>            m_services;
    std::vector<InterruptRequest>            m_requests;
    std::unordered_map<size_t, size_t>       m_serviceRows;     // by the row it began with
    std::unordered_map<size_t, size_t>       m_requestRows;
    std::unordered_map<size_t, std::vector<size_t>>  m_requestsOf;   // each service's requests
    std::map<DeviceKey, size_t>              m_open;
    std::map<DeviceKey, uint64_t>            m_lastCycles;
    std::vector<size_t>                      m_active;          // the services that haven't returned
    std::optional<uint64_t>                  m_lastReturn;
    bool                                     m_isAnyEnded  = false;     // a request, since the last service began
    bool                                     m_isMaskKnown = false;
    std::vector<Stretch>                     m_disabled;
};
