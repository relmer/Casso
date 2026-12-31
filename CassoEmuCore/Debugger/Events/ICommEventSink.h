#pragma once

#include "Pch.h"

#include "Debugger/IoEventLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ICommEventSink
//
//  Where a device reports what the debugger's logs list for it, on the
//  thread that runs the machine: a serial port's bytes, modem lines and
//  settings, a network card's commands, states and data, an interrupt
//  request, a byte printed, the mouse's movement, the tape's level, and the
//  time a clock returns. An event with a socket's data or a clock's time has
//  it in the bytes. The receiver stamps each event with the machine's position
//  and cycle. An interrupt request with a cycle in it already is at that cycle.
//
////////////////////////////////////////////////////////////////////////////////

class ICommEventSink
{
public:
    virtual       ~ICommEventSink() = default;

    virtual void  OnCommEvent (const IoEvent & event, std::span<const Byte> bytes) = 0;
};
