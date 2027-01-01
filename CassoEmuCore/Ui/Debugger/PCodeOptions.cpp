#include "Pch.h"

#include "Ui/Debugger/PCodeOptions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOptions::ToText
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeOptions::ToText() const
{
    std::string  text;



    for (int i = 0; i < kOptionCount; i++)
    {
        text += text.empty() ? "" : " ";
        text += m_on[(size_t) i] ? "" : "-";
        text += GetKey ((Option) i);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOptions::FromText
//
////////////////////////////////////////////////////////////////////////////////

PCodeOptions PCodeOptions::FromText (const std::string & text)
{
    PCodeOptions        options;
    std::istringstream  words (text);
    std::string         word;



    while (words >> word)
    {
        bool  isOn = !word.starts_with ('-');



        for (int i = 0; i < kOptionCount; i++)
        {
            if (word.substr (isOn ? 0 : 1) == GetKey ((Option) i))
            {
                options.m_on[(size_t) i] = isOn;
            }
        }
    }

    return options;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOptions::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * PCodeOptions::GetLabel (Option option)
{
    switch (option)
    {
        case Option::Comments:  return L"Show comments";
        case Option::Heat:      return L"Show heat";
        case Option::Source:    return L"Show source code";
        default:                return L"";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOptions::GetKey
//
////////////////////////////////////////////////////////////////////////////////

const char * PCodeOptions::GetKey (Option option)
{
    switch (option)
    {
        case Option::Comments:  return "comments";
        case Option::Heat:      return "heat";
        case Option::Source:    return "source";
        default:                return "";
    }
}
