#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace
//
//  The instructions in a CPU trace file, as Casso's --trace switch writes it:
//  every address that ran with each opcode found there, and where each JMP
//  through a pointer and each RTS went.
//
//  The opcode is part of the key because memory changes. An address in the
//  trace can have had some other program at it, and only an instruction with
//  the same opcode as the file being disassembled is evidence about that file.
//
////////////////////////////////////////////////////////////////////////////////

class ExecutionTrace
{
public:
    ExecutionTrace ();

    //  Reads every line. Fails with ERROR_INVALID_DATA when none of them is
    //  a traced instruction.
    HRESULT  Read (std::istream & input);

    bool     DidRun            (Word address, Byte opcode) const { return m_ran[GetIndex (address, opcode)]; }
    bool     DidRunAnyOpcode   (Word address) const              { return m_ranAny[address]; }

    //  Each address a JMP through a pointer or an RTS at `address` went to.
    std::set<Word>  GetDestinations (Word address) const;

private:
    struct Step
    {
        Word  address     = 0;
        Byte  opcode      = 0;
        bool  isInterrupt = false;         // the first instruction of an interrupt handler
    };

    static bool    TryParseLine (const std::string & line, Step & outStep);
    static bool    TryParseHex  (const std::string & line, const char * label, size_t digits, uint32_t & outValue);
    static size_t  GetIndex     (Word address, Byte opcode) { return ((size_t) address << 8) | opcode; }

    static constexpr size_t  kAddresses   = 0x10000;
    static constexpr size_t  kOpcodes     = 0x100;
    static constexpr Byte    kRts         = 0x60;
    static constexpr Byte    kJmpIndirect = 0x6C;
    static constexpr Byte    kJmpIndexed  = 0x7C;

    std::vector<bool>               m_ran;
    std::vector<bool>               m_ranAny;
    std::map<Word, std::set<Word>>  m_destinations;
};
