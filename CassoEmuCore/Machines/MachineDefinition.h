#pragma once

#include "Pch.h"

#include "Core/MachineConfig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDefinition
//
//  One machine's answers, flattened.
//
//  The machines themselves are a class hierarchy rooted at the Apple ][ (see
//  IMachine). This is what a lookup hands back: the same facts as plain data,
//  so the config loader and the settings pages read fields instead of calling
//  virtuals they would gain nothing from.
//
//  Everything here is invariant. Which CPU a //e Enhanced has is not a setting,
//  and none of these values comes from a file.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineDefinition
{
    //  The model's directory name under Resources/Machines, e.g. "Apple2e".
    std::string                  id;

    std::string                  cpu;
    std::string                  cpuManufacturer;

    std::vector<RamRegion>       ram;
    std::vector<InternalDevice>  internalDevices;
    std::vector<std::string>     videoModes;
    std::string                  keyboardType;

    //  Zero on a //c, which has ports instead. A count, not a facet removed.
    int                          slotCount   = 0;

    //  False from the //e onward, where the soft-switch bank owns the paddle
    //  timer and PREAD.
    bool                         hasGamePort = false;

    //  Analog game-port axes: four, or two on the //c.
    int                          gamePortAxisCount = 0;

    //  Annunciator outputs on the game I/O socket, so a game-port adapter
    //  can be attached. False on the //c.
    bool                         hasAnnunciators = false;

    //  Cassette-in and cassette-out jacks on the motherboard. False on the //c.
    bool                         hasCassettePort = false;

    //  Presentation facts the shell used to answer by asking whether the
    //  machine was a //c.
    bool  hasCaseSwitches        = false;
    bool  hasTextInterlaceSwitch = false;
    bool  hasApple3DeleteKey     = false;
    bool  hasBuiltInDrive        = false;

    //  The 5.25-inch drives at the end of the disk port's chain.
    int                          diskPortFloppyCount = 0;

    //  The Apple 3.5 Drives at the start of the disk port's chain.
    int                          diskPortApple35Count = 0;

    //  The machine's bit in a WOZ image's compatible-hardware field.
    uint16_t                     wozHardwareFlag = 0;

    //  A machine for testing, left out of the lists of machines by default.
    bool                         isExperimental = false;
    //  The drives built into the machine, and whether its RAM is banked
    //  behind a memory map, with the `memory` values it accepts and the
    //  external drives its drive port takes.
    int                          builtInDriveCount = 0;
    bool                         hasBankedMemory   = false;
    std::vector<std::string>     memoryOptions;
    int                          maxExternalDrives = 0;
};
