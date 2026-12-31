#pragma once

#include "Pch.h"

#include "DiskCheck/BootProbe.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine
//
//  One of Casso's machines, built from its installed configuration and ROMs
//  with no window, audio or printer, for BootProbe.
//
////////////////////////////////////////////////////////////////////////////////

class BootMachine : public MachineHost
{
public:
    BootMachine ();

    //  The machine's directory name, as Apple2c, and BootCheck::kThirteen
    //  after it for its Disk II with the 13-sector boot ROM,
    //  BootCheck::kHardDisk for the card --launch adds for a hard disk,
    //  with no image on it, BootCheck::kZ80Card for a Z80 card, or
    //  BootCheck::kPremiumCard for a Premium SoftCard IIe. Fails with
    //  outError when the configuration or a ROM isn't installed.
    HRESULT           Build      (const std::string & machineId, std::string & outError);

    MachineBuilder  & GetBuilder () noexcept { return m_builder; }

    //  The machine's JSON again, with only its Disk II cards in its slots,
    //  each with the 13-sector boot ROM when `thirteen` is set.
    static HRESULT  KeepDiskSlots (std::string & ioJson, bool thirteen = false);

    //  The config with the card LaunchPlacement adds for a hard disk, and
    //  the card's drive empty.
    static HRESULT  AddHardDiskCard (const std::string & machineId, const std::vector<fs::path> & searchPaths, MachineConfig & ioConfig, std::string & outError);

    //  The config with the Z80 card for the end of the machine's id: a
    //  Premium SoftCard IIe, a Z-RAM II for a //c, or a SoftCard in slot 4. An
    //  id with none of them adds no card.
    static void     AddZ80Card (const std::string & machineId, MachineConfig & ioConfig);

private:
    static constexpr uint64_t  s_kSeed    = 0xCA550002ULL;
    static constexpr int       s_kZ80Slot = 4;

    MachineBuildServices  m_nothingListening;
    //  The Apple ///'s larger memory option, which some of its software
    //  requires.
    static constexpr uint32_t  s_kApple3MemoryK = 256;

    MachineBuilder        m_builder;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck
//
//  A disk image booted on each machine at once, a thread for each: the
//  model it was captured from, when Casso has that machine, then the
//  enhanced //e, then the ][+. A WOZ whose boot sector format is 13-sector
//  is booted on a ][+ with the 13-sector Disk II boot ROM first. The report is that of the first of them, in
//  that order, on which the image boots, or the best of them when it boots
//  on none, with the machine it is from. A machine after one the image
//  boots on is stopped. A CP/M disk is booted on machines with a Z80 card,
//  and so is any other whose loader prints that it found no Z80 card. An
//  Apple /// disk is booted on the Apple /// alone, and every other disk on
//  the Apple IIs alone. A machine that can't be built, as with a ROM not
//  installed, is passed over and listed in outMissing; the 13-sector machine
//  is listed as kRom13. A disk UnemulatedHardware finds is for hardware Casso
//  doesn't emulate is not tested, with no machine built.
//
////////////////////////////////////////////////////////////////////////////////

class BootCheck
{
public:
    //  A built machine and its builder. The host is shared, not unique:
    //  MachineHost's destructor isn't virtual, and a shared pointer made
    //  from the machine's class destroys it as that class.
    struct Built
    {
        std::shared_ptr<MachineHost>  host;
        MachineBuilder              * builder = nullptr;
    };

    using MachineFn = std::function<HRESULT (const std::string & machineId, Built & outBuilt, std::string & outError)>;

    static constexpr const char *  kTwoE        = "Apple2e";
    static constexpr const char *  kEnhanced    = "Apple2eEnhanced";
    static constexpr const char *  kPlus        = "Apple2Plus";
    static constexpr const char *  kTwoC        = "Apple2c";
    static constexpr const char *  kCPlus       = "Apple2cPlus";
    static constexpr const char *  kApple3      = "Apple3";
    static constexpr const char *  kThirteen    = "/13";                  // after a machine's id, its Disk II has the 13-sector boot ROM
    static constexpr const char *  kHardDisk    = "/hd";                  // after a machine's id, it has the card --launch adds for a hard disk
    static constexpr const char *  kZ80Card     = "/z80";                 // after a machine's id, it has a Z80 card
    static constexpr const char *  kPremiumCard = "/premium";             // after a //e's id, it has a Premium SoftCard IIe
    static constexpr const char *  kRom13       = "Disk2_13Sector.rom";
    static constexpr const char *  kHdImage     = "probe.hdv";            // the hard disk's path in the placement; BootProbe attaches the image

    //  S_OK with a report from at least one machine; a failure with none,
    //  as when no machine's ROMs are installed. outMachine is then the first
    //  machine that couldn't be built.
    static HRESULT      Run (const std::vector<Byte> & image, DiskFormat format, const std::string & capturedFrom, const BootProbe::Limits & limits,
                             const MachineFn & build, BootReport & outReport, std::string & outMachine, std::vector<std::string> & outMissing);

    //  The machines, in order, with none twice: a 13-sector disk's first. A
    //  3.5-inch disk's machine is the //c Plus alone, which boots its internal
    //  3.5-inch drive at power on. A hard disk's machine is the enhanced
    //  //e, with the card LaunchPlacement adds for a hard disk. An Apple ///
    //  disk's machine is the Apple ///, which no other disk is booted on.
    static std::vector<std::string>  GetMachines (const std::string & capturedFrom, bool isThirteen = false, bool isThreeAndAHalf = false, bool isHardDisk = false, bool isAppleIII = false);

    //  A CP/M disk's machines, each with a Z80 card, in order: the one the
    //  disk was captured from, the enhanced //e, and the //c, as some CP/M
    //  disks have a loader for one kind of card. A //c Plus has no such card.
    //  CP/M for the Premium SoftCard IIe runs only on a //e with that card.
    static std::vector<std::string>  GetCpmMachines (const std::string & capturedFrom, bool isPremium = false);

    //  Whether an image is a WOZ whose boot sector format is 13-sector.
    static bool         IsThirteenSector (const std::vector<Byte> & image, DiskFormat format);

    //  A model's name as CassoLink has it, such as Apple //c (ROM 3), to
    //  Casso's machine, such as Apple2c; empty for a model Casso lacks.
    static std::string  GetMachineId (const std::string & model);

    //  A machine as text for the user, such as enhanced Apple //e.
    static std::string  GetMachineName (const std::string & machineId);

    //  Whether a verdict is better than another: booted, then not tested,
    //  then not bootable, then unclear, then did not boot.
    static bool         IsBetter (BootVerdict verdict, BootVerdict than);

    //  Whether a verdict ends the check, so the machines after it needn't
    //  run: booted, not bootable or not tested.
    static bool         IsFinal  (BootVerdict verdict);

    //  The same, for the machine it is from. A disk that found no Z80 card
    //  on a machine with one can find the next machine's.
    static bool         IsFinalFor (BootVerdict verdict, const std::string & machineId);

    //  The machines of an installation, built by BootMachine.
    static HRESULT      BuildInstalled (const std::string & machineId, Built & outBuilt, std::string & outError);

private:
    //  The image booted on each of these machines at once. outMissing has
    //  the ones that can't be built added.
    static HRESULT      RunOn (const std::vector<std::string> & machines, const std::vector<Byte> & image, DiskFormat format, const BootProbe::Limits & limits,
                               const MachineFn & build, BootReport & outReport, std::string & outMachine, std::vector<std::string> & outMissing);
};
