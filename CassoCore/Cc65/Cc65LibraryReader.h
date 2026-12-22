#pragma once

#include "Cc65/Cc65Object.h"

class Cc65ByteReader;





//  A cc65 library file. Its modules are in the order of the file.
struct Cc65Library
{
    std::string              path;
    std::vector<Cc65Object>  modules;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader
//
//  Reads one cc65 library file. Every offset, size and count in the file is
//  checked, so a damaged file is an error and never a crash.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65LibraryReader
{
public:
    //  `error` is empty on success.
    static bool  TryRead (std::span<const Byte> data, Cc65Library & library, std::string & error);

private:
    //  One entry of the index.
    struct Module
    {
        std::string  title;
        uint32_t     offset = 0;
        uint32_t     size   = 0;
    };

    static bool  TryReadIndex  (Cc65ByteReader & reader, size_t fileSize, std::vector<Module> & modules);
};
