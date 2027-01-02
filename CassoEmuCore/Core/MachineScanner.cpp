#include "Pch.h"

#include "MachineScanner.h"
#include "JsonParser.h"
#include "JsonValue.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractFields
//
//  Pulls the "name" and "releaseYear" fields out of a machine config
//  JSON blob. Returns empty / 0 when either is missing or unparseable
//  -- the caller treats absent "name" as "fall back to the
//  subdirectory name" and absent "releaseYear" as "sort to the end".
//
////////////////////////////////////////////////////////////////////////////////

static void ExtractFields (const string  & jsonText,
                           wstring       & outDisplayName,
                           int           & outReleaseYear)
{
    HRESULT         hr         = S_OK;
    string          name;
    int             year       = 0;
    JsonValue       root;
    JsonParseError  parseError;



    outDisplayName.clear();
    outReleaseYear = 0;

    hr = JsonParser::Parse (jsonText, root, parseError);
    CHR (hr);

    hr = root.GetString ("name", name);
    if (SUCCEEDED (hr))
    {
        outDisplayName = TextEncoding::Utf8ToWide (std::string (name));
    }

    hr = root.GetInt ("releaseYear", year);
    if (SUCCEEDED (hr))
    {
        outReleaseYear = year;
    }


Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineScanner::GetFamilyYear
//
//  The release year of the machine `fileName` is a variant of: Apple2e for
//  Apple2eEnhanced, Apple2c for Apple2cPlus, Apple2 for Apple2Plus. A
//  machine that isn't a listed machine's variant is its own family.
//
////////////////////////////////////////////////////////////////////////////////

int MachineScanner::GetFamilyYear (const std::map<wstring, int> & years, const wstring & fileName)
{
    int  year = years.contains (fileName) ? years.at (fileName) : INT_MAX;



    for (const wchar_t * suffix : { L"Enhanced", L"Plus" })
    {
        wstring  base = fileName;

        if (base.ends_with (suffix))
        {
            base.resize (base.size() - wcslen (suffix));
        }

        if (base != fileName && years.contains (base))
        {
            year = years.at (base);
        }
    }

    return year;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineScanner::GetSeries
//
//  The series number in a machine's file name: 2 for Apple2e and 3 for
//  Apple3Plus. INT_MAX for a file name without a number.
//
////////////////////////////////////////////////////////////////////////////////

int MachineScanner::GetSeries (const wstring & fileName)
{
    size_t  first  = fileName.find_first_of (L"0123456789");
    size_t  last   = first;
    int     series = INT_MAX;



    if (first != wstring::npos)
    {
        last   = fileName.find_first_not_of (L"0123456789", first);
        series = _wtoi (fileName.substr (first, last == wstring::npos ? last : last - first).c_str());
    }

    return series;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scan
//
//  Walks each search path looking for a Machines/ directory. The first
//  one found wins. Within it, each immediate subdirectory <Name>/ is
//  expected to contain <Name>.json. The JSON's "name" field becomes the
//  display name; if the JSON is missing or unparseable, falls back to
//  the subdirectory name. Subdirectories without a matching .json are
//  silently skipped (they may belong to a different asset family).
//
////////////////////////////////////////////////////////////////////////////////

vector<MachineInfo> MachineScanner::Scan (
    const vector<fs::path>                & searchPaths,
    const MachineScanner::DirectoryLister & lister,
    const MachineScanner::FileReader      & reader,
    const MachineScanner::ConfigPredicate & hasEmbeddedConfig)
{
    vector<MachineInfo>     results;
    std::map<wstring, int>  years;



    for (const auto & basePath : searchPaths)
    {
        vector<fs::path>  subDirs;

        fs::path          machinesDir = basePath / "Machines";
        subDirs = lister (machinesDir);

        if (subDirs.empty())
        {
            continue;
        }

        for (const auto & subDir : subDirs)
        {
            MachineInfo  info;
            string       jsonText;
            wstring      name;
            HRESULT      hrRead   = S_OK;
            fs::path     jsonPath = subDir / (subDir.filename().string() + ".json");
            bool         isKnown  = hasEmbeddedConfig (subDir.filename().wstring());

            if (!isKnown)
            {
                continue;
            }

            hrRead = reader (jsonPath, jsonText);

            if (FAILED (hrRead))
            {
                continue;
            }

            info.fileName    = subDir.filename().wstring();
            ExtractFields (jsonText, name, info.releaseYear);
            info.displayName = name.empty() ? info.fileName : name;

            results.push_back (move (info));
        }

        // First search path containing a non-empty Machines/ wins.
        break;
    }

    // Sort by series, so the Apple /// machines follow every Apple II, then
    // chronologically by releaseYear (ascending), then by display name as
    // a tiebreaker. Machines without a releaseYear sort to the
    // end so old configs without the field don't move ahead of the
    // embedded defaults. A variant, such as Apple2eEnhanced, sorts right
    // after the machine it is a variant of, Apple2e.
    for (const MachineInfo & info : results)
    {
        years[info.fileName] = info.releaseYear > 0 ? info.releaseYear : INT_MAX;
    }

    std::sort (results.begin(), results.end(),
               [&years] (const MachineInfo & a, const MachineInfo & b)
    {
        int  aYear   = a.releaseYear > 0 ? a.releaseYear : INT_MAX;
        int  bYear   = b.releaseYear > 0 ? b.releaseYear : INT_MAX;
        int  aFamily = GetFamilyYear (years, a.fileName);
        int  bFamily = GetFamilyYear (years, b.fileName);
        int  aSeries = GetSeries (a.fileName);
        int  bSeries = GetSeries (b.fileName);

        if (aSeries != bSeries) { return aSeries < bSeries; }
        if (aFamily != bFamily) { return aFamily < bFamily; }
        if (aYear != bYear)     { return aYear < bYear; }
        return a.displayName < b.displayName;
    });

    return results;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EqualsIgnoreCaseAscii
//
//  ASCII case-insensitive compare of two wide strings. Machine identifiers
//  are ASCII ("Apple2e", "Apple2Plus"), so folding A-Z per code unit is
//  sufficient and avoids a locale dependency.
//
////////////////////////////////////////////////////////////////////////////////

static bool EqualsIgnoreCaseAscii (std::wstring_view a, std::wstring_view b)
{
    bool  equal = (a.size() == b.size());



    for (size_t i = 0; equal && i < a.size(); ++i)
    {
        wchar_t  ca = (a[i] >= L'A' && a[i] <= L'Z') ? (wchar_t) (a[i] + (L'a' - L'A')) : a[i];
        wchar_t  cb = (b[i] >= L'A' && b[i] <= L'Z') ? (wchar_t) (b[i] + (L'a' - L'A')) : b[i];

        equal = (ca == cb);
    }

    return equal;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectCanonical
//
//  Resolve `requested` to a discovered machine's canonical fileName so a
//  mis-cased --machine value still selects the right config and downstream
//  exact-match lookups (ROM catalog, display name) agree. See the header
//  for the fallback order.
//
////////////////////////////////////////////////////////////////////////////////

wstring MachineScanner::SelectCanonical (
    const vector<MachineInfo> & discovered,
    std::wstring_view           requested,
    std::wstring_view           preferred)
{
    wstring  result;



    if (!requested.empty())
    {
        for (const MachineInfo & info : discovered)
        {
            if (EqualsIgnoreCaseAscii (info.fileName, requested))
            {
                result = info.fileName;
                break;
            }
        }
    }

    if (result.empty())
    {
        for (const MachineInfo & info : discovered)
        {
            if (info.fileName == preferred)
            {
                result = info.fileName;
                break;
            }
        }
    }

    if (result.empty() && !discovered.empty())
    {
        result = discovered.front().fileName;
    }

    if (result.empty())
    {
        result = wstring (preferred);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListDirectory
//
////////////////////////////////////////////////////////////////////////////////

vector<fs::path> MachineScanner::ListDirectory (const fs::path & dir)
{
    vector<fs::path>  out;
    error_code        ec;



    if (fs::is_directory (dir, ec))
    {
        for (const auto & entry : fs::directory_iterator (dir, ec))
        {
            if (entry.is_directory (ec))
            {
                out.push_back (entry.path());
            }
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineScanner::ReadFile (const fs::path & file, string & outText)
{
    HRESULT       hr       = S_OK;
    stringstream  ss;
    bool          readWell = false;
    ifstream      stream (file);



    readWell = stream.good();
    CBR (readWell);

    ss << stream.rdbuf();
    outText = ss.str();


Error:
    return hr;
}
