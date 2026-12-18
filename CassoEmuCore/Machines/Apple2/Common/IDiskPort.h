#pragma once

#include "Pch.h"

class CycleClock;
class IDiskDriveBus;
class Iwm;





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskPort
//
//  The //c's or //c Plus's disk port with a chain on it. The port has the
//  machine's only IWM. Each of the IWM's two drives is connected at any
//  moment to a 5.25-inch drive, the SmartPort bus, or a 3.5-inch drive, and
//  the 5.25-inch drives are the controller's. IsFloppyDriven returns whether
//  the selected drive is connected to a 5.25-inch drive.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskPort
{
public:
    virtual ~IDiskPort() = default;

    virtual Iwm         & GetIwm         () = 0;
    virtual CycleClock  & GetClock       () = 0;
    virtual Byte          Access         (int offset, bool isWrite, Byte value) = 0;
    virtual void          AttachFloppies (IDiskDriveBus & driveOne, IDiskDriveBus & driveTwo) = 0;
    virtual bool          IsFloppyDriven () = 0;
};
