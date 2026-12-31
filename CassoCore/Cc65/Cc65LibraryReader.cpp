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
    Index  index;
    bool   isRead = TryReadIndex (data, index, error);



    library.modules.clear();

    for (const Module & module : index.modules)
    {
        Cc65Object  object;

        isRead = isRead && TryReadModule (data, module, object, error);

        library.modules.push_back (std::move (object));
    }

    if (!isRead)
    {
        library.modules.clear();
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader::TryReadIndex
//
//  The modules are not read.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryReader::TryReadIndex (std::span<const Byte> data, Index & index, std::string & error)
{
    Cc65ByteReader  reader (data);
    uint32_t        magic   = reader.Read32();
    uint16_t        version = reader.Read16();



    error.clear();
    index = Index();

    if (reader.HasFailed() || magic != Cc65Format::kLibraryMagic)
    {
        error = "The file is not a cc65 library";
    }
    else if (version != Cc65Format::kLibraryVersion)
    {
        error = std::format ("The library has format version {}, and Casso reads version {}", version, Cc65Format::kLibraryVersion);
    }
    else if (!TryReadEntries (reader, data.size(), index))
    {
        error = "The library is damaged";
    }

    return error.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader::TryReadModule
//
//  `module` is from the index of the same data.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryReader::TryReadModule (std::span<const Byte> data, const Module & module, Cc65Object & object, std::string & error)
{
    std::string  problem;
    bool         isRead = Cc65ObjectReader::TryRead (data.subspan (module.offset, module.size), object, problem);



    object.title = module.title;
    error        = isRead ? std::string() : std::format ("The module \"{}\" can't be read: {}", module.title, problem);

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryReader::TryReadEntries
//
//  The modules of a library do not overlap, so together they are not larger than
//  the file.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryReader::TryReadEntries (Cc65ByteReader & reader, size_t fileSize, Index & index)
{
    uint32_t  count   = 0;
    uint32_t  i       = 0;
    uint64_t  total   = 0;
    bool      isValid = true;



    index.flags = reader.Read16();
    reader.Seek (reader.Read32());

    count = reader.ReadCount();

    for (i = 0; i < count && isValid; i++)
    {
        Module  module;

        module.title    = reader.ReadString();
        module.flags    = reader.Read16();
        module.modified = reader.Read32();
        module.offset   = reader.Read32();
        module.size     = reader.Read32();
        total          += module.size;

        isValid = !reader.HasFailed() && module.offset <= fileSize && module.size <= fileSize - module.offset && total <= fileSize;

        index.modules.push_back (std::move (module));
    }

    isValid = isValid && !reader.HasFailed();

    if (!isValid)
    {
        index.modules.clear();
    }

    return isValid;
}
