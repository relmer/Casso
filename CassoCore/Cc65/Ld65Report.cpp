#include "Pch.h"

#include "Cc65/Ld65Report.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Report::AddError
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Report::AddError (const std::string & text, const std::vector<std::string> & details)
{
    m_hasErrors = true;

    Add ("Error: ", text, details);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Report::AddWarning
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Report::AddWarning (const std::string & text, const std::vector<std::string> & details)
{
    m_hasWarnings = true;

    Add ("Warning: ", text, details);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Report::Add
//
//  An empty detail is left out, so a caller can pass a place it does not have.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Report::Add (const char * label, const std::string & text, const std::vector<std::string> & details)
{
    constexpr const char * kIndent = "       ";



    m_text += label + text + "\n";

    for (const std::string & detail : details)
    {
        if (!detail.empty())
        {
            m_text += kIndent + detail + "\n";
        }
    }
}
