#include "Pch.h"

#include "CassoLink/LinkSourceReader.h"
#include "CassoLink/LinkProgram.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkSourceReader::ReadFile
//
//  The base directory is not used: the link program's sources have no
//  folders.
//
////////////////////////////////////////////////////////////////////////////////

FileReadResult LinkSourceReader::ReadFile (const std::string & filename, const std::string & baseDir)
{
    FileReadResult  result;



    UNREFERENCED_PARAMETER (baseDir);

    if (filename == kpszDiagCommon)
    {
        result.success  = true;
        result.contents = LinkProgram::GetDiagCommonSource();
    }
    else
    {
        result.error = "No link program source with the name " + filename;
    }

    return result;
}
