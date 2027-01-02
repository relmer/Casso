#pragma once

#include "CommandLineOptions.h"

class IErrorConsole;





////////////////////////////////////////////////////////////////////////////////
//
//  MessageColorScope
//
//  While one of these exists, CliOutput::PrintMessage adds color if the options
//  and the console allow it. The destructor restores the console mode.
//
////////////////////////////////////////////////////////////////////////////////

class MessageColorScope
{
public:
    MessageColorScope  (CommandLineOptions::MessageColor color, IErrorConsole & console);
    ~MessageColorScope ();

    MessageColorScope             (const MessageColorScope &) = delete;
    MessageColorScope & operator= (const MessageColorScope &) = delete;

    static bool  IsColorOn ();

private:
    IErrorConsole  & m_console;
    DWORD            m_originalMode  = 0;
    bool             m_isModeChanged = false;
    bool             m_wasColorOn    = false;
};
