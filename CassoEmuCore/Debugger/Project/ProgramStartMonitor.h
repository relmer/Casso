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

    //  The pages CpuFetchObservers::SetJumpPages takes.
    static const Byte *  GetJumpPages ();

    void  OnCall    (Word target);
    void  OnReturn  (Word pc);
    void  OnJump    (Word from, Word target);
    bool  IsPending () const { return m_mliReturn != 0 || m_fileReturn != 0; }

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

    bool  IsLive          () const { return m_isLive != nullptr && *m_isLive; }
    void  Trim            ();
    void  Add             (const ProgramStarts & starts);
    void  OnBoot          (Word from);
    void  StartDiskFile   (FileRead & read);
    void  BeginProDosCall ();
    void  EndProDosCall   ();
    void  BeginFileCall   ();
    void  EndFileCall     ();

    std::string  GetDiskPath    (int slot, int drive) const;
    std::string  GetVolumePath  (const std::string & path) const;
    std::string  ReadProDosPath (Word list) const;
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

    FileRead  m_systemRead;      // to $2000, by any ProDOS program
    FileRead  m_commandRead;     // by DOS 3.3 or BASIC.SYSTEM
};
