#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DependencyFile
//
//  The text of a file for make, from --create-dep. The object file depends on
//  each source file.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65DependencyFile
{
public:
    static std::string  Compose (const std::string & objectFile, const std::vector<std::string> & sourceFiles);

private:
    static std::string  Escape (const std::string & path);
};
