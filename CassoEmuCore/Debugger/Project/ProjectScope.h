#pragma once

#include "Pch.h"
#include "Debugger/ProjectLevel.h"

struct ProgramStarts;





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScopeKind
//
//  What a debug project's level is for.
//
////////////////////////////////////////////////////////////////////////////////

enum class ProjectScopeKind
{
    Machine,
    Disk,
    DiskFile,
    HostFile,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope
//
//  What one level of the debug project is for: the machine's type, the disk
//  last booted, by its image's path, or the program last started, by the disk
//  and its file on it, or loaded from the host, by its path. A path is matched
//  in any case. The label is its text in the console and the window.
//
////////////////////////////////////////////////////////////////////////////////

struct ProjectScope
{
    ProjectScopeKind  kind = ProjectScopeKind::Machine;
    std::string       key;
    std::string       label;

    //  The host's file it is for: the disk's image or the program loaded.
    std::string       path;



    //  The levels in effect, the machine's first.
    static std::vector<ProjectScope>  GetLevels (const std::string & machine, const ProgramStarts & starts);

    ProjectLevel         GetLevel    () const { return GetLevel (kind); }
    static ProjectLevel  GetLevel    (ProjectScopeKind kind);

    //  The automatic project's file name: the kind, then the first sixteen
    //  hex digits of the SHA-1 of the key, a name valid on any file system.
    std::wstring         GetFileName () const;

    static const char  * GetKindName  (ProjectScopeKind kind);
    static bool          TryParseKind (const std::string & name, ProjectScopeKind & kind);

    bool operator== (const ProjectScope & other) const { return kind == other.kind && key == other.key; }

private:
    static std::string   GetPathKey  (const std::string & path);
};
