#pragma once

#include "Pch.h"

#include "Shell/FloppyMedium.h"

class IDebugCommandTarget;


class NetworkCardSettings;





////////////////////////////////////////////////////////////////////////////////
//
//  TapeCommand
//
//  The tape-deck operations run on the CPU thread. Insert takes the tape the
//  UI thread has already read and decoded.
//
////////////////////////////////////////////////////////////////////////////////

enum class TapeCommand
{
    Insert,
    Eject,
    Play,
    Stop,
    Rewind,
    ArmRecord,
    ReleaseRecord,
    Unload,     // out of the deck but still remembered: a machine switch
    Seek,       // to the position TapeManager::Seek last stored
    FastForward,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuMachineCommands
//
//  What a command from the UI thread can ask of the machine as a whole: a
//  switch, a reset, a power cycle, a reboot, one instruction, the trace, a serial
//  port's device. The shell implements it.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuMachineCommands
{
public:

    virtual ~ICpuMachineCommands () = default;

    virtual HRESULT  SwitchMachine             (const std::wstring & machineName)  = 0;
    virtual void     SoftReset                 ()                                  = 0;
    virtual void     PressResetKey             ()                                  = 0;
    virtual bool     DoesResetNeedControl      ()                                  = 0;
    virtual void     HoldAppleKeysThroughReset (bool openApple, bool closedApple)  = 0;
    virtual void     HoldEscapeThroughReset    ()                                  = 0;
    virtual void     PowerCycle                ()                                  = 0;
    virtual void     Reboot                    ()                                  = 0;
    virtual void     StepInstruction           ()                                  = 0;
    virtual void     SaveTrace                 ()                                  = 0;
    virtual HRESULT  ConnectSerialPort         (int port, const std::string & device, const std::string & path) = 0;
    virtual HRESULT  ConnectParallelPrinter    (int slot, bool attached)          = 0;
    virtual void     ServiceInspectorRequests  ()                                  = 0;
    virtual void     StartFromSlotOnce         (int slot)                          = 0;

    // Stop a SiderWare install's typing and its maximum speed.
    virtual void     CancelInstall             ()                                  = 0;

    //  Saves the whole machine to a state file, or loads one.
    virtual void     SaveMachineState          (const std::filesystem::path & path) = 0;
    virtual void     LoadMachineState          (const std::filesystem::path & path) = 0;

    //  Makes a tokenized Applesoft program the one in memory, as BASICLOAD
    //  does, from the file it was read from.
    virtual void     LoadBasicProgram          (const std::filesystem::path & path, const std::vector<Byte> & tokenized) = 0;

    // The DIP switches of the Super Serial Card in a slot, as "on off ..."
    // text per bank.
    virtual void     SetSerialCardSwitches     (int                 slot,
                                                const std::string & sw1,
                                                const std::string & sw2)           = 0;

    // The network card's host interface, protocol and link settings.
    virtual void     ConfigureNetworkCard      (const NetworkCardSettings & settings) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuDiskCommands
//
//  What a command can ask of the Disk II drives. ShellDisks implements it.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuDiskCommands
{
public:

    virtual ~ICpuDiskCommands () = default;

    virtual void     RemountDisks             ()                                     = 0;
    virtual HRESULT  MountDisk                (int drive, const std::string & path)  = 0;
    virtual void     EjectDisk                (int drive)                            = 0;
    virtual void     SetDriveUserWriteProtect (int drive, bool wp)                   = 0;
    virtual HRESULT  ToggleImageWriteProtect  (int slot, int drive)                  = 0;
    virtual void     SetDiskRealSpeed         (FloppyMedium medium, int slot, int drive,
                                               bool isRealSpeed)                     = 0;
    virtual void     ResolvePendingChange     (int slot, int drive, int action,
                                               uint64_t questionId,
                                               const std::string & savePath)        = 0;

    //  Salvage of a damaged disk: assess the drive and offer the copy, then
    //  write the copy the user confirmed, while the drive has the medium that
    //  was assessed.
    virtual void     AssessSalvage            (int slot, int drive)                  = 0;
    virtual void     WriteSalvagedCopy        (int slot, int drive, uint64_t mediaId,
                                               const std::string & path)            = 0;

    //  A 3.5-inch drive's disk, by its card's slot and drive (MachineHost::
    //  FindFloppy35).
    virtual void     InsertFloppy35           (int slot, int drive, const std::string & path) = 0;
    virtual void     EjectFloppy35            (int slot, int drive)                            = 0;

    //  A hard disk's image, by its card's slot and the drive's SCSI ID (0 for
    //  a ProFile) (MachineHost::AttachHardDisk).
    virtual HRESULT  AttachHardDisk           (int slot, int drive, const std::string & path) = 0;

    //  A hard disk or 3.5-inch disk whose image is in memory, saved to a new
    //  file (MachineStorage::SaveImageAs). Fails when the drive has a disk
    //  other than the one with `imageId` (MachineStorage::GetImageId).
    virtual HRESULT  SaveImageAs              (bool isHardDisk, int slot, int drive, uint64_t imageId,
                                               const std::string & path)                      = 0;

    //  A disk whose later changes are in no file, saved to `path`, or dropped
    //  with none (MachineStorage::SaveLostDisk).
    virtual HRESULT  SaveLostDisk             (uint64_t id, const std::string & path)          = 0;

    //  The answer about a hard disk or 3.5-inch disk whose file, at `path`,
    //  changed: a ChangeAction, ReloadInPlace for the file and KeepHeld for the
    //  disk in the drive. Fails when the answer has no effect, as when the drive
    //  has a disk other than the one with `imageId`.
    virtual HRESULT  ResolveSavedChange       (bool isHardDisk, int slot, int drive, int action,
                                               uint64_t imageId, const std::string & path)    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuDriveAudioCommands
//
//  What a command can ask of the drive sounds. ShellAudio implements it.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuDriveAudioCommands
{
public:

    virtual ~ICpuDriveAudioCommands () = default;

    virtual void     SetDriveAudioEnabled   (bool enabled)                         = 0;
    virtual HRESULT  SetDriveAudioMechanism (const std::wstring & mechanism)       = 0;
    virtual void     SetDriveAudioVolumes   (float motor, float head, float door)  = 0;
    virtual void     SetDriveAudioPan       (int drive, float pan)                 = 0;
    virtual void     PlayDriveTestSound     (int drive, int kind)                  = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuTapeCommands
//
//  What a command can ask of the cassette recorder. ShellTapeDeck implements
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuTapeCommands
{
public:

    virtual ~ICpuTapeCommands () = default;

    virtual void  ControlTape (TapeCommand command) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpuCommandTargets
//
//  Everything a queued command can be carried out against. The shell, the
//  drives, the drive sounds, the recorder and the debugger in the app; one
//  notebook that implements all five in a test, which then reads back what
//  was asked for and in what order. None of them sees the command ids or the
//  payload grammar, which belong to the dispatcher alone.
//
////////////////////////////////////////////////////////////////////////////////

struct CpuCommandTargets
{
    ICpuMachineCommands     & machine;
    ICpuDiskCommands        & disks;
    ICpuDriveAudioCommands  & driveAudio;
    ICpuTapeCommands        & tape;
    IDebugCommandTarget     & debug;
};
