#include "Pch.h"

#include "Cc65/Cc65SearchPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths::Cc65SearchPaths
//
////////////////////////////////////////////////////////////////////////////////

Cc65SearchPaths::Cc65SearchPaths (const Environment & environment) :
    m_environment (environment)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths::AddFolder
//
////////////////////////////////////////////////////////////////////////////////

void Cc65SearchPaths::AddFolder (Kind kind, const std::string & folder)
{
    m_folders[kind].push_back (folder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths::GetFolders
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Cc65SearchPaths::GetFolders (Kind kind) const
{
    struct Place
    {
        Kind                 kind;
        const std::string  & variable;
        const char         * homeFolder;
    };

    const Place                                               places[] =
    {
        { Kind::Include, m_environment.include, "asminc" },
        { Kind::Library, m_environment.library, "lib"    },
        { Kind::Config,  m_environment.config,  "cfg"    },
        { Kind::Object,  m_environment.object,  "lib"    },
    };
    std::map<Kind, std::vector<std::string>>::const_iterator  found    = m_folders.find (kind);
    std::vector<std::string>                                  folders;



    if (found != m_folders.end())
    {
        folders = found->second;
    }

    for (const Place & place : places)
    {
        if (place.kind == kind && !place.variable.empty())
        {
            folders.push_back (place.variable);
        }

        if (place.kind == kind && !m_environment.home.empty())
        {
            bool  isEnded = m_environment.home.ends_with ('/') || m_environment.home.ends_with ('\\');

            folders.push_back (m_environment.home + (isEnded ? "" : "/") + place.homeFolder);
        }
    }

    return folders;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths::Find
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65SearchPaths::Find (Kind kind, const std::string & file, const FileExistsFn & fileExists) const
{
    std::string  path    = file;
    bool         isFound = fileExists (path);



    for (const std::string & folder : GetFolders (kind))
    {
        if (!isFound)
        {
            path    = folder + (folder.ends_with ('/') || folder.ends_with ('\\') ? "" : "/") + file;
            isFound = fileExists (path);
        }
    }

    return isFound ? path : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65SearchPaths::DescribeSearch
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Cc65SearchPaths::DescribeSearch (Kind kind) const
{
    std::vector<std::string>  lines = { "These folders were searched: the current folder" };



    for (const std::string & folder : GetFolders (kind))
    {
        lines.back() += ", " + folder;
    }

    lines.back() += ".";
    lines.push_back (m_environment.home.empty() ? "Set CC65_HOME to the folder of a cc65 installation to search it too."
                                                : "CC65_HOME is " + m_environment.home + ".");

    return lines;
}
