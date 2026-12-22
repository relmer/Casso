#include "Pch.h"

#include "Cc65/Cc65LibraryReader.h"
#include "Cc65/Cc65ByteReader.h"
#include "Cc65/Cc65ObjectReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryReader::TryRead (std::span<const Byte> data, Cc65Library & library, std::string & error)
{
    Cc65ByteReader       reader (data);
    uint32_t             magic   = reader.Read32();
    uint16_t             version = reader.Read16();
    std::vector<Module>  modules;



    error.clear();
    library.modules.clear();

    if (reader.HasFailed() || magic != Cc65Format::kLibraryMagic)
    {
        error = "The file is not a cc65 library";
    }
    else if (version != Cc65Format::kLibraryVersion)
    {
        error = std::format ("The library has format version {}, and Casso reads version {}", version, Cc65Format::kLibraryVersion);
    }
    else if (!TryReadIndex (reader, data.size(), modules))
    {
        error = "The library is damaged";
    }

    for (const Module & module : modules)
    {
        Cc65Object   object;
        std::string  problem;

        if (error.empty() && !Cc65ObjectReader::TryRead (data.subspan (module.offset, module.size), object, problem))
        {
            error = std::format ("The module \"{}\" can't be read: {}", module.title, problem);
        }

        object.title = module.title;
        library.modules.push_back (std::move (object));
    }

    if (!error.empty())
    {
        library.modules.clear();
    }

    return error.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader::TryReadIndex
//
//  The modules of a library do not overlap, so together they are not larger than
//  the file.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryReader::TryReadIndex (Cc65ByteReader & reader, size_t fileSize, std::vector<Module> & modules)
{
    uint32_t  count   = 0;
    uint32_t  i       = 0;
    uint64_t  total   = 0;
    bool      isValid = true;



    reader.Read16();     // flags
    reader.Seek (reader.Read32());

    count = reader.ReadCount();

    for (i = 0; i < count && isValid; i++)
    {
        Module  module;

        module.title = reader.ReadString();

        reader.Read16();     // flags
        reader.Read32();     // time

        module.offset = reader.Read32();
        module.size   = reader.Read32();
        total        += module.size;

        isValid = !reader.HasFailed() && module.offset <= fileSize && module.size <= fileSize - module.offset && total <= fileSize;

        modules.push_back (std::move (module));
    }

    isValid = isValid && !reader.HasFailed();

    if (!isValid)
    {
        modules.clear();
    }

    return isValid;
}
