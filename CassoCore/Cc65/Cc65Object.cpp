#include "Pch.h"

#include "Cc65/Cc65Object.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Object::GetString
//
//  An index outside the pool is an empty string.
//
////////////////////////////////////////////////////////////////////////////////

const std::string & Cc65Object::GetString (uint32_t index) const
{
    static const std::string  s_kEmpty;



    return index < strings.size() ? strings[index] : s_kEmpty;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Object::AddString
//
//  Returns the index of the text in the pool, and adds it when it is new.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Cc65Object::AddString (const std::string & text)
{
    auto  found = std::ranges::find (strings, text);



    if (found == strings.end())
    {
        strings.push_back (text);
        found = strings.end() - 1;
    }

    return (uint32_t) (found - strings.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Object::AddExpr
//
////////////////////////////////////////////////////////////////////////////////

int32_t Cc65Object::AddExpr (const Cc65ExprNode & node)
{
    exprs.push_back (node);

    return (int32_t) exprs.size() - 1;
}
