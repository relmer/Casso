#include "Pch.h"

#include "Debugger/ProfileTable.h"

#include "Cpu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable::Record
//
//  A cost smaller than its penalties cannot come from the CPU; the base is
//  held at zero rather than wrapping.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTable::Record (
    const DebugAddress  & at,
    Byte                  opcode,
    Byte                  cycles,
    Byte                  penalties)
{
    uint64_t  penaltyCycles = 0;
    uint64_t  baseCycles    = 0;



    if (!m_isOn)
    {
        return;
    }

    if (penalties & Cpu::kPenaltyPageCross)
    {
        ++m_penalties.pageCross;
        ++penaltyCycles;
    }

    if (penalties & Cpu::kPenaltyBranchTaken)
    {
        ++m_penalties.branchTaken;
        ++penaltyCycles;
    }

    if (penalties & Cpu::kPenaltyBranchCross)
    {
        ++m_penalties.branchCross;
        ++penaltyCycles;
    }

    baseCycles = cycles > penaltyCycles ? cycles - penaltyCycles : 0;

    ++m_byOpcode[opcode].count;
    m_byOpcode[opcode].cycles += baseCycles;
    m_byAddress[GetKey (at)]  += cycles;
    m_totalCycles             += cycles;
    ++m_instructions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable::Reset
//
//  Clears the counters and leaves the table on or off as it was.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTable::Reset()
{
    m_byOpcode.assign (kOpcodeCount, OpcodeCounts());
    m_penalties    = PenaltyCycles();
    m_byAddress.clear();
    m_totalCycles  = 0;
    m_instructions = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable::Add
//
////////////////////////////////////////////////////////////////////////////////

void ProfileTable::Add (const ProfileTable & other)
{
    for (size_t i = 0; i < kOpcodeCount; i++)
    {
        m_byOpcode[i].count  += other.m_byOpcode[i].count;
        m_byOpcode[i].cycles += other.m_byOpcode[i].cycles;
    }

    for (const auto & [address, cycles] : other.m_byAddress)
    {
        m_byAddress[address] += cycles;
    }

    m_penalties.pageCross   += other.m_penalties.pageCross;
    m_penalties.branchTaken += other.m_penalties.branchTaken;
    m_penalties.branchCross += other.m_penalties.branchCross;
    m_totalCycles           += other.m_totalCycles;
    m_instructions          += other.m_instructions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable::GetKey
//
//  The space and bank above the address, so an address in the current view
//  is its own key.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ProfileTable::GetKey (const DebugAddress & at)
{
    return ((uint32_t) at.GetSpace() << kSpaceShift) | ((uint32_t) at.GetBank() << kBankShift) | at.GetAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTable::KeyToAddress
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress ProfileTable::KeyToAddress (uint32_t key)
{
    Word  address = (Word) key;
    Byte  bank    = (Byte) (key >> kBankShift);



    switch ((DebugAddressSpace) (key >> kSpaceShift))
    {
    case DebugAddressSpace::Bank:   return DebugAddress::MakeBank (bank, address);
    case DebugAddressSpace::System: return DebugAddress::MakeSystem (address);
    case DebugAddressSpace::Rom:    return DebugAddress::MakeRom (address);
    default:                        return DebugAddress (address);
    }
}




