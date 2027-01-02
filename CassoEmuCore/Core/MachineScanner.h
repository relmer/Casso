#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineInfo
//
//  One entry per discovered machine config. `fileName` is the subdirectory
//  name (e.g. "Apple2Plus") used to construct path Machines/<Name>/<Name>.json.
//  `displayName` is the human-readable name pulled from the JSON's "name"
//  field, falling back to `fileName` when the JSON can't be parsed.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineInfo
{
    wstring   displayName;
    wstring   fileName;
    int       releaseYear = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineScanner
//
//  Pure scanner for machine configs laid out as
//  Machines/<Name>/<Name>.json under one of a list of search paths. The
//  first search path that contains a Machines/ directory wins (matches
//  Main.cpp's FindFile semantics so the picker and the loader can never
//  disagree about which config the user picked).
//
//  A subfolder is listed only when `hasEmbeddedConfig` accepts its name. A
//  file written by a newer build can add a machine folder that this build has
//  no config for, and that machine can't be booted.
//
//  The directory lister, file reader and predicate functors are injected. Production
//  callers pass `&MachineScanner::ListDirectory` and `&MachineScanner::ReadFile`;
//  tests pass in-memory fakes.
//
////////////////////////////////////////////////////////////////////////////////

class MachineScanner
{
public:

    using DirectoryLister = std::function<vector<fs::path> (const fs::path &)>;
    using FileReader      = std::function<HRESULT (const fs::path &, string &)>;
    using ConfigPredicate = std::function<bool (const wstring &)>;


    static vector<MachineInfo> Scan (
        const vector<fs::path> & searchPaths,
        const DirectoryLister  & lister,
        const FileReader       & reader,
        const ConfigPredicate  & hasEmbeddedConfig);


    // Resolve `requested` to a discovered machine's canonical fileName,
    // matching case-insensitively. The filesystem is case-insensitive so a
    // mis-cased --machine value (e.g. "apple2e") still loads its config, but
    // the ROM catalog and display-name lookups match names exactly -- so the
    // caller needs the on-disk casing ("Apple2e"). Falls back to `preferred`
    // when `requested` is empty / unmatched and `preferred` was discovered,
    // else the first discovered machine, else `preferred` verbatim. Pure.
    static wstring SelectCanonical (
        const vector<MachineInfo> & discovered,
        std::wstring_view           requested,
        std::wstring_view           preferred);


    // Production lister: returns immediate subdirectories of `dir`, or
    // an empty vector when `dir` isn't a directory.
    static vector<fs::path> ListDirectory (const fs::path & dir);


    // Production reader: slurps the entire text file at `file` into
    // `outText`. Returns E_FAIL on any I/O error.
    static HRESULT ReadFile (const fs::path & file, string & outText);


private:

    static int GetFamilyYear (const std::map<wstring, int> & years, const wstring & fileName);
    static int GetSeries     (const wstring & fileName);
};