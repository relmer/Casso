#include "Pch.h"

#include "Debugger/Handlers/RegisterHandlers.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CSoftRegisters.h"
#include "Debugger/DebugSession.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget & target = session.GetTarget();



    switch (command.verb)
    {
    case DebugVerb::ShowRegisters: ShowRegisters (session, command.text, reply);  return true;
    case DebugVerb::SetRegister:   SetRegister   (session, command, reply);       return true;
    case DebugVerb::SetFlag:       ChangeFlag    (target, command, true,  reply); return true;
    case DebugVerb::ClearFlag:     ChangeFlag    (target, command, false, reply); return true;
    case DebugVerb::PopStack:      Pop           (target, false, reply);          return true;
    case DebugVerb::PopStackWord:  Pop           (target, true,  reply);          return true;
    case DebugVerb::PushStack:     Push          (target, command, reply);        return true;
    case DebugVerb::ShowStack:     reply.data = MakeStackData (target);           return true;
    default:                                                                      return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::MakeStackData
//
//  The stack pointer and the bytes above it, from $01FF down to SP+1.
//
////////////////////////////////////////////////////////////////////////////////

StackData RegisterHandlers::MakeStackData (IDebugTarget & target)
{
    Cpu6502Registers  registers = target.GetRegisters();
    StackData         data;



    data.sp = registers.sp;

    for (int offset = kStackTop; offset > registers.sp; --offset)
    {
        data.entries.push_back ({ (Word) (kStackPage + offset), PeekStack (target, (Byte) offset) });
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::ShowRegisters
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::ShowRegisters (DebugSession & session, const std::string & only, Reply & reply)
{
    IDebugTarget  & target = session.GetTarget();
    CRegister       soft;
    RegistersData   data;



    if (!only.empty() && !IsCpuRegister (only) && !IsMachineRegister (target, only) && !CRegisterMap::TryParseName (only, soft))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        std::format ("{} is not a register. The registers are {}.", only, FormatRegisterNames (target)));
        return;
    }

    data = MakeRegistersData (target, target.GetRegisters(), only);

    if (only.empty())
    {
        AddSoftRegisters (session, data);
    }

    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::MakeRegistersData
//
//  The CPU's registers and the machine's, for the register commands'
//  replies.
//
////////////////////////////////////////////////////////////////////////////////

RegistersData RegisterHandlers::MakeRegistersData (const IDebugTarget & target, const Cpu6502Registers & registers, const std::string & only)
{
    RegistersData  data = { registers, only };



    target.GetMachineRegisters (data.machine);
    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::SetRegister
//
//  A, X, Y and P take a byte. S takes a byte, or a stack address $0100-$01FF
//  whose low byte is the pointer. PC takes a word. The machine's registers,
//  as the Apple ///'s E, B and Z, take a byte. RC0-RC31 and RS0-RS15 are
//  registers while llvm-mos debug info is loaded. The reply has the
//  registers as they now are.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::SetRegister (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    static constexpr Word  kStackLast = 0x01FF;
    IDebugTarget         & target     = session.GetTarget();
    Cpu6502Registers       registers  = target.GetRegisters();
    CRegister              soft;
    Word                   value      = command.a1;
    bool                   isStack    = command.text == "S";
    bool                   isByte     = command.text != "PC";
    bool                   isStackAddress = isStack && value >= kStackPage && value <= kStackLast;



    if (CRegisterMap::TryParseName (command.text, soft))
    {
        SetSoftRegister (session, soft, command, reply);
        return;
    }

    if (!IsCpuRegister (command.text))
    {
        SetMachineRegister (target, command, reply);
        return;
    }

    if (isByte && value > kMaxByte && !isStackAddress)
    {
        reply.SetError (CommandStatus::Error, "value out of range",
                        isStack ? std::string ("S takes a byte, $00-$FF, or a stack address $0100-$01FF.")
                                : std::format ("{} takes a byte, $00-$FF.", command.text));
        return;
    }

    if      (command.text == "A")  { registers.a  = (Byte) value; }
    else if (command.text == "X")  { registers.x  = (Byte) value; }
    else if (command.text == "Y")  { registers.y  = (Byte) value; }
    else if (command.text == "P")  { registers.p  = (Byte) value; }
    else if (command.text == "S")  { registers.sp = (Byte) value; }
    else                           { registers.pc = value; }

    target.SetRegisters (registers);
    reply.data = MakeRegistersData (target, registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::SetMachineRegister
//
//  A register outside the CPU, set through the target, which maps memory
//  again for a new environment register.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::SetMachineRegister (IDebugTarget & target, const DebugCommand & command, Reply & reply)
{
    bool  isSet = false;



    if (!IsMachineRegister (target, command.text))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        std::format ("{} is not a register. The registers are {}.", command.text, FormatRegisterNames (target)));
        return;
    }

    if (command.a1 > kMaxByte)
    {
        reply.SetError (CommandStatus::Error, "value out of range", std::format ("{} takes a byte, $00-$FF.", command.text));
        return;
    }

    isSet = target.TrySetMachineRegister (command.text, (Byte) command.a1);

    if (!isSet)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("{} could not be set.", command.text));
        return;
    }

    reply.data = MakeRegistersData (target, target.GetRegisters());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::IsCpuRegister
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterHandlers::IsCpuRegister (const std::string & name)
{
    static constexpr std::string_view  kNames[] = { "A", "X", "Y", "P", "S", "PC" };



    return std::ranges::find (kNames, name) != std::end (kNames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::IsMachineRegister
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterHandlers::IsMachineRegister (const IDebugTarget & target, const std::string & name)
{
    std::vector<DebugMachineRegister>  registers;



    target.GetMachineRegisters (registers);
    return std::ranges::any_of (registers, [&] (const DebugMachineRegister & machine) { return machine.name == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::FormatRegisterNames
//
//  `A, X, Y, P, S, and PC`, with the machine's registers after PC.
//
////////////////////////////////////////////////////////////////////////////////

std::string RegisterHandlers::FormatRegisterNames (const IDebugTarget & target)
{
    std::vector<DebugMachineRegister>  machine;
    std::vector<std::string>           names = { "A", "X", "Y", "P", "S", "PC" };
    std::string                        text;



    target.GetMachineRegisters (machine);

    for (const DebugMachineRegister & reg : machine)
    {
        names.push_back (reg.name);
    }

    for (size_t i = 0; i < names.size(); i++)
    {
        text += (i == 0) ? "" : (i + 1 == names.size()) ? ", and " : ", ";
        text += names[i];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::SetSoftRegister
//
//  An RC register takes a byte and an RS register a word, written to the zero
//  page. Without llvm-mos debug info they are not registers.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::SetSoftRegister (DebugSession & session, const CRegister & reg, const DebugCommand & command, Reply & reply)
{
    std::shared_ptr<const CDebugInfo>  info      = session.GetFiles().GetCDebugInfo();
    bool                               isWord    = reg.kind == CRegisterKind::Rs;
    RegistersData                      data;
    Word                               address   = 0;
    bool                               isWritten = false;



    if (info == nullptr)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        std::format ("{} is not a register. The registers are A, X, Y, P, S, and PC.", command.text));
        return;
    }

    if (!isWord && command.a1 > kMaxByte)
    {
        reply.SetError (CommandStatus::Error, "value out of range", std::format ("{} takes a byte, $00-$FF.", command.text));
        return;
    }

    info->registerMap.TryGetAddress (reg, address);
    isWritten = CSoftRegisters::TryWriteRegister (session.GetTarget(), info->registerMap, reg, command.a1);

    if (!isWritten)
    {
        reply.SetError (CommandStatus::Error, "write failed", std::format ("{} is at ${:04X}, which can't be written.", command.text, address));
        return;
    }

    data.registers = session.GetTarget().GetRegisters();
    data.only      = command.text;
    AddSoftRegisters (session, data);
    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::AddSoftRegisters
//
//  RC0-RC31 as they are, while llvm-mos debug info is loaded and the zero
//  page can be read.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::AddSoftRegisters (DebugSession & session, RegistersData & data)
{
    std::shared_ptr<const CDebugInfo>  info  = session.GetFiles().GetCDebugInfo();
    CSoftRegisters::Bytes              bytes = {};



    if (info != nullptr && CSoftRegisters::TryRead (session.GetTarget(), info->registerMap, bytes))
    {
        data.softRegisters = bytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::ChangeFlag
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::ChangeFlag (IDebugTarget & target, const DebugCommand & command, bool isSet, Reply & reply)
{
    Cpu6502Registers  registers = target.GetRegisters();
    Byte              bit       = 0;



    if (command.text.size() != 1 || !TryGetFlagBit (command.text[0], bit))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "A flag is one of C, Z, I, D, B, R, V, or N.");
        return;
    }

    registers.p = isSet ? (Byte) (registers.p | bit) : (Byte) (registers.p & ~bit);
    target.SetRegisters (registers);
    reply.data = MakeRegistersData (target, registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::Pop
//
//  POP pulls a byte into A. PPOP pulls a word into PC as it is on the stack,
//  without the increment RTS applies.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::Pop (IDebugTarget & target, bool isWord, Reply & reply)
{
    static constexpr int  kByteBits  = 8;
    Cpu6502Registers      registers  = target.GetRegisters();
    Byte                  low        = 0;
    Byte                  high       = 0;



    if (isWord)
    {
        low  = PeekStack (target, (Byte) (registers.sp + 1));
        high = PeekStack (target, (Byte) (registers.sp + 2));
        registers.sp = (Byte) (registers.sp + 2);
        registers.pc = (Word) (low | (high << kByteBits));
    }
    else
    {
        registers.sp = (Byte) (registers.sp + 1);
        registers.a  = PeekStack (target, registers.sp);
    }

    target.SetRegisters (registers);
    reply.data = MakeRegistersData (target, registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::Push
//
//  Each byte goes to $0100+SP, and SP moves down, as PHA does.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterHandlers::Push (IDebugTarget & target, const DebugCommand & command, Reply & reply)
{
    Cpu6502Registers  registers = target.GetRegisters();



    if (command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PUSH takes one or more bytes.");
        return;
    }

    for (Byte value : command.values)
    {
        target.TryPoke ((Word) (kStackPage + registers.sp), value);
        registers.sp = (Byte) (registers.sp - 1);
    }

    target.SetRegisters (registers);
    reply.data = MakeStackData (target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::TryGetFlagBit
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterHandlers::TryGetFlagBit (char letter, Byte & bit)
{
    static constexpr std::string_view  kLetters = "CZIDBRVN";
    size_t                             index    = kLetters.find (letter);



    if (index == std::string_view::npos)
    {
        return false;
    }

    bit = (Byte) (1 << index);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers::PeekStack
//
////////////////////////////////////////////////////////////////////////////////

Byte RegisterHandlers::PeekStack (IDebugTarget & target, Byte sp)
{
    Byte  value = 0;



    target.TryPeek ((Word) (kStackPage + sp), value);
    return value;
}
