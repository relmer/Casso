#include "Pch.h"

#include "Debugger/Reverse/DiskFileChange.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange::Pack
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskFileChange::Pack (const std::string & path, uint64_t modified)
{
    std::string  text (sizeof (modified), '\0');



    memcpy (text.data(), &modified, sizeof (modified));

    return text + path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange::TryUnpack
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileChange::TryUnpack (std::string_view text, std::string & outPath, uint64_t & outModified)
{
    if (text.size() < sizeof (outModified))
    {
        return false;
    }

    memcpy (&outModified, text.data(), sizeof (outModified));
    outPath = text.substr (sizeof (outModified));

    return true;
}
