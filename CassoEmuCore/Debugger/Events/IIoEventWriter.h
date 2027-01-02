#pragma once

#include "Pch.h"

#include "Debugger/IoEventLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IIoEventWriter
//
//  Where a decoder puts its events. An event is filled in where it is stored,
//  not built in a local and copied: an event's fields are smaller than the
//  loads that copy it, so a copy right after the fields are set stalls the
//  processor, on accesses a program can make every few cycles.
//
////////////////////////////////////////////////////////////////////////////////

class IIoEventWriter
{
public:
    virtual            ~IIoEventWriter() = default;

    //  Adds an event with every field at its default, and returns it to be
    //  filled in, or nullptr when no log takes the kind. It is valid until
    //  the next call.
    virtual IoEvent *   AddEvent (IoEventKind kind, uint64_t cycle) = 0;
};
