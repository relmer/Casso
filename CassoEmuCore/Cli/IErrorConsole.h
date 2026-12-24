#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  IErrorConsole
//
//  The console mode of the error stream. A test uses a mock.
//
////////////////////////////////////////////////////////////////////////////////

class IErrorConsole
{
public:
    virtual ~IErrorConsole() = default;

    //  False when the error stream is a file or a pipe.
    virtual bool  TryGetMode (DWORD & mode) = 0;
    virtual bool  TrySetMode (DWORD mode)   = 0;
};
