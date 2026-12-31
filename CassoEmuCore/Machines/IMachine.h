#pragma once

#include "Pch.h"

struct RamRegion;
struct InternalDevice;
struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  IMachine
//
//  What a machine IS, as opposed to how its owner set it up.
//
//  Nobody chose the //e's keyboard or the ][+'s soft switches; those are the
//  machine. They are answered here, in code, because a value nobody may change
//  has no business in a file anyone may edit.
//
//  What an owner COULD change on the physical machine stays in the machine's
//  JSON: what is in each slot, what is on each port, which ROM to load. The
//  test is whether it could have been done with a screwdriver.
//
//  The Apple II line implements this as a chain rooted in the order the
//  machines were built -- the ][ is the base, and every later model is a ][
//  with things added or replaced. A Commodore or Atari family would implement
//  it separately, which is the whole reason this interface exists above the
//  Apple ][ rather than the ][ being the only root.
//
////////////////////////////////////////////////////////////////////////////////

class IMachine
{
public:
    virtual ~IMachine () = default;

    //  The model's directory name under Resources/Machines, e.g. "Apple2e".
    virtual std::string  GetId () const = 0;

    virtual std::string  GetCpu             () const = 0;
    virtual std::string  GetCpuManufacturer () const = 0;
    virtual std::string  GetKeyboardLayout  () const = 0;

    virtual std::vector<RamRegion>       GetRam             () const = 0;
    virtual std::vector<InternalDevice>  GetInternalDevices () const = 0;
    virtual std::vector<std::string>     GetVideoModes      () const = 0;

    //  How many card slots the machine has. Zero is a real answer -- a //c has
    //  none, and that is a count rather than a facet taken away from it.
    virtual int  GetSlotCount () const = 0;

    //  Whether the machine builds a game-port device of its own. False on the
    //  //e and later, where the soft-switch bank absorbed the paddle timer and
    //  PREAD, so a derived machine declines a device its parent creates rather
    //  than having one removed from it after the fact.
    virtual bool  HasGamePortDevice () const = 0;

    //  How many analog game-port axes the machine exposes: four (PDL0-PDL3)
    //  on the ][, ][+ and //e, two on the //c, whose PDL2 and PDL3 lines are
    //  the mouse's direction lines instead.
    virtual int  GetGamePortAxisCount () const = 0;

    //  Whether the game I/O socket carries the annunciator outputs AN0-AN3,
    //  which is what lets a game-port adapter such as the Sirius Joyport be
    //  plugged in. True on the ][, ][+ and //e; the //c's joystick port has
    //  no annunciator lines.
    virtual bool  HasAnnunciators () const = 0;

    //  Whether the motherboard has the cassette-in and cassette-out jacks.
    //  True on the ][, ][+ and //e; the //c dropped them.
    virtual bool  HasCassettePort () const = 0;

    //  Whether the switch bar has the case's switches: the //c's 40/80
    //  column and keyboard-layout switches.
    virtual bool  HasCaseSwitches () const = 0;

    //  Whether a switch on the side of the case selects interlaced text. True
    //  on the Apple /// Plus only.
    virtual bool  HasTextInterlaceSwitch () const { return false; }

    //  Whether an Apple ///-type keyboard has a Delete key. True on the
    //  Apple /// Plus only.
    virtual bool  HasApple3DeleteKey () const { return false; }

    //  Whether the machine's drive is built into it rather than plugged into a
    //  card. Decides which drive the desk scene draws.
    virtual bool  HasBuiltInDrive () const = 0;

    //  The 5.25-inch drives the disk port's chain takes at its end, after
    //  any SmartPort drives: zero on a machine with no disk port.
    virtual int  GetDiskPortFloppyCount () const = 0;

    //  The Apple 3.5 Drives the disk port's chain takes at its start, ahead
    //  of any SmartPort drives.
    virtual int  GetDiskPortApple35Count () const = 0;

    //  The machine's bit in a WOZ disk image's compatible-hardware field, or
    //  zero for a machine the format has no bit for.
    virtual uint16_t  GetWozHardwareFlag () const = 0;

    //  Whether the machine is for testing. An experimental machine is left
    //  out of the lists of machines unless the user's preferences have
    //  showExperimentalMachines on.
    virtual bool  IsExperimental () const = 0;

    //  Changes the machine makes to its ROM file's $D000 to $FFFF, for a
    //  machine built around another one's ROM.
    virtual void  PatchSystemRom (std::span<Byte> rom) const = 0;

    //  How many drives are built into the machine: one on the //c and the
    //  Apple ///, none on a machine whose drives are on a card.
    virtual int  GetBuiltInDriveCount () const { return HasBuiltInDrive() ? 1 : 0; }

    //  Whether the machine's RAM is banked behind a memory map with bank
    //  registers, as on the Apple ///, rather than laid out in fixed regions.
    virtual bool  HasBankedMemory () const { return false; }

    //  The `memory` values the machine file accepts, or none for a machine
    //  whose RAM comes from its regions.
    virtual std::vector<std::string>  GetMemoryOptions () const { return {}; }

    //  The external drives the machine's drive port takes, or zero.
    virtual int  GetMaxExternalDrives () const { return 0; }
};
