#pragma once

#include "Debugger/Pascal/PCodeDialect.h"
#include "Debugger/Pascal/PascalInterpreterTable.h"

class MockDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  BuiltProcedure / BuiltSegment
//
//  The code ends with its RNP or RBP, which is where the exit points. jumps
//  has the offsets a long jump goes to, for the table below the attributes.
//
////////////////////////////////////////////////////////////////////////////////

struct BuiltProcedure
{
    std::vector<Byte>  code;
    int                lexLevel       = 0;
    int                parameterBytes = 0;
    int                dataBytes      = 0;
    bool               isAssembly     = false;
    std::vector<int>   jumps;
};

struct BuiltSegment
{
    int                          number = 1;
    std::string                  name;
    std::vector<BuiltProcedure>  procedures;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BuiltFrame
//
//  A mark stack frame, with its words from word 1 on.
//
////////////////////////////////////////////////////////////////////////////////

struct BuiltFrame
{
    Word               mp          = 0;
    Word               staticLink  = 0;
    Word               dynamicLink = 0;
    Word               jtab        = 0;
    Word               seg         = 0;
    Word               ipc         = 0;
    Byte               sp          = 0xF0;
    std::vector<Word>  words;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder
//
//  Builds code files, and a machine's memory with an interpreter's
//  signature, segments, and frames, for the Pascal tests.
//
////////////////////////////////////////////////////////////////////////////////

class PascalImageBuilder
{
public:
    static std::vector<Byte>  MakeSegment  (const BuiltSegment & segment);
    static std::vector<Byte>  MakeCodeFile (std::span<const BuiltSegment> segments);

    //  A formatted 140K Pascal disk's sectors, and a file added to one.
    //  A file's day is in January 1984, and 0 is no date.
    static std::vector<Byte>  MakeDisk (const std::string & volume);
    static void               AddFile  (std::vector<Byte> & ioSectors, const std::string & name, std::vector<Byte> bytes, int day = 0);
    static void               AddCode  (std::vector<Byte> & ioSectors, const std::string & name, const BuiltSegment & segment, int day = 0);
    static void               AddText  (std::vector<Byte> & ioSectors, const std::string & name, const std::string & text, int day = 0);

    //  A procedure that adds two to its first local word and returns.
    static BuiltProcedure     MakeProcedure (int lexLevel = 0);

    static const PascalInterpreterTable::Row & GetRow (PascalVersion version, bool is128K = false, PascalBuild build = PascalBuild::Development);

    explicit PascalImageBuilder (MockDebugTarget & target, const PascalInterpreterInfo & info) : m_target (target), m_info (info) {}

    //  The signature and the instruction at the fetch, and the 6502 at it. On
    //  a 128K build the target gets its MAIN and AUX spaces too.
    void  PutInterpreter (const PascalInterpreterTable::Row & row);

    //  The segment with its first byte at `first`, in the interpreter's table
    //  with one active call. Returns the value SEG has for it.
    Word  LoadSegment    (const BuiltSegment & segment, Word first);

    //  The extension bytes of the frames and of the segments loaded after it, on
    //  the Apple ///, with the machine's banks. Called before PutInterpreter.
    void  SetExtensions  (Byte data, Byte code, int banks);

    //  Maps what the 6502 has at an address of code, and the interpreter again.
    //  MapCode returns the address the 6502 has it at.
    Word  MapCode        (Word address);
    void  MapInterpreter ();

    //  An address of code, as the debugger has it.
    PCodeAddress  GetCode (Word address) const { return PascalAddress::Make (m_codeExtension, address); }

    Word  GetJtab        (Word seg, int procedure) const;
    Word  GetEnter       (Word seg, int procedure) const;
    void  SetCount       (int segment, Word count);

    void  PutFrame       (const BuiltFrame & frame);

    //  The registers for a procedure at an offset, in a frame at `mp`.
    void  Run            (Word seg, int procedure, int offset, Word mp);
    void  Push           (Word value);

    void  PokeSystem     (Word address, Word value);
    void  PokeData       (Word address, Word value);
    void  PokeCode       (Word address, Byte value);
    Word  PeekCode       (Word address) const;

private:
    static constexpr int  kDefaultBanks = 3;     // of a 128K Apple ///

    void  PokeAt         (const DebugAddress & address, Byte value);

    MockDebugTarget              & m_target;
    const PascalInterpreterInfo    m_info;
    Byte                           m_interpreterBank = 0;
    Byte                           m_dataExtension   = 0;
    Byte                           m_codeExtension   = 0;
};
