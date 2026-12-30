#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"
#include "DebuggerTests/Pascal/PCodeText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





static constexpr int  s_kFirstJump = 10;     // how far below the attributes the first word of the jump table is





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::Split
//
//  The parts of a text without the spaces around them. A separator in quotes is part
//  of the text.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PCodeText::Split (const std::string & text, char separator)
{
    std::vector<std::string>  parts (1);
    bool                      isQuoted = false;



    for (char c : text)
    {
        isQuoted = isQuoted != (c == '\'');

        if (c == separator && !isQuoted)
        {
            parts.emplace_back();
        }
        else if (c != ' ' || isQuoted || !parts.back().empty())
        {
            parts.back() += c;
        }
    }

    for (std::string & part : parts)
    {
        part.resize (part.find_last_not_of (' ') + 1);
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::FindOpcode
//
////////////////////////////////////////////////////////////////////////////////

Byte PCodeText::FindOpcode (const std::string & mnemonic)
{
    const PCodeDialect  & dialect = PCodeDialect::Get (PCodeDialectId::Apple2);



    for (int opcode = PCodeDialect::kFirstOpcode; opcode < (int) PCodeOp::Sldl; opcode++)
    {
        const char  * each = dialect.GetOpcode ((Byte) opcode).mnemonic;

        if (each != nullptr && mnemonic == each)
        {
            return (Byte) opcode;
        }
    }

    Assert::Fail (TextEncoding::NarrowToWide ("No opcode " + mnemonic).c_str());
    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::AddBig
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::AddBig (int value)
{
    if (value > 127)
    {
        m_code.push_back ((Byte) ((value >> 8) | 0x80));
    }

    m_code.push_back ((Byte) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::AddWord
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::AddWord (int value)
{
    m_code.push_back ((Byte) value);
    m_code.push_back ((Byte) (value >> 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::Align
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::Align()
{
    if (m_code.size() % 2 != 0)
    {
        m_code.push_back (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::AddOperands
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::AddOperands (PCodeOperand operand, const std::string & text)
{
    std::vector<std::string>  parts = Split (text, ',');
    std::vector<int>          values;



    if (operand != PCodeOperand::Jump && operand != PCodeOperand::Chars)
    {
        for (const std::string & part : parts)
        {
            values.push_back (std::stoi (part));
        }
    }

    switch (operand)
    {
        case PCodeOperand::UByte:
        case PCodeOperand::Standard:
            m_code.push_back ((Byte) values[0]);
            break;

        case PCodeOperand::Big:
            AddBig (values[0]);
            break;

        case PCodeOperand::LexBig:
        case PCodeOperand::SegBig:
            m_code.push_back ((Byte) values[0]);
            AddBig (values[1]);
            break;

        case PCodeOperand::TwoBytes:
            m_code.push_back ((Byte) values[0]);
            m_code.push_back ((Byte) values[1]);
            break;

        case PCodeOperand::Word:
            AddWord (values[0]);
            break;

        case PCodeOperand::Jump:
            m_references.push_back ({ m_code.size(), text, false });
            m_code.push_back (0);
            break;

        case PCodeOperand::Case:
            Align();
            AddWord (values[0]);
            AddWord (values[1]);
            break;

        case PCodeOperand::Constant:
            m_code.push_back ((Byte) values.size());
            Align();

            for (int value : values)
            {
                AddWord (value);
            }

            break;

        case PCodeOperand::Compare:
            m_code.push_back ((Byte) values[0]);

            if (values.size() > 1)
            {
                AddBig (values[1]);
            }

            break;

        case PCodeOperand::Chars:
            m_code.push_back ((Byte) (text.size() - 2));
            m_code.insert (m_code.end(), text.begin() + 1, text.end() - 1);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::Add
//
//  DW has a label, for a word of a case table, and DB has a byte of any value.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::Add (const std::string & instruction)
{
    size_t        space    = instruction.find (' ');
    std::string   mnemonic = instruction.substr (0, space);
    std::string   operands = (space != std::string::npos) ? instruction.substr (space + 1) : std::string();
    int           number   = (!operands.empty() && isdigit ((Byte) operands[0])) ? std::stoi (operands) : 0;



    if (mnemonic == "SLDC" || mnemonic == "DB")
    {
        m_code.push_back ((Byte) number);
    }
    else if (mnemonic == "SLDL")
    {
        m_code.push_back ((Byte) ((int) PCodeOp::Sldl + number - 1));
    }
    else if (mnemonic == "SLDO")
    {
        m_code.push_back ((Byte) ((int) PCodeOp::Sldo + number - 1));
    }
    else if (mnemonic == "SIND")
    {
        m_code.push_back ((Byte) ((int) PCodeOp::Sind + number));
    }
    else if (mnemonic == "DW")
    {
        m_references.push_back ({ m_code.size(), operands, true });
        AddWord (0);
    }
    else
    {
        Byte  opcode = FindOpcode (mnemonic);

        m_code.push_back (opcode);

        if (!operands.empty())
        {
            AddOperands (PCodeDialect::Get (PCodeDialectId::Apple2).GetOpcode (opcode).operand, operands);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::Resolve
//
//  A case table's word is the distance back to its target.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeText::Resolve (std::vector<int> & outJumps)
{
    for (const Reference & reference : m_references)
    {
        auto  found = m_labels.find (reference.label);

        Assert::IsTrue (found != m_labels.end(), TextEncoding::NarrowToWide ("No label " + reference.label).c_str());

        int  distance = (int) found->second - (int) reference.at;

        if (reference.isCase)
        {
            m_code[reference.at]     = (Byte) -distance;
            m_code[reference.at + 1] = (Byte) (-distance >> 8);
        }
        else if (distance > 0)
        {
            m_code[reference.at] = (Byte) (distance - 1);
        }
        else
        {
            auto  jump = std::ranges::find (outJumps, (int) found->second);

            if (jump == outJumps.end())
            {
                jump = outJumps.insert (outJumps.end(), (int) found->second);
            }

            m_code[reference.at] = (Byte) -(s_kFirstJump + 2 * (int) (jump - outJumps.begin()));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeText::Make
//
////////////////////////////////////////////////////////////////////////////////

BuiltProcedure PCodeText::Make (const std::string & text, int lexLevel, int parameterWords, int dataWords)
{
    BuiltProcedure  procedure;
    PCodeText       code;



    for (std::string instruction : Split (text, ';'))
    {
        size_t  colon = instruction.find (':');

        if (colon != std::string::npos && instruction.find ('\'') == std::string::npos)
        {
            code.m_labels[instruction.substr (0, colon)] = code.m_code.size();
            instruction                                  = instruction.substr (instruction.find_first_not_of (' ', colon + 1));
        }

        code.Add (instruction);
    }

    code.Resolve (procedure.jumps);

    procedure.code           = code.m_code;
    procedure.lexLevel       = lexLevel;
    procedure.parameterBytes = parameterWords * 2;
    procedure.dataBytes      = dataWords * 2;

    return procedure;
}
