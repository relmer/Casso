#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange
//
//  The text of an input journal's DiskFileChanged record: the image file's
//  modified time, eight bytes with the low one first, and its path.
//
////////////////////////////////////////////////////////////////////////////////

class DiskFileChange
{
public:
    static std::string  Pack      (const std::string & path, uint64_t modified);

    //  False for a text too short to have a time.
    static bool         TryUnpack (std::string_view text, std::string & outPath, uint64_t & outModified);
};
