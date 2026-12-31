#pragma once

#include "Pch.h"

#include "Devices/Floppy35/CycleClock.h"
#include "Devices/Floppy35/Iwm.h"
#include "Machines/Apple2/Common/Disk2Drive.h"
#include "Machines/Apple2/Common/Disk2IwmDriveBus.h"

class Disk2Clock;
class Disk2Lines;
class Disk2Recorder;
class Disk2Signals;
class IDiskPort;
class StateReader;
class StateWriter;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort
//
//  The //c's disk port, an Integrated Woz Machine in place of a Disk II
//  card: the switches go to an Iwm, whose two drives are the controller's
//  drives (Disk2IwmDriveBus). After each access the IWM's drive select, Q6
//  and Q7 go to the controller's lines, and the motor runs while either
//  drive is enabled.
//
//  With a chain on the disk port (IDiskPort), the port's IWM is in use in
//  place of the one here, and the controller's drives are the IWM's
//  5.25-inch drives through the port.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2IwmPort
{
public:
    Disk2IwmPort (Disk2Lines    & lines,
                  Disk2Drives   & drives,
                  Disk2Signals  & signals,
                  Disk2Recorder & recorder,
                  Disk2Clock    & clock);

    Disk2IwmPort (const Disk2IwmPort &)             = delete;
    Disk2IwmPort & operator= (const Disk2IwmPort &) = delete;

    Byte     Access    (int offset, bool isWrite, Byte value);
    bool     TryPeek   (int offset, Byte & value) const;
    void     Tick      (uint32_t cpuCycles);
    void     Reset     ();
    void     SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

    //  A chain on the disk port, which has the IWM from then on. The IWM
    //  here runs on the CPU's cycle count and clock rate; the port's has a
    //  separate clock.
    void  SetPort        (IDiskPort * port);
    void  SetCycleSource (const uint64_t * cycles, uint32_t clockHz) { m_builtInClock.SetSource (cycles, clockHz); }

    Iwm        & GetIwm         ()       { return *m_iwm; }
    const Iwm  & GetIwm         () const { return *m_iwm; }
    uint32_t     GetClockHz     () const;
    bool         IsFloppyDriven () const;
    bool         IsDriveWriting (int drive) const;

    void      SetDriveLag (bool isOn)  { m_buses[0].SetDriveLag (isOn); m_buses[1].SetDriveLag (isOn); }
    uint32_t  GetCellNs   (int drive) const { return m_buses[(size_t) drive].GetCellNs(); }

private:
    CycleClock  & GetIwmClock  ();
    void          SyncMotor    ();
    void          ReportSwitch (int offset);

    Disk2Lines                       & m_lines;
    Disk2Drives                      & m_drives;
    Disk2Signals                     & m_signals;
    Disk2Recorder                    & m_recorder;
    Disk2Clock                       & m_clock;
    Iwm                                m_builtInIwm;
    Iwm                              * m_iwm          = &m_builtInIwm;
    CycleClock                         m_builtInClock;
    IDiskPort                        * m_port         = nullptr;
    std::array<Disk2IwmDriveBus, 2>    m_buses;
};
