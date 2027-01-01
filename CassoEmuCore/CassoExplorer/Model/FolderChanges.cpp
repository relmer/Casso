#include "Pch.h"

#include "CassoExplorer/Model/FolderChanges.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::IsSameName
//
////////////////////////////////////////////////////////////////////////////////

bool FolderChanges::IsSameName (const std::wstring & a, const std::wstring & b)
{
    return CompareStringOrdinal (a.c_str(), (int) a.size(), b.c_str(), (int) b.size(), TRUE) == CSTR_EQUAL;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::SetUnknown
//
////////////////////////////////////////////////////////////////////////////////

void FolderChanges::SetUnknown()
{
    m_isUnknown = true;
    m_entries.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::GetEntry
//
//  The name as it was reported last, since a rename can change only its case.
//
////////////////////////////////////////////////////////////////////////////////

FolderChanges::Entry & FolderChanges::GetEntry (const std::wstring & name, bool isWrittenOnly)
{
    auto  found = std::find_if (m_entries.begin(), m_entries.end(), [&name] (const Entry & entry) { return IsSameName (entry.name, name); });



    if (found == m_entries.end())
    {
        m_entries.push_back (Entry { name, {}, isWrittenOnly });
        return m_entries.back();
    }

    found->name          = name;
    found->isWrittenOnly = found->isWrittenOnly && isWrittenOnly;

    return *found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::Merge
//
//  A file renamed twice has the name it had first as its old name.
//
////////////////////////////////////////////////////////////////////////////////

void FolderChanges::Merge (const FolderChange & change)
{
    std::wstring  first;



    if (m_isUnknown)
    {
        return;
    }

    switch (change.kind)
    {
        case FolderChange::Kind::Unknown:
            SetUnknown();
            return;

        case FolderChange::Kind::Modified:
            GetEntry (change.name, true);
            break;

        case FolderChange::Kind::Renamed:
        {
            Entry &  from = GetEntry (change.oldName, false);

            first = from.oldName.empty() ? change.oldName : from.oldName;
            from.oldName.clear();

            GetEntry (change.name, false).oldName = first;
            break;
        }

        default:
            GetEntry (change.name, false).oldName.clear();
            break;
    }

    if (m_entries.size() > kMaxEntries)
    {
        SetUnknown();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::IsAffected
//
////////////////////////////////////////////////////////////////////////////////

bool FolderChanges::IsAffected (const std::wstring & name) const
{
    return m_isUnknown
           || std::any_of (m_entries.begin(), m_entries.end(), [&name] (const Entry & entry) { return IsSameName (entry.name, name); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges::IsWrittenOnly
//
////////////////////////////////////////////////////////////////////////////////

bool FolderChanges::IsWrittenOnly (const std::wstring & name) const
{
    auto  found = std::find_if (m_entries.begin(), m_entries.end(), [&name] (const Entry & entry) { return IsSameName (entry.name, name); });



    return found != m_entries.end() && found->isWrittenOnly;
}
