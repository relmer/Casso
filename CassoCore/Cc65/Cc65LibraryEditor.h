#pragma once

#include "Cc65/Cc65LibraryReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor
//
//  Changes one cc65 library in memory and writes it with the bytes of cc65's
//  ar65. The new modules are first in the file, and then the other modules, but
//  the index has the order in which the modules were added.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65LibraryEditor
{
public:
    struct Module
    {
        std::string               title;
        uint16_t                  flags    = 0;
        uint32_t                  modified = 0;     // seconds since 1970
        std::vector<Byte>         bytes;            // the object file
        std::vector<std::string>  exports;
        std::optional<size_t>     newOffset;        // in m_newBytes, for a module that Add added
    };

    //  An export of two modules. The linker uses the first module of the index.
    struct Duplicate
    {
        std::string  symbol;
        std::string  firstModule;
        std::string  secondModule;
    };

    //  `error` is empty on success. An editor without a library is an empty one.
    bool  TryRead   (std::span<const Byte> data, std::string & error);
    bool  TryAdd    (const std::string & title, uint32_t modified, std::span<const Byte> data, std::string & error);
    bool  TryRemove (const std::string & title);

    const Module               * Find           (const std::string & title) const;
    const std::vector<Module>  & GetModules     () const { return m_modules; }
    std::vector<Duplicate>       FindDuplicates () const;
    std::vector<Byte>            Write          () const;

private:
    static std::vector<std::string>  GetExports (const Cc65Object & object);

    uint16_t             m_flags = 0;
    std::vector<Module>  m_modules;
    std::vector<Byte>    m_newBytes;     // each object that was added, and also one that a later one replaced
};
