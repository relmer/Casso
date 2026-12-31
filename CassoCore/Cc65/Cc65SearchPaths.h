#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths
//
//  Where cc65's tools look for a file: the current folder, the folders of the
//  command line, the folder in the kind's environment variable, and the kind's
//  folder under CC65_HOME.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65SearchPaths
{
public:
    enum class Kind
    {
        Include,
        Library,
        Config,
        Object,
    };

    //  The values of cc65's environment variables. Empty when one is not set.
    struct Environment
    {
        std::string  include;     // CA65_INC
        std::string  library;     // LD65_LIB
        std::string  config;      // LD65_CFG
        std::string  object;      // LD65_OBJ
        std::string  home;        // CC65_HOME
    };

    using FileExistsFn = std::function<bool (const std::string & path)>;

    explicit Cc65SearchPaths (const Environment & environment);

    //  A folder from the command line.
    void  AddFolder (Kind kind, const std::string & folder);

    //  The folders after the current one, in the order they are searched.
    std::vector<std::string>  GetFolders (Kind kind) const;

    //  Empty when no folder has the file.
    std::string  Find (Kind kind, const std::string & file, const FileExistsFn & fileExists) const;

    //  Lines for a message about a file that is not found.
    std::vector<std::string>  DescribeSearch (Kind kind) const;

private:
    Environment                               m_environment;
    std::map<Kind, std::vector<std::string>>  m_folders;
};
