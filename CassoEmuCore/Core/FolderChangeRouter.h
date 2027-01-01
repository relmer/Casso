#pragma once

#include "Pch.h"

#include "Core/FolderChange.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouter
//
//  Finds the changes in a few watched folders among every change on a drive.
//
//  A change to an entry goes to the folder that contains it. A folder that is
//  moved or deleted, along with everything in it, produces one record for the
//  top folder only, so each watched folder at or below it gets an unknown
//  change.
//
//  Paths are relative to the root of the drive, with no leading separator. The
//  root is an empty path.
//
////////////////////////////////////////////////////////////////////////////////

class FolderChangeRouter
{
public:

    enum class Action
    {
        Added,
        Removed,
        Modified,
        RenamedFrom,
        RenamedTo,
    };

    struct Record
    {
        Action             action = Action::Modified;
        std::wstring_view  path;
    };

    struct Delivery
    {
        uint64_t                   id = 0;
        std::vector<FolderChange>  changes;
    };

    void  Add    (uint64_t id, const std::wstring & folder);
    void  Remove (uint64_t id);

    bool  IsEmpty () const { return m_folders.empty(); }

    //  One delivery for each folder that has changes, in the order added.
    std::vector<Delivery>  Route        (const std::vector<Record> & records) const;
    std::vector<Delivery>  RouteUnknown () const;

private:

    struct Folder
    {
        uint64_t      id = 0;
        std::wstring  path;
    };

    static bool               IsSamePath   (std::wstring_view a, std::wstring_view b);
    static bool               IsAtOrBelow  (std::wstring_view path, std::wstring_view top);
    static std::wstring_view  GetParent    (std::wstring_view path);
    static std::wstring_view  GetEntryName (std::wstring_view path);

    //  `slots` has one delivery for each folder, in the same order.
    void  RouteChange    (std::vector<Delivery> & slots, std::wstring_view parent, const FolderChange & change) const;
    void  RouteStructure (std::vector<Delivery> & slots, std::wstring_view path) const;

    static void  SetUnknown (Delivery & slot);

    std::vector<Folder>  m_folders;
};
