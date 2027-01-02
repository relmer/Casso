#pragma once

#include "Pch.h"

#include "Config/IFileSystem.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InMemoryFileSystem
//
//  Test-only `IFileSystem` implementation backed by a `std::map`. Path
//  comparison is case-insensitive (matching Win32 NTFS default) and
//  done after normalizing all backslashes to forward slashes so
//  callers don't have to think about separator style.
//
//  Thread-safety: a single std::mutex serializes every operation.
//  WriteAllText is atomic (the entry either contains the prior content
//  or the new content — never a partial write) and, like the real
//  filesystem, fails with E_ACCESSDENIED on a read-only entry.
//
//  Entries carry per-file metadata (read-only flag, modified stamp)
//  so FileBrowseModel and the write-protect toggle are testable; the
//  Set* helpers below let tests stage that state directly.
//
//  Header-only on purpose; lives only in the test binary.
//
////////////////////////////////////////////////////////////////////////////////

class InMemoryFileSystem : public IFileSystem
{
public:
    HRESULT ReadAllText          (const std::wstring & path,
                                  std::string        & outContent) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        std::wstring                 key  = Normalize (path);
        auto                         it   = m_files.find (key);

        outContent.clear();

        if (it == m_files.end())
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        if (FAILED (it->second.readError))
        {
            return it->second.readError;
        }

