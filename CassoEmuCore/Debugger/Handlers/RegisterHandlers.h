#pragma once

#include "Debugger/IDebugCommandHandler.h"

class IDebugTarget;
struct CRegister;





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterHandlers
//
//  R and REGISTER, the flag commands, the stack commands POP, PPOP and PUSH,
//  and STACK.
//
////////////////////////////////////////////////////////////////////////////////

class RegisterHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    static StackData      MakeStackData     (IDebugTarget & target);
    static StackData      MakeZ80StackData  (IDebugTarget & target);
    static RegistersData  MakeRegistersData (const IDebugTarget & target, const Cpu6502Registers & registers, const std::string & only = std::string());

private:
    static constexpr Word  kStackPage = 0x0100;
    static constexpr Byte  kStackTop  = 0xFF;
    static constexpr Word  kMaxByte   = 0xFF;

    //  How many words of the Z80's stack STACK lists. It has no fixed top.
    static constexpr size_t  kZ80StackWords = 16;

    static void         ShowRegisters       (DebugSession & session, const std::string & only, Reply & reply);
    static void         SetRegister         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         SetSoftRegister     (DebugSession & session, const CRegister & reg, const DebugCommand & command, Reply & reply);
    static void         AddSoftRegisters    (DebugSession & session, RegistersData & data);
    static void         SetMachineRegister  (IDebugTarget & target, const DebugCommand & command, Reply & reply);
    static bool         IsCpuRegister       (const std::string & name);
    static bool         IsMachineRegister   (const IDebugTarget & target, const std::string & name);
    static std::string  FormatRegisterNames (const IDebugTarget & target);
    static void         ChangeFlag          (IDebugTarget & target, const DebugCommand & command, bool isSet, Reply & reply);
    static void         Pop                 (IDebugTarget & target, bool isWord, Reply & reply);
    static void         Push                (IDebugTarget & target, const DebugCommand & command, Reply & reply);
    static bool         TryExecuteZ80       (IDebugTarget & target, const DebugCommand & command, Reply & reply);
    static void         SetZ80Register      (IDebugTarget & target, const DebugCommand & command, Reply & reply);
    static void         ChangeZ80Flag       (IDebugTarget & target, const DebugCommand & command, bool isSet, Reply & reply);
    static void         ShowZ80Registers    (IDebugTarget & target, const std::string & only, Reply & reply);
    static bool         TryGetFlagBit       (char letter, Byte & bit);
    static Byte         PeekStack           (IDebugTarget & target, Byte sp);
};
