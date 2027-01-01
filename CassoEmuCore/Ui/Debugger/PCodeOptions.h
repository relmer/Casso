#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOptions
//
//  The P-code pane's options, each turned on and off on its toolbar and saved in a
//  setting as text, as DisassemblyOptions are.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeOptions
{
public:
    enum class Option
    {
        Comments,
        Heat,
        Source,
        Count_,
    };

    static constexpr int  kOptionCount = (int) Option::Count_;

    bool  IsOn   (Option option) const    { return m_on[(size_t) option]; }
    void  Toggle (Option option)          { m_on[(size_t) option] = !m_on[(size_t) option]; }

    bool  operator== (const PCodeOptions & other) const = default;

    //  Each option's key, with a - ahead of one that is off. An option the text
    //  doesn't have is at its default.
    std::string            ToText   () const;
    static PCodeOptions    FromText (const std::string & text);

    static const wchar_t * GetLabel (Option option);
    static const char    * GetKey   (Option option);

private:
    std::array<bool, kOptionCount>  m_on = { true, false, true };
};
