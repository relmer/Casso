#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/SearchExpression.h"
#include "Seams/ShellVerbs/Win32SearchSources.h"
#include "Seams/ShellVerbs/Win32ShellSearch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeSearchFolder
//
//  A folder in memory for the search tests. Each file has the entry a folder
//  listing returns for it, and text. A search matches each entry as
//  Win32ShellSearch::WalkForNames does, with the text in place of the file's
//  contents. No kind, type or other shell property is available, because
//  Win32SearchSources reads those from the shell.
//
////////////////////////////////////////////////////////////////////////////////

class FakeSearchFolder
{
public:

    static constexpr const wchar_t *  kFolder = L"C:\\Search";



    void Add (const std::wstring & name, const std::wstring & lowerText, DWORD attributes = FILE_ATTRIBUTE_ARCHIVE, uint64_t bytes = 0)
    {
        File  file;



        file.lowerText              = lowerText;
        file.entry.dwFileAttributes = attributes;
        file.entry.nFileSizeLow     = (DWORD) bytes;
        file.entry.nFileSizeHigh    = (DWORD) (bytes >> 32);
        file.entry.ftLastWriteTime  = MakeLocalNoon (kYear, kMonth, kDay);

        wcscpy_s (file.entry.cFileName, name.c_str());

        m_files.push_back (file);
    }



    //  The names of the files that match, in the order they were added.
    std::vector<std::wstring> Search (const std::wstring & query, bool contents = true)
    {
        SearchExpression                    expression = Parse (query, contents);
        std::vector<std::wstring>           names;
        Win32SearchSources::ContentsLoader  loader     = [this] (const std::wstring & path, std::wstring & outText) { return LoadText (path, outText); };



        for (const File & file : m_files)
        {
            std::wstring        path = GetPath (file);
            Win32SearchSources  sources (path, loader);

            if (expression.Matches (Win32ShellSearch::GetFindFacts (path, file.entry, true), sources))
            {
                names.push_back (file.entry.cFileName);
            }
        }

        return names;
    }



    //  The names of the files that match with no file read, as a search lists
    //  first. The rest that need reading are in outUnread, if it isn't null.
    std::vector<std::wstring> SearchListing (const std::wstring & query, std::vector<std::wstring> * outUnread = nullptr)
    {
        SearchExpression           expression = Parse (query);
        std::vector<std::wstring>  names;



        for (const File & file : m_files)
        {
            DeferringSearchSources  sources;
            bool                    matches = expression.Matches (Win32ShellSearch::GetFindFacts (GetPath (file), file.entry, true), sources);

            if (sources.IsNeeded() && outUnread != nullptr)
            {
                outUnread->push_back (file.entry.cFileName);
            }
            else if (matches && !sources.IsNeeded())
            {
                names.push_back (file.entry.cFileName);
            }
        }

        return names;
    }



    //  SearchListing, and then the files it left read, in the order they were
    //  added.
    std::vector<std::wstring> SearchInTwoPasses (const std::wstring & query)
    {
        std::vector<std::wstring>           unread;
        std::vector<std::wstring>           listed     = SearchListing (query, &unread);
        SearchExpression                    expression = Parse (query);
        std::vector<std::wstring>           names;
        Win32SearchSources::ContentsLoader  loader     = [this] (const std::wstring & path, std::wstring & outText) { return LoadText (path, outText); };



        for (const File & file : m_files)
        {
            std::wstring        name = file.entry.cFileName;
            std::wstring        path = GetPath (file);
            Win32SearchSources  sources (path, loader);

            if (std::find (listed.begin(), listed.end(), name) != listed.end()
             || (std::find (unread.begin(), unread.end(), name) != unread.end() && expression.Matches (Win32ShellSearch::GetFindFacts (path, file.entry, true), sources)))
            {
                names.push_back (name);
            }
        }

        return names;
    }



    int GetReadCount() const
    {
        return m_reads;
    }


private:

    struct File
    {
        WIN32_FIND_DATAW  entry = {};
        std::wstring      lowerText;
    };

    static constexpr WORD  kYear  = 2026;
    static constexpr WORD  kMonth = 11;
    static constexpr WORD  kDay   = 5;



    static SearchExpression Parse (const std::wstring & query, bool contents = true)
    {
        SearchExpression::MatchOptions  options;



        options.contents    = contents;
        options.today.year  = kYear;
        options.today.month = kMonth;
        options.today.day   = kDay;

        return SearchExpression::Parse (query, options);
    }



    static std::wstring GetPath (const File & file)
    {
        return std::wstring (kFolder) + L"\\" + file.entry.cFileName;
    }



    //  Noon of a day in this PC's time zone, so the date is that day in any
    //  zone.
    static FILETIME MakeLocalNoon (WORD year, WORD month, WORD day)
    {
        SYSTEMTIME  local = {};
        SYSTEMTIME  utc   = {};
        FILETIME    when  = {};



        local.wYear  = year;
        local.wMonth = month;
        local.wDay   = day;
        local.wHour  = 12;

        TzSpecificLocalTimeToSystemTime (nullptr, &local, &utc);
        SystemTimeToFileTime (&utc, &when);

        return when;
    }



    HRESULT LoadText (const std::wstring & path, std::wstring & outText)
    {
        m_reads++;

        for (const File & file : m_files)
        {
            if (GetPath (file) == path)
            {
                outText = file.lowerText;
                return outText.empty() ? S_FALSE : S_OK;
            }
        }

        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }



    std::vector<File>  m_files;
    int                m_reads = 0;
};
