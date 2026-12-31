#include "Pch.h"

#include "Ui/Debugger/Z80InstructionTouches.h"

#include "Debugger/IDebugExpressionContext.h"
#include "Z80/Z80Disassembler.h"





//  Between these fills every bit is both 0 and 1, so anything that depends on an
//  unknown byte comes out different. The last one is the only one with odd
//  parity.
static constexpr Byte  s_kFills[] = { 0x00, 0xFF, 0x55, 0xAA, 0x01 };





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::ShadowZ80
//
////////////////////////////////////////////////////////////////////////////////

ShadowZ80::ShadowZ80 (const IDebugExpressionContext & memory, Byte fill) :
    m_memory (memory),
    m_fill   (fill)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::Run
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ShadowZ80::Run (const Z80Registers & registers)
{
    uint32_t  tStates = 0;
    HRESULT   hr      = S_OK;



    m_cpu.SetRegisters (registers);

    hr = m_cpu.Step (tStates);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return tStates;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::ReadMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte ShadowZ80::ReadMemory (Word address)
{
    m_reads.push_back (address);

    return PeekMemory (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::WriteMemory
//
////////////////////////////////////////////////////////////////////////////////

void ShadowZ80::WriteMemory (Word address, Byte value)
{
    m_writes.push_back ({ address, value });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::PeekMemory
//
//  No instruction writes an address two times, so the first write is the byte's.
//
////////////////////////////////////////////////////////////////////////////////

Byte ShadowZ80::PeekMemory (Word address)
{
    Byte  value = 0;



    for (const Write & write : m_writes)
    {
        if (write.address == address)
        {
            return write.value;
        }
    }

    if (m_memory.TryPeek (address, value) || m_memory.TryPeekIo (address, value))
    {
        return value;
    }

    m_hasUnknownRead = true;
    return m_fill;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::ReadPort
//
//  A read of a port can change the device, so the value is always unknown.
//
////////////////////////////////////////////////////////////////////////////////

Byte ShadowZ80::ReadPort (Word port)
{
    m_hasUnknownRead = true;
    m_ports.push_back ({ (Byte) port, m_fill, false, true });

    return m_fill;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowZ80::WritePort
//
////////////////////////////////////////////////////////////////////////////////

void ShadowZ80::WritePort (Word port, Byte value)
{
    m_ports.push_back ({ (Byte) port, value, true });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches::Find
//
//  With an unknown read, the instruction is run again with each other fill, and
//  whatever comes out different is unknown.
//
////////////////////////////////////////////////////////////////////////////////

Z80InstructionTouches::Result Z80InstructionTouches::Find (const IDebugExpressionContext & memory, const Z80Registers & registers, Word pc)
{
    std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes  = {};
    size_t                                                   count  = 0;
    size_t                                                   length = 0;
    Z80Registers                                             before = registers;
    ShadowZ80                                                first (memory, s_kFills[0]);
    Result                                                   result;



    while (count < bytes.size() && memory.TryPeek ((Word) (pc + count), bytes[count]))
    {
        count++;
    }

    length = Z80Disassembler::GetLength (std::span<const Byte> (bytes.data(), count));

    if (length == 0)
    {
        return result;
    }

    before.pc       = pc;
    before.isHalted = false;

    result.isKnown  = true;
    result.use      = Z80InstructionSemantics::Find (std::span<const Byte> (bytes.data(), length));
    result.tStates  = first.Run (before);
    result.after    = first.GetRegisters();
    result.writes   = first.GetWrites();
    result.ports    = first.GetPorts();

    if (!result.use.usesStack)
    {
        AddAddresses (first, length, result);
    }

    for (size_t i = 1; first.HasUnknownRead() && i < std::size (s_kFills); i++)
    {
        ShadowZ80  other (memory, s_kFills[i]);



        (void) other.Run (before);
        MarkUnknown (other, result);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches::AddAddresses
//
//  The first reads are the instruction's bytes.
//
////////////////////////////////////////////////////////////////////////////////

void Z80InstructionTouches::AddAddresses (const ShadowZ80 & run, size_t length, Result & result)
{
    const std::vector<Word>  & reads = run.GetReads();



    for (size_t i = length; i < reads.size(); i++)
    {
        AddAddress (result.addresses, reads[i], false);
    }

    for (const ShadowZ80::Write & write : run.GetWrites())
    {
        AddAddress (result.addresses, write.address, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches::AddAddress
//
////////////////////////////////////////////////////////////////////////////////

void Z80InstructionTouches::AddAddress (std::vector<Address> & addresses, Word address, bool isWrite)
{
    auto  at = std::ranges::find (addresses, address, &Address::address);



    if (at == addresses.end())
    {
        at = addresses.insert (at, { address });
    }

    at->isRead  = at->isRead  || !isWrite;
    at->isWrite = at->isWrite || isWrite;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches::GetDifferent
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Z80InstructionTouches::GetDifferent (const Z80Registers & left, const Z80Registers & right)
{
    using  Set   = Z80InstructionSemantics;
    auto   halves = [] (Word a, Word b, uint32_t high, uint32_t low)
    {
        Word  changed = (Word) (a ^ b);



        return ((changed & 0xFF00) != 0 ? high : 0) | ((changed & 0x00FF) != 0 ? low : 0);
    };



    return halves (left.af, right.af, Set::kA, Set::kF) |
           halves (left.bc, right.bc, Set::kB, Set::kC) |
           halves (left.de, right.de, Set::kD, Set::kE) |
           halves (left.hl, right.hl, Set::kH, Set::kL) |
           (left.ix    != right.ix    ? Set::kIX    : 0) |
           (left.iy    != right.iy    ? Set::kIY    : 0) |
           (left.sp    != right.sp    ? Set::kSP    : 0) |
           (left.i     != right.i     ? Set::kI     : 0) |
           (left.r     != right.r     ? Set::kR     : 0) |
           (left.afAlt != right.afAlt ? Set::kAfAlt : 0) |
           ((left.bcAlt != right.bcAlt || left.deAlt != right.deAlt || left.hlAlt != right.hlAlt) ? Set::kOtherAlt : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80InstructionTouches::MarkUnknown
//
////////////////////////////////////////////////////////////////////////////////

void Z80InstructionTouches::MarkUnknown (const ShadowZ80 & other, Result & result)
{
    Z80Registers                           after     = other.GetRegisters();
    const std::vector<ShadowZ80::Write>  & writes    = other.GetWrites();
    const std::vector<ShadowZ80::Port>   & ports     = other.GetPorts();
    bool                                   isAligned = writes.size() == result.writes.size();



    result.unknownRegisters |= GetDifferent (result.after, after);
    result.unknownFlags      = (Byte) (result.unknownFlags | ((result.after.af ^ after.af) & Z80InstructionSemantics::kNamedFlags));
    result.isPcUnknown       = result.isPcUnknown || result.after.pc != after.pc;

    for (size_t i = 0; isAligned && i < writes.size(); i++)
    {
        isAligned = writes[i].address == result.writes[i].address;
    }

    for (size_t i = 0; i < result.writes.size(); i++)
    {
        result.writes[i].isUnknown = result.writes[i].isUnknown || !isAligned || result.writes[i].value != writes[i].value;
    }

    for (size_t i = 0; i < (std::min) (ports.size(), result.ports.size()); i++)
    {
        result.ports[i].isUnknown = result.ports[i].isUnknown || result.ports[i].value != ports[i].value;
    }
}
