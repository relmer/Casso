#pragma once

#include "Pch.h"

#include "Core/FolderChange.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChanges
//
//  The entries of one folder to look at again, each once however often it
//  changed.
//
//  An entry specifies only which file to look at, and the disk has what became
//  of it: a file added and then deleted is one entry with no file.
//
////////////////////////////////////////////////////////////////////////////////

class FolderChanges
{
public:

    struct Entry
    {
        std::wstring  name;
        std::wstring  oldName;                  // before a rename, when the folder had it under that name first
        bool          isWrittenOnly = false;    // an existing file or folder, never added, removed or renamed
    };

    FolderChanges () = default;
    explicit FolderChanges (const std::wstring & directory) : m_directory (directory) {}

    void  Merge (const FolderChange & change);

    const std::wstring        & GetDirectory () const { return m_directory; }
    const std::vector<Entry>  & GetEntries   () const { return m_entries; }

    //  Whether the entries aren't known, so the folder has to be read again.
    //  There are no entries then.
    bool  IsUnknown () const { return m_isUnknown; }

    //  Whether the entry changed, or might have.
    bool  IsAffected (const std::wstring & name) const;

    //  Whether the entry was written and nothing else.
    bool  IsWrittenOnly (const std::wstring & name) const;

    //  The folder's path after a rename of it or of a folder above it.
    void  SetDirectory (const std::wstring & directory) { m_directory = directory; }

    //  Past this many, one read of the folder costs less than a look at each.
    static constexpr size_t  kMaxEntries = 256;

private:

    static bool  IsSameName (const std::wstring & a, const std::wstring & b);

    Entry &  GetEntry   (const std::wstring & name, bool isWrittenOnly);
    void     SetUnknown ();

    std::wstring        m_directory;
    std::vector<Entry>  m_entries;
    bool                m_isUnknown = false;
};
