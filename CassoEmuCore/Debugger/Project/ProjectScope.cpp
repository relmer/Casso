#include "Pch.h"
#include "Debugger/Project/ProjectScope.h"

#include "Core/TextEncoding.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Sha1.h"

static constexpr const char * s_kKindNames[] = { "machine", "disk", "diskFile", "hostFile" };
static constexpr size_t       s_kKeyDigits   = 16;

//  In every key's hash, so a file from before the levels is never opened.
static constexpr const char * s_kpszKeyVersion = "2";





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::GetLevels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ProjectScope> ProjectScope::GetLevels (const std::string & machine, const ProgramStarts & starts)
{
    std::vector<ProjectScope>  levels  = { { ProjectScopeKind::Machine, machine, machine, std::string() } };
    auto                       getName = [] (const std::string & path) { return path.substr (path.find_last_of ("/\\") + 1); };



    if (!starts.bootDisk.empty())
    {
        levels.push_back ({ ProjectScopeKind::Disk, GetPathKey (starts.bootDisk), getName (starts.bootDisk), starts.bootDisk });
    }

    if (starts.program == ProgramStarts::Program::HostFile)
    {
        levels.push_back ({ ProjectScopeKind::HostFile, GetPathKey (starts.programPath), getName (starts.programPath), starts.programPath });
    }
    else if (starts.program == ProgramStarts::Program::DiskFile)
    {
        levels.push_back ({ ProjectScopeKind::DiskFile, GetPathKey (starts.programPath) + "|" + starts.programFile, getName (starts.programFile), std::string() });
    }

    return levels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::GetPathKey
//
////////////////////////////////////////////////////////////////////////////////

std::string ProjectScope::GetPathKey (const std::string & path)
{
    std::wstring  wide = TextEncoding::NarrowToWide (path);



    CharLowerBuffW (wide.data(), (DWORD) wide.size());
    std::ranges::replace (wide, L'/', L'\\');
    return TextEncoding::WideToNarrow (wide);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::GetLevel
//
////////////////////////////////////////////////////////////////////////////////

ProjectLevel ProjectScope::GetLevel (ProjectScopeKind kind)
{
    switch (kind)
    {
    case ProjectScopeKind::Machine: return ProjectLevel::Machine;
    case ProjectScopeKind::Disk:    return ProjectLevel::Disk;
    default:                        return ProjectLevel::Program;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::GetFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProjectScope::GetFileName() const
{
    std::string  hash = Sha1::ComputeTextHex (std::string (s_kpszKeyVersion) + ":" + GetKindName (kind) + ":" + key);



    return TextEncoding::NarrowToWide (std::format ("{}-{}.cassoproj", GetKindName (kind), hash.substr (0, s_kKeyDigits)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * ProjectScope::GetKindName (ProjectScopeKind kind)
{
    return s_kKindNames[(size_t) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectScope::TryParseKind
//
////////////////////////////////////////////////////////////////////////////////

bool ProjectScope::TryParseKind (const std::string & name, ProjectScopeKind & kind)
{
    for (size_t i = 0; i < std::size (s_kKindNames); i++)
    {
        if (name == s_kKindNames[i])
        {
            kind = (ProjectScopeKind) i;
            return true;
        }
    }

    return false;
}
