#pragma once

#include "Pch.h"

class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStarts
//
//  The disk last booted and the program last started or loaded. A disk's path is
//  its image file's, and the drive is where the disk was when it was booted. A
//  program is a file loaded into memory from the host, by its path, or a file on a
//  disk, by the disk's path and the file's path on it.
//
////////////////////////////////////////////////////////////////////////////////

struct ProgramStarts
{
    enum class Program
    {
        None,
        HostFile,
        DiskFile,
    };

    std::string  bootDisk;
    int          bootSlot    = 0;
    int          bootDrive   = 0;
    Program      program     = Program::None;
    std::string  programPath;
    std::string  programFile;      // on the disk; empty for a host file

    bool operator== (const ProgramStarts &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor
//
//  Finds each boot and program start on the running machine, with the debugger
//  open or closed, from the CPU's calls, returns and jumps (MachineEventFeed).
//
//  A boot is a jump from a card's ROM to $0801, or $0301 for a 13-sector disk. The
//  slot is the ROM's page, or for a card's ROM at $C800 the unit in X, which each
//  boot ROM passes to the disk's code.
//
//  A program start is a jump to the address of a file just read from a disk: by
//  any program below $C000 to a file read to $2000, a ProDOS system program, and
//  by DOS 3.3 or BASIC.SYSTEM to any other, a BRUN. A BLOAD followed by a CALL
//  jumps from BASIC's ROM, so it isn't one. A BASIC program starts when DOS or
//  BASIC.SYSTEM has read it to where BASIC's programs go.
//
//  On an Apple /// in its native mode, a boot is the ROM's jump to the boot block
//  at $A000, always from the built-in drive. The interpreter, SOS.INTERP, starts
//  at the SOS loader's jump to it, and a Business BASIC program when it has been
//  read to where Business BASIC's programs go. A Pascal program runs in the
//  interpreter and isn't one. A file's disk is the last one read, since a SOS path
//  has a volume or a device driver in it and not a drive.
//
//  Each change is stored with the machine's position, so a run from an earlier
//  point in history goes back to the disk and program of that point.
//
////////////////////////////////////////////////////////////////////////////////

class ProgramStartMonitor
{
public:
    explicit ProgramStartMonitor (MachineHost & machine) : m_machine (machine) {}

    ProgramStartMonitor             (const ProgramStartMonitor &) = delete;
    ProgramStartMonitor & operator= (const ProgramStartMonitor &) = delete;

    //  The flag is read at each event, and is true while the machine is at
    //  live. With none, as on a machine that replays history, there are no
    //  boots or starts.
    void  Follow (const bool * isLive);

    //  What was last booted and started at the machine's position.
    const ProgramStarts  & GetStarts ();
    void                   SetStarts (const ProgramStarts & starts, const std::string & prefix = {});

    //  ProDOS's prefix at the last call that set it, which completes a path
    //  given without one.
    const std::string  & GetPrefix () const { return m_prefix; }

    //  Called on the CPU thread after each change, ahead of the program's
    //  first instruction.
    void  SetListener (std::function<void()> listener) { m_listener = std::move (listener); }

    void  NoteHostFile (const std::string & path);
    void  OnPowerCycle ();

    //  The pages CpuFetchObservers::SetJumpPages takes for the machine.
    const Byte *  GetJumpPages () const;

    void  OnCall     (Word target);
    void  OnReturn   (Word pc);
    void  OnJump     (Word from, Word target);
    void  OnBreak    (Word pc);
    void  OnDiskRead (int slot, int drive);
    bool  IsPending  () const { return m_mliReturn != 0 || m_fileReturn != 0 || m_sosReturn != 0; }

private:
    //  A file as a disk operating system read it to memory.
    struct FileRead
    {
        Word         address = 0;
        std::string  disk;
        std::string  file;
    };

    struct Change
    {
        uint64_t       position = 0;
        ProgramStarts  starts;
    };

    static constexpr Word    kBootAddress     = 0x0801;
    static constexpr Word    kBootAddress13   = 0x0301;
    static constexpr Word    kSystemAddress   = 0x2000;
    static constexpr Word    kCardRomFirst    = 0xC100;
    static constexpr Word    kCardRomLast     = 0xCFFF;
    static constexpr Word    kSharedRomFirst  = 0xC800;
    static constexpr Word    kDosFirst        = 0x9D00;      // DOS 3.3 in 48K
    static constexpr Word    kBasicSysFirst   = 0x9A00;      // BASIC.SYSTEM
    static constexpr Word    kSystemLast      = 0xBFFF;      // the last page of both
    static constexpr size_t  kMostChanges     = 64;
    static constexpr int     kOpenFiles       = 16;

    //  The Apple ///'s ROM reads the boot block to $A000. The SOS loader, at the
    //  start of SOS.KERNEL, jumps through the pointer at $02 of the interpreter's
    //  zero page.
    static constexpr Word    kSosBootAddress  = 0xA000;
    static constexpr Word    kSosRomFirst     = 0xF000;
    static constexpr Word    kSosLoaderPage   = 0x1E00;
    static constexpr Word    kSosStartPointer = 0x0002;

    bool  IsLive           () const { return m_isLive != nullptr && *m_isLive; }
    bool  IsSos            () const;
    void  ForgetFiles      ();
    void  Trim             ();
    void  Add              (const ProgramStarts & starts);
    void  OnBoot           (Word from);
    void  StartDiskFile    (FileRead & read);
    void  BeginProDosCall  ();
    void  EndProDosCall    ();
    void  BeginFileCall    ();
    void  EndFileCall      ();
    void  OnSosBoot        ();
    void  StartInterpreter (Word from);
    void  BeginSosCall     (Word pc);
    void  EndSosCall       ();

    std::string  GetDiskPath    (int slot, int drive) const;
    std::string  GetVolumePath  (const std::string & path) const;
    std::string  ReadProDosPath (Word list) const;
    std::string  ReadSosPath    (Word list) const;
    bool         IsSosBasicAt   (Word pointer) const;
    Byte         Read           (Word address) const;
    Word         ReadWord       (Word address) const;
    Word         GetReturn      () const;
    bool         IsBasicAt      (Word address) const;

    MachineHost            & m_machine;
    const bool             * m_isLive      = nullptr;
    std::function<void()>    m_listener;
    std::deque<Change>       m_changes;
    ProgramStarts            m_none;

    //  The call in progress of each kind: where it returns, or 0.
    Word                                 m_mliReturn  = 0;
    Word                                 m_fileReturn = 0;
    std::string                          m_mliPath;
    std::string                          m_prefix;                 // a path on its volume, with no slash at either end
    std::array<std::string, kOpenFiles>  m_openFiles;              // by ProDOS's reference number

    //  The DOS 3.3 file last opened, and what a read in progress reads.
    std::string  m_dosFile;
    std::string  m_dosDisk;
    Byte         m_dosType   = 0;
    Word         m_dosBuffer = 0;
    Word         m_dosLength = 0;

    //  The SOS call in progress: where it returns, or 0, its number, and its
    //  parameter list.
    Word         m_sosReturn = 0;
    Byte         m_sosCall   = 0;
    Word         m_sosList   = 0;
    std::string  m_sosPath;

    //  The drive a disk was last read in.
    int  m_readSlot  = 0;
    int  m_readDrive = 0;

    FileRead  m_systemRead;      // to $2000, by any ProDOS program
    FileRead  m_commandRead;     // by DOS 3.3 or BASIC.SYSTEM
    FileRead  m_interpreter;     // opened by the SOS loader and not started yet
};
