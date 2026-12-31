#include "Pch.h"

#include "Cc65EnvironmentReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65EnvironmentReader::Read
//
////////////////////////////////////////////////////////////////////////////////

Cc65SearchPaths::Environment Cc65EnvironmentReader::Read()
{
    Cc65SearchPaths::Environment  environment;



    environment.include = ReadVariable ("CA65_INC");
    environment.library = ReadVariable ("LD65_LIB");
    environment.config  = ReadVariable ("LD65_CFG");
    environment.object  = ReadVariable ("LD65_OBJ");
    environment.home    = ReadVariable ("CC65_HOME");

    return environment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65EnvironmentReader::ReadVariable
//
//  Empty when the variable is not set.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65EnvironmentReader::ReadVariable (const char * name)
{
    std::string  value;
    DWORD        size  = GetEnvironmentVariableA (name, nullptr, 0);



    //  The size has room for the null character, and the length read does not.
    value.resize (size);
    size = size > 0 ? GetEnvironmentVariableA (name, value.data(), size) : 0;
    value.resize (std::min ((size_t) size, value.size()));

    return value;
}
