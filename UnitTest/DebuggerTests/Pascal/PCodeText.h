#pragma once

#include "DebuggerTests/Pascal/PascalImageBuilder.h"

enum class PCodeOperand : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText
//
//  Makes a built procedure from p-code as text, with the disassembler's
//  mnemonics. Instructions are separated by semicolons. A jump's operand is a
//  label, which is `NAME:` before an instruction. A jump back goes through the
//  procedure's jump table, as the compiler's do.
//
//      LOOP: SLDO 3; SLDC 10; LESI; FJP DONE; CGP 2; UJP LOOP; DONE: RBP 0
//
////////////////////////////////////////////////////////////////////////////////

class PCodeText
{
public:
    static BuiltProcedure  Make (const std::string & text, int lexLevel = 0, int parameterWords = 0, int dataWords = 8);

private:
    struct Reference
    {
        size_t       at     = 0;
        std::string  label;
        bool         isCase = false;
    };

    void         Add          (const std::string & instruction);
    void         AddOperands  (PCodeOperand operand, const std::string & text);
    void         AddBig       (int value);
    void         AddWord      (int value);
    void         Align        ();
    void         Resolve      (std::vector<int> & outJumps);

    static Byte                      FindOpcode (const std::string & mnemonic);
    static std::vector<std::string>  Split      (const std::string & text, char separator);

    std::vector<Byte>              m_code;
    std::map<std::string, size_t>  m_labels;
    std::vector<Reference>         m_references;
};
