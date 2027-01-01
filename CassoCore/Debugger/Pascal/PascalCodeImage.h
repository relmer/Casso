#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalPosition.h"
#include "PCodeDisassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeProcedure
//
//  A procedure of a segment. Every offset is from the segment's first byte.
//  An assembly procedure has only its first instruction and its attribute
//  table, whose procedure number is 0.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCodeProcedure
{
    int     number         = 0;
    bool    isPresent      = false;     // the dictionary has a place for it
    bool    isDamaged      = false;     // its attribute table points outside the segment
    bool    isAssembly     = false;
    bool    isMoved        = false;     // an assembly procedure whose code the interpreter moved out of the segment
    int     lexLevel       = 0;
    size_t  enter          = 0;         // the first instruction
    size_t  exit           = 0;         // the instructions that return
    size_t  attributes     = 0;         // the attribute table's word with the procedure number
    int     parameterBytes = 0;
    int     dataBytes      = 0;

    //  Where the instructions end at the latest: a jump table is below it.
    size_t  end            = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCodeSegment
{
    //  A variable of a unit that isn't linked. The code has 0 for its word, and
    //  the Linker's records have the places to change.
    struct Variable
    {
        std::string          identifier;
        int                  offset    = 0;       // the word it would have if the unit's variables were the first
        int                  words     = 1;       // at least, from the words the code uses
        bool                 isPrivate = false;   // declared after IMPLEMENTATION
        std::vector<size_t>  operands;            // where the segment has its word
    };

    int                               number = 0;
    std::string                       name;
    std::vector<Byte>                 bytes;
    std::vector<PascalCodeProcedure>  procedures;    // procedure n at n - 1
    std::string                       hash;          // of its p-code procedures
    std::vector<Variable>             variables;     // of a unit that isn't linked

    const PascalCodeProcedure *  FindProcedure (int procedure) const;

    //  The instructions of a procedure, with their offsets from its first.
    //  None for an assembly or damaged procedure. In a unit that isn't linked,
    //  `first` is the variable's word, and the operand's text is what the code has.
    void  GetInstructions (int procedure, std::vector<PCodeLine> & outLines) const;

    //  The same without the jump table, for a listing. All of them when the
    //  procedure has no return.
    void  GetCode (int procedure, std::vector<PCodeLine> & outLines) const;

    //  The return of a procedure, from its instructions: the first at or
    //  after its exit code. What is after it is the jump table. Null for none.
    const PCodeLine *  FindReturn (int procedure, const std::vector<PCodeLine> & lines) const;

    //  The offset of the instruction that has the byte at `offset`, or
    //  `offset` itself for one past the code.
    int   GetInstructionAt (int procedure, int offset) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage
//
//  The segments of a Pascal code file, for the debugger. A segment is
//  identified by its bytes: the interpreter copies them to memory as they
//  are, except in an assembly procedure, whose addresses it relocates. A
//  segment's hash is of its other procedures, so the hash of the bytes in
//  memory equals the hash of the bytes in the file. The file's hash is of
//  its segments' hashes.
//
////////////////////////////////////////////////////////////////////////////////

class PascalCodeImage
{
public:
    static HRESULT  Read (std::span<const Byte> bytes, PascalCodeImage & outImage, std::string & outError);

    //  A segment from its bytes alone, in the file or in memory. The last word
    //  is the segment's number and its procedure count. False when the
    //  procedure dictionary doesn't fit the bytes.
    static bool  TryReadSegment (std::vector<Byte> bytes, PascalCodeSegment & outSegment);

    static bool  IsCodeFile (std::span<const Byte> bytes);

    const PascalCodeFileId                & GetId       () const { return m_id; }

    //  Where the file is, and its date in the directory as Pascal stores it, 0 for
    //  none.
    void                                    SetSource   (const std::string & volume, const std::string & file, Word date = 0);
    Word                                    GetDate     () const { return m_date; }
    const std::vector<PascalCodeSegment>  & GetSegments () const { return m_segments; }

    //  Whether version 1.0 or 1.1 of the Apple /// compiler made the file. Version
    //  1.2 has the number that 1.3 on the Apple II has.
    bool                                    IsApple3    () const { return m_compiler == kApple3Compiler10 || m_compiler == kApple3Compiler11; }
    const PascalCodeSegment               * FindSegment (int number) const;

private:
    static constexpr size_t  kBlockBytes       = 512;
    static constexpr int     kSlots            = 16;
    static constexpr size_t  kNameBytes        = 8;
    static constexpr size_t  kNamesAt          = 0x40;
    static constexpr size_t  kInfoAt           = 0x100;
    static constexpr size_t  kKindsAt          = 0xC0;
    static constexpr int     kCompilerShift    = 5;   // the compiler's number, in the high byte of a segment's information
    static constexpr int     kApple3Compiler10 = 3;
    static constexpr int     kApple3Compiler11 = 4;
    static constexpr size_t  kUnitKind         = 3;   // a unit that isn't linked
    static constexpr size_t  kPCodeTableBytes  = 8;
    static constexpr int     kFirstVariable    = 3;   // a program's first word after INPUT and OUTPUT

    //  The Linker's records, after the segment's code from the next block.
    static constexpr size_t  kRecordBytes     = 16;
    static constexpr size_t  kPublicVariable  = 3;
    static constexpr size_t  kPrivateVariable = 4;
    static constexpr size_t  kLastReference   = 5;          // the kinds up to it have the places after them
    static constexpr size_t  kPlacesPerRecord = 8;
    static constexpr size_t  kMaxGap          = 0xFFFF;     // between the two parts of the system's segment in memory

    static size_t               ReadWord          (std::span<const Byte> bytes, size_t at);
    static PascalCodeProcedure  ReadProcedure     (std::span<const Byte> bytes, int number, size_t pointer);
    static PascalCodeProcedure  ReadTable         (std::span<const Byte> bytes, int number, size_t attributes);
    static void                 JoinSystemSegment (std::vector<PascalCodeSegment> & ioSegments);
    static void                 ReadVariables     (std::span<const Byte> bytes, size_t at, PascalCodeSegment & ioSegment);
    static std::string          ComputeHash       (const PascalCodeSegment & segment);

    PascalCodeFileId                m_id;
    Word                            m_date     = 0;
    int                             m_compiler = 0;
    std::vector<PascalCodeSegment>  m_segments;
};
