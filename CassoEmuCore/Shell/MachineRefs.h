#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StartupFloppy
//
//  A 3.5-inch disk from the machine config, by its drive's address, and the
//  drive's description for a startup problem. The machine config has the disk
//  on `port` of the card in `slot`. For slot 0, it is on the machine's
//  `portName` port, and `port` is the drive's place in the port's chain.
//
////////////////////////////////////////////////////////////////////////////////

struct StartupFloppy
{
    int           slot  = 0;
    int           drive = 0;
    std::string   path;
    std::wstring  where;
    size_t        port  = 0;
    std::string   portName;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyImageChange
//
//  A new file for a 3.5-inch disk from the machine config, with its place in
//  the config as StartupFloppy has it, and the file the disk was on.
//
////////////////////////////////////////////////////////////////////////////////

struct FloppyImageChange
{
    int          slot = 0;
    size_t       port = 0;
    std::string  portName;
    std::string  oldPath;
    std::string  newPath;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRefs
//
//  Per-machine observer pointers. Every entry is a raw pointer into one of
//  the unique_ptr-owning collections MachineHost holds -- its owned-device
//  vector or its video-mode vector. They are caches for quick access only,
//  never own anything, so they MUST be reset every time the owning
//  collection is rebuilt, or they'll dangle into freed memory. Bundling
//  them in one struct makes that a single assignment (`m_refs = {};`) in
//  the teardown that precedes a rebuild, instead of a checklist of
//  individual nullptr assignments that the next field to be added will
//  inevitably miss.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineRefs
{
    class AppleKeyboard *         keyboard         = nullptr;
    class AppleSoftSwitchBank *   softSwitches     = nullptr;
    class AppleGamePort *         gamePort         = nullptr;
    class AppleSpeaker *          speaker          = nullptr;
    class CassettePort *          cassettePort     = nullptr;
    class RamDevice *             mainRamDev       = nullptr;
    class Disk2Controller *       diskController   = nullptr;
    class MockingboardCard *      mockingboard     = nullptr;
    class VideoOutput *           activeVideoMode  = nullptr;
    class SuperSerialCard *       superSerialCard  = nullptr;

    // The host's printer ring while the ImageWriter II is attached to one of
    // the machine's connectors; null when it is attached to none, or the
    // machine has nowhere to attach it.
    class PrinterByteRing *       printerRing      = nullptr;
    class UthernetCard *          uthernet         = nullptr;

    // The //e family's no-slot clock, owned by the MMU; null when the machine
    // has none.
    class NoSlotClock *           noSlotClock      = nullptr;

    // Every ThunderClock card in a slot.
    std::vector<class ThunderClockCard *>         thunderClocks;

    // Every memory expansion card in a slot, and the //c's built-in one.
    std::vector<class MemoryExpansionCard *>      memoryExpansions;

    // The $C800-$CFFF expansion space the slot cards share, created with the
    // first card that has expansion ROM. A bus device on the ][ and ][+; on
    // the //e the CxxxRomRouter calls it.
    class ExpansionRomBus *       expansionRomBus  = nullptr;

    // Every 6551 the machine has, the //c's built-in ports and any Super
    // Serial Card's, ticked once per instruction so their character timing
    // follows the CPU clock.
    std::vector<class Acia6551 *> serialChips;

    // Every parallel printer card in a slot.
    std::vector<class PrinterCard *> printerCards;

    // Every Mockingboard in a slot. `mockingboard` is the first of them.
    std::vector<class MockingboardCard *>         mockingboards;

    // Every SmartPort, SCSI and ProFile device, and every 3.5-inch mechanism,
    // for MachineHost::AttachObservers to point at the observers' sinks.
    std::vector<class IBlockDeviceEventSource *>  blockDeviceSources;
    std::vector<class IFloppy35EventSource *>     floppy35Sources;

    // Every Disk II controller and every 3.5-inch mechanism, polled once per
    // slice for the guest moving data through a floppy, which runs the load
    // at Maximum speed.
    std::vector<class Disk2Controller *>          diskControllers;
    std::vector<class Sony35Drive *>              floppy35Drives;

    //  The machine config's 3.5-inch disks. Added while the drives are wired,
    //  and inserted once every drive is registered.
    std::vector<StartupFloppy>                    startupFloppies;

    // The SCSI cards, given the CPU's cycle count once the CPU exists.
    std::vector<class AppleScsiCard *>            scsiCards;
    std::vector<class ProFileCard *>              proFileCards;
    std::vector<class Apple35ControllerCard *>    apple35Cards;
    std::vector<class LironCard *>                lironCards;
    std::vector<class SiderCard *>                siderCards;
    // The cards and ports with separate processors, caught up together
    // (MachineRunner::CatchUpCards), and the ones whose drives a replay
    // copies (MachineStorage::GetReplayMedia), in the order they were built.
    std::vector<class ICatchUpDevice *>           catchUpDevices;
    std::vector<class IReplayMediaSource *>       replayMediaSources;
    class Apple2cSmartPort                      * apple2cSmartPort    = nullptr;
    class Apple2cPlusDiskPort                   * apple2cPlusDiskPort = nullptr;
    class MigChip                               * migChip             = nullptr;

    // The $D000 bank split every Apple II has. Resolved once by
    // WireLanguageCard, which is the only code that knows which owned device
    // it is -- everything downstream reads this rather than casting its way
    // back down the device vector looking for it.
    class LanguageCard *          languageCard     = nullptr;

    // The //e-and-later halves of the two devices above: the same
    // objects as `softSwitches` / `keyboard` when the machine has the
    // //e variants, null on a ][ or ][+. Both are resolved once at build
    // time from the configured device type, in the same statement that
    // sets the base pointer -- so each is non-null in exactly the cases
    // where downcasting the base would have succeeded, and callers that
    // need the derived surface (80COL, 80STORE, DHIRES, ALTCHARSET) read
    // a pointer instead of re-deriving it at every use. Null is the
    // ][ / ][+ answer, which every caller already had to handle.
    class Apple2eSoftSwitchBank * iieSoftSwitches  = nullptr;
    class Apple2eKeyboard *       iieKeyboard      = nullptr;

    // Video modes, addressed by name. Every mode exists on every machine --
    // SelectVideoMode switches between them per frame from soft-switch
    // state and cannot afford to construct one mid-render -- so these are
    // non-null together, from CreateVideoModes until teardown.
    //
    // These replaced positional lookups into m_videoModes. That vector
    // still OWNS the modes, but nothing outside CreateVideoModes indexes
    // it: an index carries no type, so every use site had to restate
    // which slot meant which mode and downcast to match, and a mode
    // inserted anywhere but the end would have silently re-pointed all
    // of them at the wrong renderer.
    class AppleTextMode *         text40           = nullptr;
    class AppleLoResMode *        loRes            = nullptr;
    class AppleHiResMode *        hiRes            = nullptr;
    class AppleDoubleHiResMode *  doubleHiRes      = nullptr;
    class AppleDoubleLoResMode *  doubleLoRes      = nullptr;
    class Apple80ColTextMode *    text80           = nullptr;
};
