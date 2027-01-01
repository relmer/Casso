#include "Pch.h"

#include "Core/FolderChangeRouter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::Add
//
////////////////////////////////////////////////////////////////////////////////

void FolderChangeRouter::Add (uint64_t id, const std::wstring & folder)
{
    m_folders.push_back (Folder { id, folder });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::Remove
//
////////////////////////////////////////////////////////////////////////////////

void FolderChangeRouter::Remove (uint64_t id)
{
    std::erase_if (m_folders, [id] (const Folder & folder) { return folder.id == id; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::IsSamePath
//
//  The lengths are compared first, which rules out nearly every record of a
//  busy drive without comparing text.
//
////////////////////////////////////////////////////////////////////////////////

bool FolderChangeRouter::IsSamePath (std::wstring_view a, std::wstring_view b)
{
    return a.size() == b.size()
        && (a.empty() || CompareStringOrdinal (a.data(), (int) a.size(), b.data(), (int) b.size(), TRUE) == CSTR_EQUAL);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::IsAtOrBelow
//
////////////////////////////////////////////////////////////////////////////////

bool FolderChangeRouter::IsAtOrBelow (std::wstring_view path, std::wstring_view top)
{
    if (path.size() < top.size() || (path.size() > top.size() && path[top.size()] != L'\\'))
    {
        return false;
    }

    return IsSamePath (path.substr (0, top.size()), top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::GetParent
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view FolderChangeRouter::GetParent (std::wstring_view path)
{
    size_t  slash = path.rfind (L'\\');



    return (slash == std::wstring_view::npos) ? std::wstring_view() : path.substr (0, slash);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::GetEntryName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view FolderChangeRouter::GetEntryName (std::wstring_view path)
{
    size_t  slash = path.rfind (L'\\');



    return (slash == std::wstring_view::npos) ? path : path.substr (slash + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::SetUnknown
//
//  Once the whole folder has to be read again, its other changes add nothing.
//
////////////////////////////////////////////////////////////////////////////////

void FolderChangeRouter::SetUnknown (Delivery & slot)
{
    slot.changes.assign (1, FolderChange());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::RouteChange
//
////////////////////////////////////////////////////////////////////////////////

void FolderChangeRouter::RouteChange (std::vector<Delivery> & slots, std::wstring_view parent, const FolderChange & change) const
{
    size_t  i = 0;



    for (i = 0; i < m_folders.size(); i++)
    {
        bool  isUnknown = !slots[i].changes.empty() && slots[i].changes.front().kind == FolderChange::Kind::Unknown;

        if (!isUnknown && IsSamePath (m_folders[i].path, parent))
        {
            slots[i].changes.push_back (change);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::RouteStructure
//
//  An entry that appeared or went away can be a folder with watched folders
//  in it, or a watched folder itself.
//
////////////////////////////////////////////////////////////////////////////////

void FolderChangeRouter::RouteStructure (std::vector<Delivery> & slots, std::wstring_view path) const
{
    size_t  i = 0;



    for (i = 0; i < m_folders.size(); i++)
    {
        if (IsAtOrBelow (m_folders[i].path, path))
        {
            SetUnknown (slots[i]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::Route
//
//  A rename is two records, one after the other. One without its pair, which
//  happens when the two are in different reads, is a removal or an addition.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FolderChangeRouter::Delivery> FolderChangeRouter::Route (const std::vector<Record> & records) const
{
    std::vector<Delivery>  slots (m_folders.size());
    size_t                 i = 0;



    for (i = 0; i < m_folders.size(); i++)
    {
        slots[i].id = m_folders[i].id;
    }

    for (i = 0; i < records.size(); i++)
    {
        const Record       & record   = records[i];
        std::wstring_view    parent   = GetParent (record.path);
        bool                 isPaired = record.action == Action::RenamedFrom
                                     && i + 1 < records.size()
                                     && records[i + 1].action == Action::RenamedTo
                                     && IsSamePath (parent, GetParent (records[i + 1].path));
        FolderChange         change;

        change.name = GetEntryName (record.path);

        switch (record.action)
        {
            case Action::Added:
            case Action::RenamedTo:    change.kind = FolderChange::Kind::Added;     break;
            case Action::Removed:
            case Action::RenamedFrom:  change.kind = FolderChange::Kind::Removed;   break;
            default:                   change.kind = FolderChange::Kind::Modified;  break;
        }

        if (record.action != Action::Modified)
        {
            RouteStructure (slots, record.path);
        }

        if (isPaired)
        {
            i++;

            change.kind    = FolderChange::Kind::Renamed;
            change.oldName = std::move (change.name);
            change.name    = GetEntryName (records[i].path);

            RouteStructure (slots, records[i].path);
        }

        RouteChange (slots, parent, change);
    }

    std::erase_if (slots, [] (const Delivery & slot) { return slot.changes.empty(); });

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter::RouteUnknown
//
//  For changes that were lost: any folder can have one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FolderChangeRouter::Delivery> FolderChangeRouter::RouteUnknown() const
{
    std::vector<Delivery>  slots;



    for (const Folder & folder : m_folders)
    {
        slots.push_back (Delivery { folder.id, { FolderChange() } });
    }

    return slots;
}
