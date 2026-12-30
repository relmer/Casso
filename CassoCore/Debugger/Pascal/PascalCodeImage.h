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
    int                               number = 0;
    std::string                       name;
    std::vector<Byte>                 bytes;
    std::vector<PascalCodeProcedure>  procedures;    // procedure n at n - 1
    std::string                       hash;          // of its p-code procedures

    const PascalCodeProcedure *  FindProcedure (int procedure) const;

    //  The instructions of a procedure, with their offsets from its first.
    //  None for an assembly or damaged procedure.
    void  GetInstructions (int procedure, std::vector<PCodeLine> & outLines) const;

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
    void                                    SetSource   (const std::string & volume, const std::string & file);
    const std::vector<PascalCodeSegment>  & GetSegments () const { return m_segments; }
    const PascalCodeSegment               * FindSegment (int number) const;

private:
    static constexpr size_t  kBlockBytes      = 512;
    static constexpr int     kSlots           = 16;
    static constexpr size_t  kNameBytes       = 8;
    static constexpr size_t  kNamesAt         = 0x40;
    static constexpr size_t  kInfoAt          = 0x100;
    static constexpr size_t  kPCodeTableBytes = 8;

    static size_t               ReadWord      (std::span<const Byte> bytes, size_t at);
    static PascalCodeProcedure  ReadProcedure (std::span<const Byte> bytes, int number, size_t pointer);
    static std::string          ComputeHash   (const PascalCodeSegment & segment);

    PascalCodeFileId                m_id;
    std::vector<PascalCodeSegment>  m_segments;
};
