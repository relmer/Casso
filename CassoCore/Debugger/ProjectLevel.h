#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevel
//
//  A debug project's levels, the outermost first. Each breakpoint, watch,
//  pointer, bookmark, data block, step filter and symbol file is at one of
//  them, and is saved in that level's file.
//
////////////////////////////////////////////////////////////////////////////////

enum class ProjectLevel
{
    Machine,
    Disk,
    Program,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelNames
//
////////////////////////////////////////////////////////////////////////////////

class ProjectLevelNames
{
public:
    static constexpr int                 kCount                = 3;
    static constexpr const char        * s_kpszNames[kCount]   = { "machine", "disk", "program" };

    static const char *                  GetName  (ProjectLevel level) { return s_kpszNames[(int) level]; }

    //  A level by its name, in any case.
    static std::optional<ProjectLevel>   TryParse (const std::string & name)
    {
        for (int i = 0; i < kCount; i++)
        {
            if (_stricmp (name.c_str(), s_kpszNames[i]) == 0)
            {
                return (ProjectLevel) i;
            }
        }

        return std::nullopt;
    }
};
