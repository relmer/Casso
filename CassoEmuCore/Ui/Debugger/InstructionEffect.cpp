#include "Pch.h"

#include "Ui/Debugger/InstructionEffect.h"
#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::ShadowCpu
//
////////////////////////////////////////////////////////////////////////////////

ShadowCpu::ShadowCpu (
    const IDebugExpressionContext  & memory,
    const Microcode                * instructionSet) :
    m_memory (&memory)
{
    m_isUnusedSkipped = true;

    if (instructionSet != nullptr)
    {
        AdoptInstructionSet (instructionSet);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::AdoptInstructionSet
//
//  Every row of the machine's set, its register pointers moved from the
//  machine CPU's registers to this one's. Opcodes the 6502 and the 65C02
//  share indicate which pointer is which: LDA, LDX and LDY immediate load A,
//  X and Y, TXS stores S, and PHP pushes P.
//
////////////////////////////////////////////////////////////////////////////////

void ShadowCpu::AdoptInstructionSet (const Microcode * source)
{
    constexpr size_t  kOpcodeCount  = 256;
    constexpr Byte    kLdaImmediate = 0xA9;
    constexpr Byte    kLdxImmediate = 0xA2;
    constexpr Byte    kLdyImmediate = 0xA0;
    constexpr Byte    kTxs          = 0x9A;
    constexpr Byte    kPhp          = 0x08;
    const Byte      * from[]        = { source[kLdaImmediate].pDestinationRegister,
                                        source[kLdxImmediate].pDestinationRegister,
                                        source[kLdyImmediate].pDestinationRegister,
                                        source[kTxs].pDestinationRegister,
                                        source[kPhp].pSourceRegister };
    Byte            * to[]          = { &A, &X, &Y, &SP, &status.status };
    auto              map           = [&from, &to] (const Byte * which) -> Byte *
    {
        for (size_t i = 0; i < std::size (from); i++)
        {
            if (which != nullptr && which == from[i])
            {
                return to[i];
            }
        }

        return nullptr;
    };



    for (size_t opcode = 0; opcode < kOpcodeCount; opcode++)
    {
        instructionSet[opcode]                      = source[opcode];
        instructionSet[opcode].pSourceRegister      = map (source[opcode].pSourceRegister);
        instructionSet[opcode].pDestinationRegister = map (source[opcode].pDestinationRegister);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::GetRegisterName
//
//  A pointer into this CPU's own register file, as a letter.
//
////////////////////////////////////////////////////////////////////////////////

const char * ShadowCpu::GetRegisterName (const Byte * which) const
{
    if (which == &A)  { return "A"; }
    if (which == &X)  { return "X"; }
    if (which == &Y)  { return "Y"; }
    if (which == &SP) { return "S"; }
    if (which == &status.status) { return "P"; }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::GetSourceRegister
//
////////////////////////////////////////////////////////////////////////////////

const char * ShadowCpu::GetSourceRegister (Byte opcode) const
{
    return GetRegisterName (GetMicrocode (opcode).pSourceRegister);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::GetDestinationRegister
//
////////////////////////////////////////////////////////////////////////////////

const char * ShadowCpu::GetDestinationRegister (Byte opcode) const
{
    return GetRegisterName (GetMicrocode (opcode).pDestinationRegister);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::SetExtendedAccess
//
////////////////////////////////////////////////////////////////////////////////

void ShadowCpu::SetExtendedAccess (std::optional<Byte> value)
{
    m_extendedValue         = value;
    m_hasExtendedAddressing = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::ResolveExtendedIndirect
//
//  The core calls this with the address the pointer and index produced,
//  before the access to it.
//
////////////////////////////////////////////////////////////////////////////////

void ShadowCpu::ResolveExtendedIndirect (Byte pointerHigh, Word effectiveAddress)
{
    UNREFERENCED_PARAMETER (pointerHigh);

    m_extendedAddress  = effectiveAddress;
    m_isExtendedAccess = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::WriteByte
//
////////////////////////////////////////////////////////////////////////////////

void ShadowCpu::WriteByte (Word address, Byte value)
{
    m_writes.push_back (Write { address, value, false, m_extendedAddress == address });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::WriteWord
//
////////////////////////////////////////////////////////////////////////////////

void ShadowCpu::WriteWord (Word address, Word value)
{
    WriteByte (address,              (Byte) (value & 0xFF));
    WriteByte ((Word) (address + 1), (Byte) (value >> 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::ReadByteSlow
//
//  A byte this instruction already wrote reads back as written, so an
//  instruction that writes and reads the same address within itself sees its
//  own value rather than the machine's. A $C000-$C0FF byte comes from the
//  switch's side-effect-free peek; a byte with no peek is the run's fill
//  value.
//
////////////////////////////////////////////////////////////////////////////////

Byte ShadowCpu::ReadByteSlow (Word address)
{
    Byte  value = 0;



    m_reads.push_back (address);

    for (auto it = m_writes.rbegin(); it != m_writes.rend(); ++it)
    {
        if (it->address == address)
        {
            return it->value;
        }
    }

    //  An access through an extension byte reads the other bank's byte.
    if (m_extendedAddress == address)
    {
        m_hasUnknownRead = m_hasUnknownRead || !m_extendedValue.has_value();

        return m_extendedValue.value_or (m_unknownValue);
    }

    if (m_memory != nullptr && (m_memory->TryPeek (address, value) || m_memory->TryPeekIo (address, value)))
    {
        return value;
    }

    m_hasUnknownRead = true;

    return m_unknownValue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShadowCpu::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word ShadowCpu::ReadWord (Word address)
{
    Byte  low  = ReadByteSlow (address);
    Byte  high = ReadByteSlow ((Word) (address + 1));



    return (Word) ((high << 8) | low);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionEffect::GetFlagChanges
//
//  Only the bits that moved, each as the value it takes, and the bits an
//  unknown read feeds as "?". A flag the instruction does not change is
//  left out.
//
////////////////////////////////////////////////////////////////////////////////

std::string InstructionEffect::GetFlagChanges (Byte before, Byte after, Byte unknown)
{
    static constexpr char  kFlagLetters[] = { 'C', 'Z', 'I', 'D', 'B', '-', 'V', 'N' };
    std::string            text;



    for (int bit = 0; bit < 8; bit++)
    {
        Byte  mask = (Byte) (1u << bit);

        if (kFlagLetters[bit] == '-')
        {
            continue;
        }

        if ((unknown & mask) != 0)
        {
            text += std::format (" {}=?", kFlagLetters[bit]);
        }
        else if (((before ^ after) & mask) != 0)
        {
            text += std::format (" {}={}", kFlagLetters[bit], (after & mask) ? 1 : 0);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionEffect::IsPushedByte
//
//  Whether a write landed in the stack bytes between the pointer before and
//  after: the ones a push filled.
//
////////////////////////////////////////////////////////////////////////////////

bool InstructionEffect::IsPushedByte (Byte spBefore, Byte spAfter, Word address)
{
    Byte  count = (Byte) (spBefore - spAfter);
    Byte  depth = (Byte) (spBefore - (Byte) address);



    return (address >> 8) == kStackPage && depth < count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionEffect::GetPush
//
//  A push of one to three bytes as the value pushed, read in the order the
//  CPU wrote it: `pushed $41` for PHA or PHP, `pushed $DD97 (returns to
//  $DD98)` for JSR, whose two bytes are the return address less one, and
//  `pushed $0302 and $30` for BRK or an interrupt. Empty when the pointer
//  did not drop or a byte it passed was not written.
//
////////////////////////////////////////////////////////////////////////////////

std::string InstructionEffect::GetPush (Byte spBefore, Byte spAfter, const std::vector<ShadowCpu::Write> & writes)
{
    static constexpr Byte  kMaxPush        = 3;
    Byte                   count           = (Byte) (spBefore - spAfter);
    Byte                   bytes[kMaxPush] = {};
    Word                   word            = 0;



    if (count == 0 || count > kMaxPush)
    {
        return std::string();
    }

    for (Byte i = 0; i < count; i++)
    {
        Word  address = (Word) ((kStackPage << 8) | (Byte) (spBefore - i));
        auto  it      = std::find_if (writes.rbegin(), writes.rend(),
                                      [address] (const ShadowCpu::Write & write) { return write.address == address; });



        if (it == writes.rend())
        {
            return std::string();
        }

        bytes[i] = it->value;
    }

    if (count == 1)
    {
        return std::format (" pushed ${:02X}", bytes[0]);
    }

    word = (Word) ((bytes[0] << 8) | bytes[1]);

    if (count == 2)
    {
        return std::format (" pushed ${:04X} (returns to ${:04X})", word, (Word) (word + 1));
    }

    return std::format (" pushed ${:04X} and ${:02X}", word, bytes[2]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionEffect::Format
//
//  The registers, writes and flags that differ, from a run the caller
//  already made, with what an unknown read feeds as "?".
//
////////////////////////////////////////////////////////////////////////////////

std::string InstructionEffect::Format (const Cpu6502Registers              & before,
                                       const Cpu6502Registers              & after,
                                       const std::vector<ShadowCpu::Write> & writes,
                                       Word                                  next,
                                       const WriteText                     & describeWrite,
                                       const Unknowns                      & unknowns)
{
    std::string  text;
    std::string  pushed = GetPush (before.sp, after.sp, writes);



    if      (unknowns.a)              { text += " A=?"; }
    else if (after.a  != before.a)    { text += std::format (" A={:02X}", after.a);  }

    if      (unknowns.x)              { text += " X=?"; }
    else if (after.x  != before.x)    { text += std::format (" X={:02X}", after.x);  }

    if      (unknowns.y)              { text += " Y=?"; }
    else if (after.y  != before.y)    { text += std::format (" Y={:02X}", after.y);  }

    if      (unknowns.s)              { text += " S=?"; }
    else if (after.sp != before.sp)   { text += std::format (" S={:02X}", after.sp); }

    text += pushed;

    for (const ShadowCpu::Write & write : writes)
    {
        std::string  what = describeWrite ? describeWrite (write) : std::string();



        if (!pushed.empty() && IsPushedByte (before.sp, after.sp, write.address))
        {
            continue;
        }

        if (!what.empty())
        {
            text += " " + what;
        }
        else if (write.isUnknown)
        {
            text += std::format (" ${:04X}=?", write.address);
        }
        else
        {
            text += std::format (" ${:04X}={:02X}", write.address, write.value);
        }
    }

    text += GetFlagChanges (before.p, after.p, unknowns.flags);

    //  A PC that merely walked past the instruction is where anyone would
    //  expect it; a branch taken, a jump, a call or a return is not.
    if (unknowns.pc)
    {
        text += " PC=?";
    }
    else if (after.pc != next)
    {
        text += std::format (" PC=${:04X}", after.pc);
    }

    return text.empty() ? text : text.substr (1);
}
