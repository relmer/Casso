#pragma once

#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"
#include "Z80/Z80InstructionSemantics.h"

class IDebugExpressionContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80
//
//  A CpuZ80 that reads the machine's memory with no access to a device, and lists
//  its writes and port accesses instead of making them.
//
//  A byte with no such read, and every port, has the fill value, and the run is
//  then marked as having an unknown read.
//
////////////////////////////////////////////////////////////////////////////////

class ShadowZ80 : public IZ80Bus
{
public:
    struct Write
    {
        Word  address   = 0;
        Byte  value     = 0;
        bool  isUnknown = false;    // the value depends on an unknown read
    };

    struct Port
    {
        Byte  number    = 0;
        Byte  value     = 0;
        bool  isWrite   = false;
        bool  isUnknown = false;
    };

    ShadowZ80 (const IDebugExpressionContext & memory, Byte fill);

    //  One instruction from these registers. Returns its T-states.
    uint32_t                    Run            (const Z80Registers & registers);

    Z80Registers                GetRegisters   () const { return m_cpu.GetRegisters(); }
    const std::vector<Word>   & GetReads       () const { return m_reads; }
    const std::vector<Write>  & GetWrites      () const { return m_writes; }
    const std::vector<Port>   & GetPorts       () const { return m_ports; }
    bool                        HasUnknownRead () const { return m_hasUnknownRead; }

    // IZ80Bus
    Byte  ReadMemory           (Word address) override;
    void  WriteMemory          (Word address, Byte value) override;
    Byte  PeekMemory           (Word address) override;
    Byte  ReadPort             (Word port) override;
    void  WritePort            (Word port, Byte value) override;
    Byte  AcknowledgeInterrupt () override { return m_fill; }

private:
    const IDebugExpressionContext  & m_memory;
    CpuZ80                           m_cpu            { *this };
    std::vector<Word>                m_reads;
    std::vector<Write>               m_writes;
    std::vector<Port>                m_ports;
    Byte                             m_fill           = 0;
    bool                             m_hasUnknownRead = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches
//
//  What a Z80 instruction reads and writes, as InstructionTouches is for the
//  6502. The registers and flags are the instruction's from
//  Z80InstructionSemantics. The addresses, the ports, and the values after it are
//  from one run on a ShadowZ80.
//
////////////////////////////////////////////////////////////////////////////////

class Z80InstructionTouches
{
public:
    struct Address
    {
        Word  address = 0;
        bool  isRead  = false;
        bool  isWrite = false;
    };

    struct Result
    {
        //  False where the instruction's bytes can't be read. The rest is empty.
        bool                           isKnown = false;
        Z80InstructionSemantics::Use   use;

        //  The operand's, in the order accessed. Empty for a push, a pop, a
        //  call, or a return.
        std::vector<Address>           addresses;

        Z80Registers                   after;
        std::vector<ShadowZ80::Write>  writes;
        std::vector<ShadowZ80::Port>   ports;
        uint32_t                       tStates          = 0;

        //  What depends on an unknown read.
        uint32_t                       unknownRegisters = 0;
        Byte                           unknownFlags     = 0;
        bool                           isPcUnknown      = false;
    };

    //  Everything the instruction at `pc` touches with these registers. A line
    //  other than the PC's has the same ones.
    static Result    Find               (const IDebugExpressionContext & memory, const Z80Registers & registers, Word pc);

    //  The registers of Z80InstructionSemantics that differ.
    static uint32_t  GetDifferent       (const Z80Registers & left, const Z80Registers & right);

private:
    static void      AddAddresses       (const ShadowZ80 & run, size_t length, Result & result);
    static void      AddAddress         (std::vector<Address> & addresses, Word address, bool isWrite);
    static void      MarkUnknown        (const ShadowZ80 & other, Result & result);
};
