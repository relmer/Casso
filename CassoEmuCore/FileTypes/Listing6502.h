#pragma once

#include "Pch.h"

#include "Disassembler.h"
#include "FileTypes/CodeTracer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502
//
//  A 6502 or 65C02 program as a listing: code found by following it from its
//  start, labels at the addresses in the program its code refers to, and
//  the rest as data. A file has no relocations to distinguish an address
//  from a number, so the signs that bytes decoded on trial are data are
//  weaker than for an OMF segment: a BRK or an opcode the processor doesn't have, an
//  undocumented one, a branch out of the program, or a JSR or JMP outside
//  it that isn't to the ROM, I/O, page 3 or the ProDOS global page, or to
//  an address with a name.
//
//  After a JSR to the ProDOS MLI, the call number and the parameter list's
//  address are data. Text is ASC, between double quotes with the high bit
//  set and single quotes without, as Merlin writes it.
//
////////////////////////////////////////////////////////////////////////////////

class Listing6502
{
public:
    static void  List (std::span<const Byte>                  bytes,
                       Word                                   origin,
                       const Microcode                      * instructionSet,
                       const DisassemblyContext             & options,
                       std::vector<DisassembledInstruction> & outLines,
                       std::map<Word, std::string>          & outLabels);

private:
    struct State
    {
        std::span<const Byte>                   bytes;
        Word                                    origin         = 0;
        const Microcode                       * instructionSet = nullptr;
        const DisassemblyContext              * options        = nullptr;
        std::map<uint32_t, CodeWidths>          code;       // each instruction's address
        std::set<uint32_t>                      mliCalls;   // each MLI call number's address
        std::map<uint32_t, uint32_t>            skipped;    // bytes a branch goes past, by start, to the branch target
        std::map<uint32_t, std::string>         labels;
        std::vector<DisassembledInstruction>    lines;
    };

    static void      FindCode     (State & state);
    static void      Walk         (State & state);
    static void      AddMliCall   (State & state, uint32_t & ioAddress);
    static void      AddSkipped   (State & state, uint32_t & ioAddress);
    static void      ApplyLabel   (const State & state, DisassembledInstruction & ioLine);
    static uint32_t  GetDataLimit (const State & state, uint32_t address);
};
