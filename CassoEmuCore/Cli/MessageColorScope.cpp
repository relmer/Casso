#include "Pch.h"

#include "MessageColorScope.h"
#include "IErrorConsole.h"



static bool  s_isColorOn = false;





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorScope::MessageColorScope
//
//  A console that has no escape sequences gets plain text, unless the option is
//  `on`.
//
////////////////////////////////////////////////////////////////////////////////

MessageColorScope::MessageColorScope (CommandLineOptions::MessageColor color, IErrorConsole & console) :
    m_console    (console),
    m_wasColorOn (s_isColorOn)
{
    constexpr DWORD  kSequenceModes = ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    bool             hasSequences   = false;



    if (color != CommandLineOptions::MessageColor::Off && m_console.TryGetMode (m_originalMode))
    {
        hasSequences = (m_originalMode & kSequenceModes) == kSequenceModes;

        if (!hasSequences)
        {
            m_isModeChanged = m_console.TrySetMode (m_originalMode | kSequenceModes);
            hasSequences    = m_isModeChanged;
        }
    }

    s_isColorOn = color == CommandLineOptions::MessageColor::On || hasSequences;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorScope::~MessageColorScope
//
////////////////////////////////////////////////////////////////////////////////

MessageColorScope::~MessageColorScope()
{
    s_isColorOn = m_wasColorOn;

    if (m_isModeChanged)
    {
        m_console.TrySetMode (m_originalMode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorScope::IsColorOn
//
////////////////////////////////////////////////////////////////////////////////

bool MessageColorScope::IsColorOn()
{
    return s_isColorOn;
}
