#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SasiPhase
//
//  The bus phase a SASI controller drives, as its C/D, I/O and MSG lines
//  indicate it.
//
////////////////////////////////////////////////////////////////////////////////

enum class SasiPhase : Byte
{
    Idle,
    Command,
    DataIn,
    DataOut,
    Status,
    Message,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ISasiController
//
//  A SASI controller as a host adapter of two latches sees it: selection by
//  an ID bit on the data lines, a reset line, the phase and REQ, and a byte
//  moved each way.
//
////////////////////////////////////////////////////////////////////////////////

class ISasiController
{
public:
    virtual ~ISasiController() = default;

    //  SEL asserted with `dataLines` on the bus. Ignored unless idle.
    virtual void       Select          (Byte dataLines) = 0;
    virtual void       ResetController () = 0;
    virtual SasiPhase  GetPhase        () const = 0;
    virtual bool       IsRequesting    () const = 0;

    //  A byte from the host, taken in the Command and DataOut phases.
    virtual void       WriteByte       (Byte value) = 0;

    //  The controller's byte in the DataIn, Status and Message phases, which
    //  the read acknowledges; 0 in any other phase.
    virtual Byte       ReadByte        () = 0;
};
