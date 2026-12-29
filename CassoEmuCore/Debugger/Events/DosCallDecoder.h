#pragma once

#include "Pch.h"

#include "Debugger/IoEventLog.h"

class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder
//
//  The DOS log's entries, from the JSRs a machine's CPU makes to ProDOS's and
//  DOS 3.3's entry points: a call to ProDOS's MLI at $BF00, to the DOS file
//  manager ($03D6, $AAFD or $AB06), or to RWTS ($BD00). The call's parameters
//  are read as it is made. A second entry is made as the call returns, with
//  the error when the C flag is set.
//
//  A call that moves data has a DosData entry with the bytes: a write's as it
//  is made, and a read's as it returns, since only then are they in memory.
//  Its control is the kind of call. A DOS 3.3 file read of a range changes
//  its parameters as it goes, so its range is what it was at the call; found
//  by Seed, that read's entry has no bytes.
//
//  A call in progress is the return address the CPU is due at. There is one of
//  each kind, since none of the three can be entered again before it returns.
//  Seed finds the calls in progress in the machine's memory, so the entries of
//  a machine replaying history from a keyframe are the running machine's, which
//  is seeded again at each keyframe.
//
//  Memory is read through the CPU's current map, with no side effects.
//
////////////////////////////////////////////////////////////////////////////////

class DosCallDecoder
{
public:
    struct Decoded
    {
        IoEvent            event;
        std::string        text;   // a path or a file's name
        std::vector<Byte>  data;   // a write's bytes, or a read's
    };

    //  The pages with an entry point.
    static constexpr std::array<Byte, 5>  kPages = { 0x03, 0xAA, 0xAB, 0xBD, 0xBF };

    void  Seed      (MachineHost & machine);

    //  A JSR to `target`, whose return address is on the stack; true when it
    //  is a call the log lists.
    bool  OnCall    (MachineHost & machine, Word target, Decoded & outDecoded);

    //  An RTS or RTI to `pc`; true when it ends a call.
    bool  OnReturn  (MachineHost & machine, Word pc, Decoded & outDecoded);

    //  A call is in progress, so returns matter.
    bool  IsPending () const { return m_mliReturn != 0 || m_fileReturn != 0 || m_sectorReturn != 0; }

    //  The entry points and the file manager's parameters, and whether the
    //  operating system is there.
    static constexpr Word  kMliEntry        = 0xBF00;
    static constexpr Word  kFileVector      = 0x03D6;
    static constexpr Word  kFileExternal    = 0xAAFD;
    static constexpr Word  kFileManager     = 0xAB06;
    static constexpr Word  kFileParameters  = 0xB5BB;

    static Byte  Read        (MachineHost & machine, Word address);
    static Word  ReadWord    (MachineHost & machine, Word address);
    static bool  IsProDos    (MachineHost & machine);
    static bool  IsDos       (MachineHost & machine);
    static bool  IsFileEntry (Word target) { return target == kFileVector || target == kFileExternal || target == kFileManager; }

private:
    //  Bytes of memory a call reads or writes.
    struct Range
    {
        Word  address = 0;
        Word  length  = 0;
    };

    static constexpr Word  kMliActive       = 0xBF9B;
    static constexpr Word  kMliReturn       = 0xBF9C;
    static constexpr Word  kFileSubcall     = 1;
    static constexpr Byte  kFileReadCall    = 0x03;
    static constexpr Byte  kFileWriteCall   = 0x04;
    static constexpr Word  kSectorEntry     = 0xBD00;
    static constexpr Word  kSectorBlockAt   = 0x0048;
    static constexpr Word  kStackPage       = 0x0100;
    static constexpr Byte  kJsr             = 0x20;
    static constexpr Byte  kJmp             = 0x4C;
    static constexpr Word  kMliInlineBytes  = 3;        // the call number and the parameter list's address
    static constexpr int   kMaxPath         = 64;
    static constexpr int   kDosNameLength   = 30;

    static Word  FindCaller     (MachineHost & machine, Word address);
    static void  ReadProDosCall (MachineHost & machine, Word returnPc, Decoded & outDecoded);
    static void  ReadFileCall   (MachineHost & machine, Decoded & outDecoded);
    static void  ReadSectorCall (MachineHost & machine, Word block, Decoded & outDecoded);

    //  The bytes a call is to write, or on its return, those it read; empty
    //  for the calls that move none.
    static Range  GetProDosRange (MachineHost & machine, Word returnPc, bool isReturn);
    static Range  GetFileRange   (MachineHost & machine, bool isRead);
    static bool   IsFileRead     (MachineHost & machine);
    static Range  GetSectorRange (MachineHost & machine, Word block, bool isReturn);
    static void   ReadRange      (MachineHost & machine, const Range & range, std::vector<Byte> & outBytes);

    //  Where each call in progress returns to; 0 with none.
    Word   m_mliReturn    = 0;
    Word   m_fileReturn   = 0;
    Word   m_sectorReturn = 0;
    Word   m_sectorBlock  = 0;   // the RWTS call's parameter block
    Range  m_fileRange;   // what a DOS 3.3 file read in progress reads
};
