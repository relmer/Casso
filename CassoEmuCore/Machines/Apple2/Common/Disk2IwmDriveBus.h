#pragma once

#include "Pch.h"

#include "Devices/Floppy35/IDiskDriveBus.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"

class Disk2Drive;
class Disk2IwmPort;
class Disk2Lines;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus
//
//  A Disk II drive on the //c's IWM: its phase lines step the drive's head
//  through the controller's lines, its cells are the drive's engine, and its
//  enable runs the engine.
//
//  A cell is four CPU cycles on the IWM's clock, which isn't a whole number
//  of nanoseconds: each cell is the quotient, and one nanosecond longer each
//  time the remainders add up to the clock rate, so a cell doesn't end later
//  than its CPU cycle.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2IwmDriveBus : public IDiskDriveBus
{
public:
    //  The drive lag: a read cell is 8 ns longer, about 0.2%, to match a
    //  Disk II engine's read lag.
    static constexpr uint32_t  kLagNs = 8;

    Disk2IwmDriveBus (Disk2Lines & lines, Disk2Drive & drive, const Disk2IwmPort & port, int index);

    void      SetPhases  (bool ph0, bool ph1, bool ph2, bool ph3) override;
    bool      GetSense   () const override;
    Byte      ReadCell   (uint64_t cellEndNs) override;
    void      WriteCell  (Byte bit, uint64_t cellEndNs) override;
    void      Advance    (uint64_t elapsedNs) override { (void) elapsedNs; }
    uint32_t  GetCellNs  () const override;
    void      SetEnabled (bool isEnabled) override;

    bool      IsEnabled   () const { return m_isEnabled; }
    uint64_t  GetCarry    () const { return m_carry; }
    void      SetDriveLag (bool isOn) { m_isDriveLagOn = isOn; }

    //  The enable and the sum of the remainders, as a saved state has them.
    void      Restore     (bool isEnabled, uint64_t carry) { m_isEnabled = isEnabled; m_carry = carry; }

private:
    void  EndCell ();

    Disk2Lines          & m_lines;
    Disk2Drive          & m_drive;
    const Disk2IwmPort  & m_port;
    int                   m_index        = 0;
    uint64_t              m_carry        = 0;
    bool                  m_isEnabled    = false;
    bool                  m_isDriveLagOn = true;
};
