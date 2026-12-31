#include "Pch.h"

#include "Ca65DependencyFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DependencyFile::Compose
//
//  The source files are targets too, so make has no error when one of them is
//  deleted.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65DependencyFile::Compose (const std::string & objectFile, const std::vector<std::string> & sourceFiles)
{
    std::string  files;



    for (const std::string & file : sourceFiles)
    {
        files += (files.empty() ? "" : " ") + Escape (file);
    }

    return std::format ("{}:\t{}\n\n{}:\n\n", Escape (objectFile), files, files);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DependencyFile::Escape
//
//  A space in a path has a backslash before it.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65DependencyFile::Escape (const std::string & path)
{
    std::string  escaped;



    for (char c : path)
    {
        escaped += c == ' ' ? "\\ " : std::string (1, c);
    }

    return escaped;
}
