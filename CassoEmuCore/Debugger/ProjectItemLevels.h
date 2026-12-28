#pragma once

#include "Debugger/ProjectLevel.h"

struct Breakpoint;
struct DebugCommand;
struct ProjectData;
class  DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectItemLevels
//
//  The debug project level each new item goes to. The tables add an entry with
//  no level, and Assign sets it after the command that added it: the level the
//  command specifies, or while a project's items are added, that project's.
//  Otherwise a breakpoint on a source line or a symbol goes to the level of its
//  debug file, one in ROM to the machine's, and every other item to the level
//  chosen for new items.
//
////////////////////////////////////////////////////////////////////////////////

class ProjectItemLevels
{
public:
    ProjectLevel  GetInnermost      () const { return m_innermost; }
    ProjectLevel  GetNewItemLevel   () const { return m_restoring.value_or (m_newItems); }
    void          SetNewItemLevel   (ProjectLevel level) { m_newItems = level; }

    //  The levels in effect changed: new items go to the innermost again.
    void          SetInnermost      (ProjectLevel level) { m_innermost = level; m_newItems = level; }

    //  A symbol file always goes to the innermost level. One loaded with a
    //  program from the host is the program's, whose level opens after it.
    ProjectLevel  GetSymbolLevel    () const { return m_isCompanion ? ProjectLevel::Program : m_restoring.value_or (m_innermost); }
    void          SetCompanion      (bool isCompanion) { m_isCompanion = isCompanion; }
    bool          IsCompanion       () const { return m_isCompanion; }

    //  While a project's items are added.
    void                         BeginRestore (ProjectLevel level) { m_restoring = level; }
    void                         EndRestore   ()                   { m_restoring.reset(); }
    std::optional<ProjectLevel>  GetRestoring () const             { return m_restoring; }

    //  The levels in effect, for the window; null with no debug projects.
    void                                SetProjects (std::shared_ptr<const ProjectData> projects) { m_projects = std::move (projects); }
    std::shared_ptr<const ProjectData>  GetProjects () const                                      { return m_projects; }

    void          Assign            (DebugSession & session, const DebugCommand * command = nullptr) const;

private:
    ProjectLevel  GetBreakpointLevel (DebugSession & session, const Breakpoint & entry, const DebugCommand * command) const;

    ProjectLevel                        m_innermost   = ProjectLevel::Machine;
    ProjectLevel                        m_newItems    = ProjectLevel::Machine;
    std::optional<ProjectLevel>         m_restoring;
    bool                                m_isCompanion = false;
    std::shared_ptr<const ProjectData>  m_projects;
};
