#pragma once

#include "Debugger/DebugAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable
//
//  The counters behind PROFILE: per opcode the count and the base cycles, the
//  three avoidable penalties by kind, the cycles each address consumed, and
//  the total, each address in its bank on a machine with banks. Each penalty
//  is one cycle the CPU already counted in the instruction's cost, so the
//  base is the cost less one cycle per penalty bit.
//
//  Record counts only while the table is on; a table that is off ignores
//  every instruction it is handed.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileTable
{
public:
    struct OpcodeCounts
    {
        uint64_t  count  = 0;
        uint64_t  cycles = 0;
    };

    struct PenaltyCycles
    {
        uint64_t  pageCross   = 0;
        uint64_t  branchTaken = 0;
        uint64_t  branchCross = 0;
    };

    static constexpr size_t  kOpcodeCount = 256;

    //  The counts in flat arrays, for storing a finished count: about a tenth
    //  the size of the table.
    struct Packed
    {
        std::vector<OpcodeCounts>  byOpcode;
        PenaltyCycles              penalties;
        std::vector<uint32_t>      addresses;         // GetByAddress's keys
        std::vector<uint64_t>      addressCycles;     // one for each of addresses
        uint64_t                   totalCycles  = 0;
        uint64_t                   instructions = 0;

        size_t  GetSize () const;
    };

    void  SetOn  (bool isOn)  { m_isOn = isOn; }
    bool  IsOn   () const     { return m_isOn; }

    void  Record (Word pc, Byte opcode, Byte cycles, Byte penalties) { Record (DebugAddress (pc), opcode, cycles, penalties); }
    void  Record (const DebugAddress & at, Byte opcode, Byte cycles, Byte penalties);
    void  Reset  ();

    //  The key GetByAddress has an address under, the address itself in the
    //  current view, and the address of a key.
    static uint32_t      GetKey       (const DebugAddress & at);
    static DebugAddress  KeyToAddress (uint32_t key);

    //  Another table's counts added to these, as one table of both.
    void    Add  (const ProfileTable & other) { Add (other.Pack()); }
    void    Add  (const Packed & other);
    Packed  Pack () const;

    const OpcodeCounts                           & GetOpcode           (Byte opcode) const { return m_byOpcode[opcode]; }
    const PenaltyCycles                          & GetPenalties        () const            { return m_penalties; }
    const std::unordered_map<uint32_t, uint64_t> & GetByAddress        () const            { return m_byAddress; }
    uint64_t                                       GetTotalCycles      () const            { return m_totalCycles; }
    uint64_t                                       GetInstructionCount () const            { return m_instructions; }

private:
    static constexpr int  kSpaceShift = 24;
    static constexpr int  kBankShift  = 16;

    std::vector<OpcodeCounts>               m_byOpcode     = std::vector<OpcodeCounts> (kOpcodeCount);   // heap: 4 KB in a debugger's frame trips C6262
    PenaltyCycles                           m_penalties;
    std::unordered_map<uint32_t, uint64_t>  m_byAddress;     // by GetKey
    uint64_t                                m_totalCycles  = 0;
    uint64_t                                m_instructions = 0;
    bool                                    m_isOn         = false;
};
