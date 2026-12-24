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

    void                      Open           (const std::string & path, const std::string & text, bool isBuiltIn);

    //  Looks in the folders of the files being read, starting with the one that
    //  includes `name`, and then in the include folders. A binary file has
    //  separate folders, and the current folder is first. `path` receives where
    //  it was found.
    FileReadResult            Read           (const std::string & name, bool isBinary, std::string & path) const;
    std::vector<std::string>  GetFolders     (const std::string & name, bool isBinary) const;

    std::string               DescribeSearch (const std::string & name) const;

    static std::string  GetDirectory (const std::string & path);
    static std::string  Join         (const std::string & folder, const std::string & name);
    static bool         IsAbsolute   (const std::string & path);

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
