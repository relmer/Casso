#include "Pch.h"

#include "Cc65/Ld65LabelFile.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65Program.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile::Ld65LabelFile
//
////////////////////////////////////////////////////////////////////////////////

Ld65LabelFile::Ld65LabelFile (Ld65Program & program, Ld65Evaluator & evaluator) :
    m_program   (program),
    m_evaluator (evaluator)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile::Write
//
//  A label is written once when several scopes have it with one expression.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65LabelFile::Write()
{
    std::set<std::pair<std::string, std::string>>  written;



    m_text.clear();

    for (const Ld65Symbol * symbol : m_program.symbols.GetSorted())
    {
        if (symbol->IsDefined())
        {
            WriteLabel (symbol->name, m_evaluator.EvaluateDefinition (symbol->definitions.front()));
        }
    }

    for (size_t module : m_program.linkOrder)
    {
        const Cc65Object & object = *m_program.modules[module].object;

        for (const Cc65Symbol & symbol : object.debugSymbols)
        {
            bool                 isExpr  = (symbol.flags & Cc65Format::kSymbolIsExpr) != 0;
            bool                 isLabel = (symbol.flags & Cc65Format::kSymbolIsLabel) != 0 && (symbol.flags & Cc65Format::kSymbolIsImport) == 0;
            const std::string  & name    = object.GetString (symbol.name);

            if (isLabel && written.emplace (name, isExpr ? DescribeExpr (module, symbol.expr) : std::format ("={}", (int32_t) symbol.value)).second)
            {
                WriteLabel (name, isExpr ? m_evaluator.Evaluate (module, symbol.expr) : (int32_t) symbol.value);
            }
        }
    }

    return m_text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile::WriteLabel
//
//  VICE reads letters, digits and underscores.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65LabelFile::WriteLabel (const std::string & name, int32_t value)
{
    std::string  text = name;
    size_t       i    = 0;



    for (i = 0; i < text.size(); i++)
    {
        bool  isValid = IsLetter (text[i]) || text[i] == '_' || (i == 0 ? text[i] == '@' || text[i] == '?' : text[i] >= '0' && text[i] <= '9');

        text[i] = isValid ? text[i] : '_';
    }

    m_text += std::format ("al {:06X} .{}\n", (uint32_t) value, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile::DescribeExpr
//
//  Two expressions with one text are identical.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65LabelFile::DescribeExpr (size_t module, int32_t expr) const
{
    std::string  text = "-";



    if (expr != Cc65ExprNode::kNone)
    {
        const Cc65ExprNode & node = m_program.modules[module].object->exprs[(size_t) expr];

        switch (node.op)
        {
        case Cc65Format::kExprLiteral:
            text = std::format ("={}", node.value);
            break;

        case Cc65Format::kExprSymbol:
        case Cc65Format::kExprSection:
            text = std::format ("{}:{}:{}", node.op, module, node.number);
            break;

        case Cc65Format::kExprSegment:
        case Cc65Format::kExprMemArea:
            text = std::format ("{}:{}", node.op, node.number);
            break;

        default:
            text = std::format ("{}({},{})", node.op, DescribeExpr (module, node.left), DescribeExpr (module, node.right));
            break;
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile::IsLetter
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65LabelFile::IsLetter (char value)
{
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}
