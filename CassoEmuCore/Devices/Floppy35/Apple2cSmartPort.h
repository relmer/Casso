#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Floppy35/ICatchUpDevice.h"
#include "Devices/Floppy35/FloppyPhaseGate.h"
#include "Devices/Floppy35/IDiskDriveBus.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Devices/Floppy35/Iwm.h"
#include "Devices/Floppy35/SmartPortHost.h"
#include "Machines/Apple2/Common/IDiskPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSmartPort
//
//  A SmartPort chain on the //c's disk port. The //c's one IWM is here, and
//  the controller's 5.25-inch drives are attached to it. IWM drive 1 is the
//  built-in drive. IWM drive 2 is the SmartPort bus, or the 5.25-inch drive
//  when the chain has no UniDisk. With a 5.25-inch drive at the end of the
//  chain, the drives pass the port through to it unless the bus is enabled
//  or in reset, as the UniDisk 3.5 does. The bus gets the phases whichever
//  drive is connected, since they are on the connector, and the cells the
//  IWM writes to a 5.25-inch drive.
//
//  A MemoryDevice only so the machine can delete it with its other devices;
//  it isn't on the memory bus.
//
////////////////////////////////////////////////////////////////////////////////

class Apple2cSmartPort : public MemoryDevice, public IDiskPort, public IFloppy35EventSource, public IMachineState, public IReplayMediaSource, public ICatchUpDevice
{
public:
    static constexpr int  kDriveOne = 0;
    static constexpr int  kDriveTwo = 1;

    explicit Apple2cSmartPort (bool hasFloppyAfter);

    // MemoryDevice
    Byte  Read     (Word address) override { (void) address; return 0xFF; }
    void  Write    (Word address, Byte value) override { (void) address; (void) value; }
    Word  GetStart () const override { return 0; }
    Word  GetEnd   () const override { return 0; }
    void  Reset    () override { m_port.Reset(); }

    // IDiskPort
    Iwm         & GetIwm         () override { return m_port.GetIwm(); }
    CycleClock  & GetClock       () override { return m_port.GetClock(); }
    Byte          Access         (int offset, bool isWrite, Byte value) override { return m_port.Access (offset, isWrite, value); }
    void          AttachFloppies (IDiskDriveBus & driveOne, IDiskDriveBus & driveTwo) override;
    bool          IsFloppyDriven () override;

    // IFloppy35EventSource
    void  SetFloppy35EventSink (IFloppy35EventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override { m_port.SetFloppy35EventSink (sink, slot); }

    SmartPortHost  & GetPort () { return m_port; }

    void  CatchUp (CatchUpKind kind) override { m_port.CatchUp (kind); }

    //  IMachineState: the SmartPort chain on the disk port, its drives'
    //  CPUs, RAM and disks included, the phases, what each IWM drive is
    //  connected to, and the drive enables. The 5.25-inch drives are the
    //  controller's.
    HRESULT  SaveState      (StateWriter & writer) const override;
    HRESULT  LoadState      (StateReader & reader) override;
    void     GetReplayMedia (std::vector<IReplayMedia *> & outDrives) override;

    static constexpr uint32_t  kStateTag           = IMachineState::MakeTag ('C', '2', 'S', 'P');
    static constexpr uint16_t  kStateVersion       = 3;
    static constexpr uint16_t  kOldestStateVersion = 3;   // versions 1 and 2 were never released

private:
    //  One of the IWM's two drives, connected to a 5.25-inch drive or the
    //  bus.
    class PortDrive : public IDiskDriveBus
    {
    public:
        PortDrive (Apple2cSmartPort & smartPort, int drive) : m_smartPort (smartPort), m_drive (drive) {}

        void      SetPhases     (bool ph0, bool ph1, bool ph2, bool ph3) override;
        bool      GetSense      () const override;
        Byte      ReadCell      (uint64_t cellEndNs) override;
        void      WriteCell     (Byte bit, uint64_t cellEndNs) override;
        void      Advance       (uint64_t elapsedNs) override;
        uint32_t  GetCellNs     () const override;
        uint64_t  GetQuietUntil () const override;
        void      SetEnabled    (bool isEnabled) override;

        //  The device the phases were last set on, as an ID in the state
        //  section: none, the bus or the 5.25-inch drive.
        Byte     GetDrivenId () const;
        HRESULT  SetDrivenId (Byte id);

    private:
        IDiskDriveBus  & Sync ();

        static constexpr Byte  kDrivenNone   = 0;
        static constexpr Byte  kDrivenBus    = 1;
        static constexpr Byte  kDrivenFloppy = 2;

        Apple2cSmartPort  & m_smartPort;
        int                 m_drive  = 0;
        IDiskDriveBus     * m_driven = nullptr;
    };

    IDiskDriveBus  & GetDriven   (int drive);
    bool             IsFloppy    (int drive, const IDiskDriveBus & driven) const { return &driven == m_floppies[(size_t) drive]; }
    void             SyncEnables ();

    SmartPortHost                                m_port;
    std::array<PortDrive, Iwm::kDrives>          m_drives         { PortDrive { *this, 0 }, PortDrive { *this, 1 } };
    std::array<IDiskDriveBus *, Iwm::kDrives>    m_floppies       = {};
    std::array<FloppyPhaseGate, Iwm::kDrives>    m_gates          = {};
    FloppyPhaseGate::Phases                      m_phases         = {};
    std::array<bool, Iwm::kDrives>               m_iwmEnabled     = {};
    bool                                         m_hasFloppyAfter = false;
};