        outContent = it->second.content;
        return S_OK;
    }


    HRESULT WriteAllText         (const std::wstring & path,
                                  const std::string  & content) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        std::wstring                 key  = Normalize (path);
        auto                         it   = m_files.find (key);

        if (it != m_files.end() && it->second.readOnly)
        {
            return E_ACCESSDENIED;
        }

        m_files[key].content  = content;
        m_files[key].original = NormalizeSeparators (path);
        return S_OK;
    }


    HRESULT AppendAllText        (const std::wstring & path,
                                  const std::string  & content) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        std::wstring                 key  = Normalize (path);
        auto                         it   = m_files.find (key);

        if (it != m_files.end() && it->second.readOnly)
        {
            return E_ACCESSDENIED;
        }

        m_files[key].content  += content;
        m_files[key].original  = NormalizeSeparators (path);
        return S_OK;
    }


    bool    Exists               (const std::wstring & path) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        return m_files.find (Normalize (path)) != m_files.end();
    }


    //  A folder exists here while any file is under it.
    bool    DirectoryExists      (const std::wstring & path) override
    {
        std::lock_guard<std::mutex>  lock   (m_mutex);
        std::wstring                 prefix = Normalize (path);

        if (!prefix.empty() && prefix.back() != L'/')
        {
            prefix += L'/';
        }

        return m_directories.contains (Normalize (path))
            || std::any_of (m_files.begin(), m_files.end(), [&prefix] (const auto & kv) { return kv.first.compare (0, prefix.size(), prefix) == 0; });
    }


    HRESULT MakeDirectory        (const std::wstring & path) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        m_directories.insert (Normalize (path));
        return S_OK;
    }


    HRESULT Delete               (const std::wstring & path) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        m_files.erase (Normalize (path));
        return S_OK;
    }


    HRESULT EnumerateFiles       (const std::wstring        & directory,
                                  std::vector<std::wstring> & outFilenames) override
    {
        std::lock_guard<std::mutex>  lock   (m_mutex);
        std::wstring                 prefix = Normalize (directory);

        outFilenames.clear();

        if (!prefix.empty() && prefix.back() != L'/')
        {
            prefix += L'/';
        }

        for (const auto & kv : m_files)
        {
            if (kv.first.compare (0, prefix.size(), prefix) == 0)
            {
                std::wstring  remainder = kv.first.substr (prefix.size());
                if (remainder.find (L'/') == std::wstring::npos &&
                    !remainder.empty())
                {
                    outFilenames.push_back (remainder);
                }
            }
        }

        return S_OK;
    }


    HRESULT EnumerateDirectories (const std::wstring        & directory,
                                  std::vector<std::wstring> & outDirNames) override
    {
        std::lock_guard<std::mutex>  lock   (m_mutex);
        std::wstring                 prefix = Normalize (directory);
        std::set<std::wstring>       unique;

        outDirNames.clear();

        if (!prefix.empty() && prefix.back() != L'/')
        {
            prefix += L'/';
        }

        for (const auto & kv : m_files)
        {
            if (kv.first.compare (0, prefix.size(), prefix) == 0)
            {
                std::wstring  remainder = kv.first.substr (prefix.size());
                size_t        slashPos  = remainder.find (L'/');

                if (slashPos != std::wstring::npos && slashPos > 0)
                {
                    unique.insert (remainder.substr (0, slashPos));
                }
            }
        }

        outDirNames.assign (unique.begin(), unique.end());
        return S_OK;
    }


    HRESULT EnumerateEntries     (const std::wstring           & directory,
                                  std::vector<FileSystemEntry> & outEntries) override
    {
        return ListEntries (directory, false, outEntries);
    }


    HRESULT EnumerateAllEntries  (const std::wstring           & directory,
                                  std::vector<FileSystemEntry> & outEntries) override
    {
        m_fullListings++;

        return ListEntries (directory, true, outEntries);
    }


    HRESULT FindEntry            (const std::wstring & directory,
                                  const std::wstring & name,
                                  FileSystemEntry    & outEntry,
                                  bool               & outFound) override
    {
        std::vector<FileSystemEntry>  entries;
        HRESULT                       hr = ListEntries (directory, true, entries);

        outEntry = FileSystemEntry();
        outFound = false;

        for (const FileSystemEntry & entry : entries)
        {
            if (_wcsicmp (entry.name.c_str(), name.c_str()) == 0)
            {
                outEntry = entry;
                outFound = true;
            }
        }

        return hr;
    }


    //  How many times a whole folder was listed with EnumerateAllEntries.
    int  GetFullListingCount () const { return m_fullListings; }


    HRESULT ListEntries          (const std::wstring           & directory,
                                  bool                           includeHidden,
                                  std::vector<FileSystemEntry> & outEntries)
    {
        std::lock_guard<std::mutex>  lock   (m_mutex);
        std::wstring                 prefix = Normalize (directory);
        std::set<std::wstring>       dirs;

        outEntries.clear();

        if (!prefix.empty() && prefix.back() != L'/')
        {
            prefix += L'/';
        }

        for (const auto & kv : m_files)
        {
            if (kv.first.compare (0, prefix.size(), prefix) != 0)
            {
                continue;
            }

            // Display names come from the case-preserved original path; the
            // normalized key and the original are position-aligned because
            // normalization never changes length.
            std::wstring  remainder = kv.second.original.substr (prefix.size());
            size_t        slashPos  = remainder.find (L'/');

            if (remainder.empty())
            {
                continue;
            }

            if (slashPos == std::wstring::npos)
            {
                FileSystemEntry  entry;

                entry.name         = remainder;
                entry.isFolder     = false;
                entry.sizeBytes    = kv.second.content.size();
                entry.modifiedUnix = kv.second.modifiedUnix;
                entry.isHidden     = kv.second.hidden;
                entry.isSystem     = kv.second.system;
                entry.isCompressed = kv.second.compressed;

                if (!includeHidden && (entry.isHidden || entry.isSystem))
                {
                    continue;
                }

                outEntries.push_back (std::move (entry));
            }
            else if (slashPos > 0)
            {
                dirs.insert (remainder.substr (0, slashPos));
            }
        }

        for (const std::wstring & d : dirs)
        {
            FileSystemEntry  entry;
            auto             time = m_folderTimes.find (Normalize (prefix + d));

            entry.name     = d;
            entry.isFolder = true;

            if (time != m_folderTimes.end())
            {
                entry.modifiedUnix = time->second;
            }

            outEntries.push_back (std::move (entry));
        }

        return S_OK;
    }


    HRESULT GetReadOnlyAttribute (const std::wstring & path,
                                  bool               & outReadOnly) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));

        outReadOnly = false;

        if (it == m_files.end())
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        outReadOnly = it->second.readOnly;
        return S_OK;
    }


    HRESULT SetReadOnlyAttribute (const std::wstring & path,
                                  bool                 readOnly) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));

        if (it == m_files.end())
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        it->second.readOnly = readOnly;
        return S_OK;
    }


    // A junction: `path` and everything under it resolves to `target`.
    HRESULT ResolveFinalPath     (const std::wstring & path,
                                  std::wstring       & outPath) override
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        std::wstring                 key  = Normalize (path);

        outPath = path;

        for (const auto & [from, to] : m_links)
        {
            bool  under = key == from || (key.size() > from.size() && key.compare (0, from.size(), from) == 0 && key[from.size()] == L'/');

            if (under)
            {
                outPath = to + path.substr (from.size());
            }
        }

        return S_OK;
    }


    // Test-only helpers

    void        AddLink     (const std::wstring & path, const std::wstring & target)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        m_links[Normalize (path)] = target;
    }


    size_t      FileCount   ()
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        return m_files.size();
    }


    std::string PeekContent (const std::wstring & path)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));
        if (it == m_files.end())
        {
            return std::string();
        }

        return it->second.content;
    }


    void        SetModifiedUnix (const std::wstring & path, int64_t modifiedUnix)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));
        if (it != m_files.end())
        {
            it->second.modifiedUnix = modifiedUnix;
        }
    }


    //  Every read of the file fails with hr, as one another process has
    //  open without read sharing does; S_OK reads it again.
    void        SetReadError (const std::wstring & path, HRESULT hr)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));
        if (it != m_files.end())
        {
            it->second.readError = hr;
        }
    }


    void        SetFolderModifiedUnix (const std::wstring & path, int64_t modifiedUnix)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        m_folderTimes[Normalize (path)] = modifiedUnix;
    }


    void        SetAttributes (const std::wstring & path, bool hidden, bool system, bool compressed)
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        auto                         it   = m_files.find (Normalize (path));
        if (it != m_files.end())
        {
            it->second.hidden     = hidden;
            it->second.system     = system;
            it->second.compressed = compressed;
        }
    }


    void        Clear       ()
    {
        std::lock_guard<std::mutex>  lock (m_mutex);
        m_files.clear();
    }


private:
    struct Entry
    {
        std::string   content;
        std::wstring  original;       // case-preserved path, separators unified
        bool          readOnly     = false;
        int64_t       modifiedUnix = 0;
        HRESULT       readError    = S_OK;
        bool          hidden       = false;
        bool          system       = false;
        bool          compressed   = false;
    };


    static std::wstring Normalize (const std::wstring & path)
    {
        std::wstring  result = path;

        for (wchar_t & ch : result)
        {
            if (ch == L'\\')
            {
                ch = L'/';
            }
            else if (ch >= L'A' && ch <= L'Z')
            {
                ch = (wchar_t) (ch - L'A' + L'a');
            }
        }

        return result;
    }


    static std::wstring NormalizeSeparators (const std::wstring & path)
    {
        std::wstring  result = path;

        for (wchar_t & ch : result)
        {
            if (ch == L'\\')
            {
                ch = L'/';
            }
        }

        return result;
    }


    std::mutex                            m_mutex;
    std::map<std::wstring, Entry>         m_files;
    std::map<std::wstring, int64_t>       m_folderTimes;
    std::atomic<int>                      m_fullListings = 0;
    std::set<std::wstring>                m_directories;
    std::map<std::wstring, std::wstring>  m_links;
};
