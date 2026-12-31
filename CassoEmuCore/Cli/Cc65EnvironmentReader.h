#pragma once

#include "Cc65/Cc65SearchPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65EnvironmentReader
//
//  Reads cc65's environment variables, for the commands that search their
//  folders.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65EnvironmentReader
{
public:
    static Cc65SearchPaths::Environment  Read ();

private:
    static std::string  ReadVariable (const char * name);
};
