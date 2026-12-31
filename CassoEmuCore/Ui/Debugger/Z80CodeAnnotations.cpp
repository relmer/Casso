#include "Pch.h"

#include "Ui/Debugger/Z80CodeAnnotations.h"

#include "Debugger/DebugSession.h"
#include "Debugger/SymbolDescriptions.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatRegister
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatRegister (const Z80Registers & registers, const std::string & name)
{
    static constexpr Word  kMostByte = 0xFF;
    Word                   value     = 0;
    bool                   isKnown   = Z80RegisterNames::TryGet (registers, name, value);



    IGNORE_RETURN_VALUE (isKnown, true);

    return std::format ("{:0{}X}", value, (Z80RegisterNames::GetMost (name) > kMostByte) ? 4 : 2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::IsIo
//
//  Whether the address is one of the Apple's switches, and its 6502 address.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CodeAnnotations::IsIo (DebugSession & session, Word address, Word & apple)
{
    return session.GetTarget().TryGet6502Address (address, apple) && session.GetTarget().GetRegion (apple) == MemoryRegion::Io;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::GetIoAction
//
//  What a switch does. The switches have symbols at their 6502 addresses.
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::GetIoAction (DebugSession & session, Word address, bool isWrite)
{
    std::vector<std::string>  names;
    Word                      apple = 0;



    if (!IsIo (session, address, apple))
    {
        return {};
    }

    session.GetSymbols (DebugProcessor::M6502).FindNames (apple, names);

    return SymbolDescriptions::GetAction (SymbolDescriptions::ChooseByDirection (names, isWrite));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::IsWord
//
//  Whether an address and the next one accessed are the two bytes of a word. A
//  block instruction accesses two addresses that can be next to each other, but
//  reads one and writes the other.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CodeAnnotations::IsWord (const Z80InstructionTouches::Result & touches, size_t index)
{
    const std::vector<Z80InstructionTouches::Address>  & all = touches.addresses;



    if (index + 1 >= all.size() || all[index].isRead != all[index + 1].isRead || all[index].isWrite != all[index + 1].isWrite)
    {
        return false;
    }

    return (Word) (all[index].address + 1) == all[index + 1].address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatAddress
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatAddress (DebugSession & session, const Z80InstructionTouches::Address & touched, bool isWord)
{
    std::string  action = GetIoAction (session, touched.address, touched.isWrite);
    Word         apple  = 0;
    Byte         low    = 0;
    Byte         high   = 0;
    bool         isByte = false;



    if (!action.empty())
    {
        return action;
    }

    isByte = !IsIo (session, touched.address, apple) && session.TryPeek (DebugProcessor::Z80, touched.address, low);

    if (!isByte || (isWord && !session.TryPeek (DebugProcessor::Z80, (Word) (touched.address + 1), high)))
    {
        return std::format ("${:04X}", touched.address);
    }

    return isWord ? std::format ("${:04X}={:02X}{:02X}", touched.address, high, low) : std::format ("${:04X}={:02X}", touched.address, low);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::GetAnnotationParts
//
//  The symbol at the address is last, unless the operand is written with it.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot::AnnotationParts Z80CodeAnnotations::GetAnnotationParts (DebugSession & session, const DisassemblyLine & line,
                                                                              const Z80Registers & registers, const Z80InstructionTouches::Result & touches)
{
    DebuggerViewSnapshot::AnnotationParts  parts;
    std::string                            symbol;
    SymbolTableId                          table  = SymbolTableId::Main;
    auto                                   append = [] (std::string & text, const std::string & more) { text += (text.empty() ? "" : " ") + more; };



    for (const Z80InstructionSemantics::Name & each : Z80InstructionSemantics::GetNames (touches.use.readsRegisters))
    {
        append (parts.registers, std::format ("{}={}", each.name, FormatRegister (registers, each.name)));
    }

    for (const auto & [name, bit] : kFlags)
    {
        if ((touches.use.readsFlags & bit) != 0)
        {
            append (parts.flags, std::format ("{}={}", name, (registers.af & bit) != 0 ? 1 : 0));
        }
    }

    for (size_t i = 0; i < touches.addresses.size(); i++)
    {
        const Z80InstructionTouches::Address  & touched = touches.addresses[i];
        bool                                    isWord  = IsWord (touches, i);



        append (parts.operandValue, FormatAddress (session, touched, isWord));

        if (parts.about.empty() && session.GetSymbols (DebugProcessor::Z80).TryFindName (touched.address, symbol, table) && symbol != line.operandSymbol)
        {
            parts.about = symbol;
        }

        i += isWord ? 1 : 0;
    }

    for (const ShadowZ80::Port & port : touches.ports)
    {
        append (parts.operandValue, std::format ("port ${:02X}", port.number));
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatRegisters
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatRegisters (const Z80Registers & before, const Z80InstructionTouches::Result & touches)
{
    uint32_t     written = touches.use.writesRegisters & ~Z80InstructionSemantics::kSP;
    std::string  text;



    for (const Z80InstructionSemantics::Name & each : Z80InstructionSemantics::GetNames (written))
    {
        std::string  value = FormatRegister (touches.after, each.name);



        if ((touches.unknownRegisters & each.bits) != 0)
        {
            text += std::format (" {}=?", each.name);
        }
        else if (value != FormatRegister (before, each.name))
        {
            text += std::format (" {}={}", each.name, value);
        }
    }

    if ((touches.unknownRegisters & Z80InstructionSemantics::kSP) != 0)
    {
        text += " SP=?";
    }
    else if (touches.after.sp != before.sp)
    {
        text += std::format (" SP={:04X}", touches.after.sp);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatWrites
//
//  The two bytes of a word are one value, and a push is the value pushed.
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatWrites (DebugSession & session, const Z80InstructionTouches::Result & touches)
{
    const std::vector<ShadowZ80::Write>  & writes    = touches.writes;
    bool                                   isWord    = writes.size() == 2 && ((Word) (writes[0].address + 1) == writes[1].address || (Word) (writes[1].address + 1) == writes[0].address);
    bool                                   isUnknown = std::ranges::any_of (writes, &ShadowZ80::Write::isUnknown);
    bool                                   isLowNext = isWord && (Word) (writes[1].address + 1) == writes[0].address;
    std::string                            text;



    for (const ShadowZ80::Write & write : writes)
    {
        std::string  action = GetIoAction (session, write.address, true);



        isWord = isWord && action.empty();
        text  += !action.empty() ? " " + action : write.isUnknown ? std::format (" ${:04X}=?", write.address) : std::format (" ${:04X}={:02X}", write.address, write.value);
    }

    if (isWord)
    {
        const ShadowZ80::Write  & low   = writes[isLowNext ? 1 : 0];
        const ShadowZ80::Write  & high  = writes[isLowNext ? 0 : 1];
        std::string               value = isUnknown ? "?" : std::format ("{:02X}{:02X}", high.value, low.value);



        //  PUSH has a register, and a call or an RST doesn't.
        text = !touches.use.usesStack                 ? std::format (" ${:04X}={}", low.address, value)
             : touches.use.readsRegisters != 0        ? std::format (" pushed ${}", value)
             :                                          std::format (" pushed ${} (return address)", value);
    }

    for (const ShadowZ80::Port & port : touches.ports)
    {
        if (port.isWrite)
        {
            text += port.isUnknown ? std::format (" port ${:02X}=?", port.number) : std::format (" port ${:02X}={:02X}", port.number, port.value);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatFlags
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatFlags (Byte before, const Z80InstructionTouches::Result & touches)
{
    Byte         after = (Byte) touches.after.af;
    std::string  text;



    //  POP AF and EX AF,AF' have them in AF.
    if ((touches.use.writesRegisters & Z80InstructionSemantics::kF) != 0)
    {
        return text;
    }

    for (const auto & [name, bit] : kFlags)
    {
        if ((touches.unknownFlags & bit) != 0)
        {
            text += std::format (" {}=?", name);
        }
        else if (((before ^ after) & bit) != 0)
        {
            text += std::format (" {}={}", name, (after & bit) != 0 ? 1 : 0);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::FormatModes
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::FormatModes (const Z80Registers & before, const Z80Registers & after)
{
    std::string  text;



    if (after.interruptMode != before.interruptMode)
    {
        text += std::format (" IM={}", after.interruptMode);
    }

    if (after.iff1 != before.iff1)
    {
        text += std::format (" IFF1={}", after.iff1 ? 1 : 0);
    }

    if (after.iff2 != before.iff2)
    {
        text += std::format (" IFF2={}", after.iff2 ? 1 : 0);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations::GetEffect
//
//  A repeating block instruction runs one time for each repetition, so its next PC
//  is its address until the last one.
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80CodeAnnotations::GetEffect (DebugSession & session, const Z80Registers & registers,
                                           const Z80InstructionTouches::Result & touches, Word next)
{
    static constexpr const char  * kpszHalted = "halted until an interrupt";
    std::string                    text;



    if (registers.isHalted)
    {
        return kpszHalted;
    }

    if (!touches.isKnown)
    {
        return {};
    }

    text += FormatRegisters (registers, touches);
    text += FormatWrites    (session, touches);
    text += FormatFlags     ((Byte) registers.af, touches);
    text += FormatModes     (registers, touches.after);

    if (touches.isPcUnknown)
    {
        text += " PC=?";
    }
    else if (touches.after.pc != next)
    {
        text += std::format (" PC=${:04X}", touches.after.pc);
    }

    if (touches.after.isHalted)
    {
        text += std::string (" ") + kpszHalted;
    }

    text = text.empty() ? text : text.substr (1) + "; ";

    return text + std::format ("{} T-states", touches.tStates);
}
