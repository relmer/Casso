#pragma once

#include "AssemblerTypes.h"





struct Ca65Context;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files
//
//  .include, .incbin, and .macpack.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Files
{
public:
    Ca65Files (Ca65Context & context, Ca65ExprParser & exprs);

    void  OpenMain        (const std::string & text);
    void  Include         ();
    void  IncludeBinary   ();
    void  AddMacroPackage ();

private:
    static constexpr size_t  kMaxDepth = 64;

    void            Open          (const std::string & path, const std::string & text, bool isBuiltIn);

    //  Looks beside the file that includes `name`, beside the main source, and
    //  then in the include folders. A binary file has separate folders.
    //  `path` receives where it was found.
    FileReadResult  Read          (const std::string & name, bool isBinary, std::string & path) const;

    std::string  DescribeSearch (const std::string & name) const;

    static std::string  GetDirectory (const std::string & path);
    static bool         IsAbsolute   (const std::string & path);

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
