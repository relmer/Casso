#include "Pch.h"

#include "Debugger/Pascal/PascalOperator.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalOperators::GetText
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalOperators::GetText (PascalOperator op)
{
    switch (op)
    {
        case PascalOperator::Add:          return "+";
        case PascalOperator::Subtract:     return "-";
        case PascalOperator::Negate:       return "-";
        case PascalOperator::Multiply:     return "*";
        case PascalOperator::Divide:       return "/";
        case PascalOperator::Div:          return "DIV";
        case PascalOperator::Mod:          return "MOD";
        case PascalOperator::And:          return "AND";
        case PascalOperator::Or:           return "OR";
        case PascalOperator::Not:          return "NOT";
        case PascalOperator::Equal:        return "=";
        case PascalOperator::NotEqual:     return "<>";
        case PascalOperator::Less:         return "<";
        case PascalOperator::LessEqual:    return "<=";
        case PascalOperator::Greater:      return ">";
        case PascalOperator::GreaterEqual: return ">=";
        case PascalOperator::In:           return "IN";
        default:                           return "";
    }
}
