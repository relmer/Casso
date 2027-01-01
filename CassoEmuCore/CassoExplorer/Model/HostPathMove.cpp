#include "Pch.h"

#include "CassoExplorer/Model/HostPathMove.h"
#include "CassoExplorer/Model/HostFolderReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostPathMove::HostPathMove
//
////////////////////////////////////////////////////////////////////////////////

HostPathMove::HostPathMove (const std::wstring & folder, const std::wstring & oldName, const std::wstring & newName)
    : m_from       (HostFolderReader::JoinPath (folder, oldName)),
      m_to         (HostFolderReader::JoinPath (folder, newName)),
      m_newName    (newName),
      m_isCaseOnly (m_from.size() == m_to.size() && IsAtOrIn (m_from, m_to))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostPathMove::IsAtOrIn
//
////////////////////////////////////////////////////////////////////////////////

bool HostPathMove::IsAtOrIn (const std::wstring & path, const std::wstring & top)
{
    if (top.empty() || path.size() < top.size())
    {
        return false;
    }

    return CompareStringOrdinal (path.c_str(), (int) top.size(), top.c_str(), (int) top.size(), TRUE) == CSTR_EQUAL
           && (path.size() == top.size() || path[top.size()] == L'\\' || path[top.size()] == L'|');
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostPathMove::Apply
//
////////////////////////////////////////////////////////////////////////////////

HostPathMove::Effect HostPathMove::Apply (std::wstring & inOutPath) const
{
    if (IsAtOrIn (inOutPath, m_from))
    {
        inOutPath = inOutPath.substr (0, m_to.size() - m_newName.size()) + m_newName + inOutPath.substr (m_from.size());
        return Effect::Moved;
    }

    return (!m_isCaseOnly && IsAtOrIn (inOutPath, m_to)) ? Effect::Replaced : Effect::None;
}
