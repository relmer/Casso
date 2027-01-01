#pragma once

#include "Pch.h"

#include "Apple3AnalogInputs.h"
#include "Apple3CharacterSet.h"
#include "Apple3DiskController.h"
#include "Apple3IoSpace.h"
#include "Apple3Keyboard.h"
#include "Apple3Mmu.h"
#include "Apple3PseudoDma.h"
#include "Apple3Slots.h"
#include "Apple3Sound.h"
#include "Apple3SystemVias.h"
#include "Apple3TimeBase.h"
#include "Apple3Video.h"
#include "Devices/Acia6551.h"
#include "Devices/Mm58167.h"
#include "IApple3AccessListener.h"

class Apple2EmulationImage;
class Apple3ProFileCard;
class IDiagnosticsProvider;
class IMachineState;
class InterruptController;
class MemoryBus;
class Prng;
class ProFileDrive;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3System
//
//  The Apple ///'s parts and their wiring: the memory map, the two VIAs, the
//  slots, the time base, the character set, the display, the keyboard, the
//  floppy controller, the A/D and joystick switches, the 6551 and the I/O
//  space that routes $C000-$CFFF to them.
//
//  After each instruction the CPU's cycles are charged to the time base,
//  in ticks, and the devices that count time are brought to it: the VIAs at
//  one count per 14 master clock periods, the 6551 at the same rate, the
//  floppy controller, the beam
//  line for vertical blanking, the keyboard's interrupt line, and the IRQ
//  line, which E VIA port A bit 7 reads back.
//
//  With syncs deferred, instructions that do not access a device only add time
//  until one of these is due: a VIA timer's interrupt, vertical blank, a stop
//  of the floppy motor, a new key, or a byte at the serial port. The devices
//  are brought to the current time before each access to them and before the
//  machine's state is saved, so the result is the same as with a sync after
//  each instruction.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3System : public IMachineState, public IApple3AccessListener
{
public:
    static constexpr uint32_t  kMasterPerViaCycle = 14;
    static constexpr Word      kRomStart          = 0xF000;
    static constexpr Word      kAciaAddress       = 0xC0F0;
    static constexpr uint32_t  kViaClockHz        = 1022727;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('A', '3', 'S', 'Y');
    static constexpr uint16_t  kStateVersion = 2;

    explicit Apple3System (MemoryBus & bus);
    ~Apple3System();

    HRESULT   Initialize         (InterruptController & interrupts, size_t ramBytes, const std::vector<Byte> & rom);

    //  Puts a ProFile interface card with `drive` in `slot`, 1 to 4. Fails
    //  with E_INVALIDARG for another slot.
    HRESULT              AttachProFileCard (int slot, std::unique_ptr<ProFileDrive> drive);
    Apple3ProFileCard  * GetProFileCard    (int slot);

    //  The instruction just run at `pc` took `cycles` CPU cycles. Returns
    //  their cost in ticks and brings the devices to the new time.
    uint32_t  OnInstruction      (uint32_t cycles, Word pc);

    //  Whether syncs may be deferred until one is due. Either call brings the
    //  devices to the current time. Off, the default, syncs after each
    //  instruction.
    void      SetSyncDeferred    (bool isDeferred);

    // IApple3AccessListener
    void      OnDeviceAccess     () override;

    void      PowerOn            (Prng & prng);
    void      Reset              ();

    //  Puts a machine that was just turned on in Apple II emulation, as a
    //  boot of the Apple II Emulation disk does: the image in the system bank and the
    //  character set, the registers as the disk's loader sets them, and the
    //  lockout. Returns the address the CPU starts at, the image's reset
    //  entry.
    Word      EnterApple2Emulation (const Apple2EmulationImage & image);

    //  Control with Reset is a system reset while environment bit 4 is set.
    bool      IsResetKeyEnabled  () const { return (m_mmu.GetEnvironment() & Apple3Mmu::kEnvResetEnable) != 0; }

    //  Reset alone. Returns whether it raises the NMI.
    bool      PressResetKey      ();

    void      GetStateParts      (std::vector<IMachineState *> & outParts);

    //  The devices that publish a debugger panel, in the order of the panel
    //  list: the memory map, the two VIAs, the display, the character set,
    //  the keyboard, the floppy drives, the sound, the clock, the built-in
    //  serial port, the joystick ports and the slots.
    void      GetDiagnosticsProviders (std::vector<const IDiagnosticsProvider *> & outProviders) const;

    //  The master clock count the VIAs and the 6551 were last run to. The
    //  parts are separate sections.
    HRESULT   SaveState          (StateWriter & writer) const override;
    HRESULT   LoadState          (StateReader & reader) override;

    Apple3Mmu             & GetMmu            () { return m_mmu; }
    Apple3SystemVias      & GetVias           () { return m_vias; }
    Apple3Slots           & GetSlots          () { return m_slots; }
    Apple3TimeBase        & GetTimeBase       () { return m_timeBase; }
    Apple3CharacterSet    & GetCharacterSet   () { return m_characterSet; }
    Apple3Video           & GetVideo          () { return m_video; }
    const Apple3Video     & GetVideo          () const { return m_video; }
    Apple3Keyboard        & GetKeyboard       () { return m_keyboard; }
    Apple3DiskController  & GetDiskController () { return m_disk; }
    Apple3AnalogInputs    & GetAnalogInputs   () { return m_analog; }
    Acia6551              & GetAcia           () { return m_acia; }
    Mm58167               & GetClock          () { return m_clock; }
    Apple3Sound           & GetSound          () { return m_sound; }
    Apple3IoSpace         & GetIoSpace        () { return m_io; }

private:
    void          SyncDevices     (bool isAciaActive);
    void          SyncTime        (bool isAciaActive);
    void          CatchUp         ();
    void          ApplyClocks     ();
    uint64_t      GetNextDueTicks () const;
    Apple3Access  GetFetchAccess  (Word pc) const;

    MemoryBus             & m_bus;
    Apple3Mmu               m_mmu;
    Apple3SystemVias        m_vias;
    Apple3Slots             m_slots;
    Apple3PseudoDma         m_pseudoDma;
    Apple3TimeBase          m_timeBase;
    Apple3CharacterSet      m_characterSet;
    Apple3Video             m_video;
    Apple3Keyboard          m_keyboard;
    Apple3DiskController    m_disk;
    Apple3AnalogInputs      m_analog;
    Acia6551                m_acia;
    Mm58167                 m_clock;
    Apple3Sound             m_sound;
    Apple3IoSpace           m_io;
    InterruptController   * m_interrupts      = nullptr;
    uint64_t                m_viaMasterClocks = 0;
    uint64_t                m_blankingEnds    = 0;       // that the E VIA has counted

    uint64_t                m_dueTicks        = 0;       // the tick count of the next sync, or 0 for one after each instruction
    bool                    m_isSyncDeferred  = false;
    bool                    m_isSyncPending   = false;   // instructions have run since the devices were synced
    bool                    m_isAccessed      = false;   // the instruction being run accessed a device

    std::array<std::unique_ptr<Apple3ProFileCard>, Apple3Slots::kSlotCount>  m_proFileCards;
};
