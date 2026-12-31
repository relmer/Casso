#pragma once

#include "Pch.h"

#include "Devices/Floppy35/CycleClock.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Devices/Floppy35/Iwm.h"
#include "Devices/Floppy35/SmartPortBus.h"
#include "Devices/Floppy35/UniDisk35Drive.h"

class StateReader;
class StateWriter;





////////////////////////////////////////////////////////////////////////////////
//
//  SmartPortHost
//
//  The Apple's side of a SmartPort connector: an IWM whose drive 1 and drive
//  2 are the bus, since the phases are on the connector whichever drive is
//  selected, and the drives on the chain, which this class deletes. Before
//  each access to the IWM the drives run up to the Apple's time: while the
//  Apple writes, its IWM's cells go out first; while it reads, the drives'
//  cells come in first.
//
////////////////////////////////////////////////////////////////////////////////

class SmartPortHost : public IFloppy35EventSource
{
public:
    SmartPortHost();

    //  An access to switch `offset` (0-15) of the IWM; returns the byte a
    //  read returns.
    Byte  Access (int offset, bool isWrite, Byte value);

    //  Runs the drives up to the Apple's time.
    void  CatchUp (CatchUpKind kind = CatchUpKind::Access);

    //  The Apple's power-on resets the IWM. The drives are separate devices
    //  on the bus and continue to run, so the time continues from where it
    //  was.
    void  Reset ();

    //  The Apple's cycle count at each access, its cycle count as a saved
    //  state has it, which the saved stamps are measured from, and its clock
    //  rate.
    void  SetHostClock (const uint64_t * cycles, const uint64_t * stateCycles, uint32_t clockHz) { m_clock.SetSource (cycles, clockHz, stateCycles); }

    //  A drive added to the end of the chain.
    void  AddDrive (std::unique_ptr<UniDisk35Drive> drive);

    // IFloppy35EventSource
    void  SetFloppy35EventSink (IFloppy35EventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override;

    size_t                GetDriveCount () const { return m_drives.size(); }
    UniDisk35Drive      & GetDrive      (size_t index) { return *m_drives[index]; }
    SmartPortBus        & GetBus        () { return m_bus; }
    const SmartPortBus  & GetBus        () const { return m_bus; }
    Iwm                 & GetIwm        () { return m_iwm; }
    const Iwm           & GetIwm        () const { return m_iwm; }
    CycleClock          & GetClock      () { return m_clock; }

    //  The chain's clock against the Apple's, the IWM, the bus and each
    //  drive on the chain, written into and read from the owner's state
    //  section. A state saved with another number of drives doesn't load.
    //  The IWM's and the drives' stamps are saved as distances from the
    //  clock's last time, so a chain caught up while idle saves the same
    //  bytes each frame.
    HRESULT  SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

private:
    Iwm                                           m_iwm;
    SmartPortBus                                  m_bus;
    std::vector<std::unique_ptr<UniDisk35Drive>>  m_drives;
    CycleClock                                    m_clock;
};
