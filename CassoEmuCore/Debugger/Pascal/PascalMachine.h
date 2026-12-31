#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"

class IPascalMemory;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegister / PascalRegisters
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalRegister
{
    Ipc,
    Sp,
    Mp,
    Base,
    Seg,
    Jtab,
    Np,
    Kp,
    Count_
};

struct PascalRegisters
{
    PCodeAddress  ipc  = 0;
    Word          sp   = 0;     // the 6502's stack pointer, as an address in page 1
    Word          mp   = 0;
    Word          base = 0;
    PCodeAddress  seg  = 0;
    PCodeAddress  jtab = 0;
    Word          np   = 0;
    Word          kp   = 0;

    //  Without the extension byte an address of code has on the Apple ///.
    Word  Get (PascalRegister which) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLocation
//
//  Where the p-machine is: the segment and procedure SEG and JTAB have, and
//  the offset of IPC from the procedure's first instruction.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLocation
{
    int           segment    = 0;
    int           procedure  = 0;
    int           offset     = 0;
    int           lexLevel   = 0;
    int           parameters = 0;     // in bytes
    int           data       = 0;     // in bytes
    PCodeAddress  enter      = 0;     // the first instruction's address
    PCodeAddress  end        = 0;     // the attribute table's first byte
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCall
//
//  A procedure call. seg is 0 for a call to another segment, which can load at the
//  call.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCall
{
    int           segment   = 0;
    int           procedure = 0;
    PCodeAddress  seg       = 0;
};





struct PascalStackWord
{
    Word  address = 0;
    Word  value   = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine
//
//  The p-machine that a Pascal interpreter in memory runs: which
//  interpreter it is, its registers, where it is, and its evaluation stack.
//  Every query fails with no interpreter.
//
////////////////////////////////////////////////////////////////////////////////

class PascalMachine
{
public:
    //  The words of a mark stack frame, in bytes from MP.
    static constexpr int  kStaticLink     = 0;
    static constexpr int  kDynamicLink    = 2;
    static constexpr int  kSavedJtab      = 4;
    static constexpr int  kSavedSeg       = 6;
    static constexpr int  kSavedIpc       = 8;
    static constexpr int  kSavedSp        = 10;   // a byte
    static constexpr int  kSavedExtension = 11;   // of the saved IPC, on the Apple ///
    static constexpr int  kFirstWord      = 10;   // word n is at MP + kFirstWord + 2n

    explicit PascalMachine (IPascalMemory & memory) : m_memory (memory) {}

    //  Finds the interpreter, by the table and, when `isSearching`, by a
    //  search of memory. The one found before is used while ROM is mapped over
    //  it. False with no interpreter.
    bool                           Update        (bool isSearching);

    //  Uses an interpreter that isn't in memory, for a p-machine that Casso made.
    void                           SetInterpreter (const PascalInterpreterInfo & info);

    //  After a reset, or for another machine.
    void                           Clear         ();


    //  True when memory has a p-code interpreter whose parts the search didn't
    //  find.
    bool                           IsUnrecognized() const { return m_isUnrecognized; }

    bool                           HasInterpreter() const { return m_info.has_value(); }
    const PascalInterpreterInfo  & GetInterpreter() const { return *m_info; }
    IPascalMemory                & GetMemory     () const { return m_memory; }

    //  True when the 6502 is at an instruction that fetches a p-code opcode,
    //  so IPC is the address of the next one and nothing of it has run.
    bool                           IsAtFetch     () const;
    bool                           IsAtFetch     (Word pc) const;

    bool                           TryGetRegisters (PascalRegisters & outRegisters) const;
    bool                           TrySetRegister  (PascalRegister which, Word value);
    static const char            * GetName         (PascalRegister which);

    bool                           TryGetLocation  (PascalLocation & outLocation) const;

    //  The same for a frame, from the SEG, JTAB, and IPC it has.
    bool                           TryGetLocation  (PCodeAddress seg, PCodeAddress jtab, PCodeAddress ipc, PascalLocation & outLocation) const;

    //  Whether the instruction at an address reads a segment from the disk: a
    //  call to one with no other call active, or the program's request.
    bool                           IsLoadingSegment (PCodeAddress ipc) const;

    //  The procedure the instruction at an address calls, from the segment that
    //  is running. False for one that is not a call.
    bool                           TryGetCall      (PCodeAddress ipc, int segment, PCodeAddress seg, PascalCall & outCall) const;

    //  The words the running procedure pushed, the newest first.
    void                           GetStack        (std::vector<PascalStackWord> & outWords) const;
    bool                           TrySetStackWord (size_t index, Word value);

private:
    static constexpr Word  kStackPage = 0x0100;

    bool  IsInterpreterThere () const;
    Byte  GetZeroPage        (PascalRegister which) const;

    IPascalMemory                         & m_memory;
    std::optional<PascalInterpreterInfo>    m_info;
    const PascalInterpreterTable::Row     * m_row            = nullptr;   // null for one the search found
    bool                                    m_isUnrecognized = false;
};
