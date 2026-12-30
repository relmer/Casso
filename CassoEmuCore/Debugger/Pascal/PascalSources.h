#pragma once

#include "Pch.h"
#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalSyntax.h"
#include "Debugger/Pascal/PascalUserLabels.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Debugger/Pascal/PascalSourceMap.h"

class  Microcode;
class  PascalCodeFiles;
class  PascalCodeImage;
class  PascalListingFinder;
struct PascalDiskListing;
struct PascalCodeSegment;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource
//
//  Pascal text the source view opens, with the p-code of each of its lines. The
//  id is the same for as long as the listing is loaded. A row of the text is a
//  listing's line number, and a number the listing doesn't have is an empty row.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalSource
{
    int                                                  id = 0;
    std::string                                          path;            // UTF-8, or VOLUME:FILE
    std::string                                          file;            // the last part of the path
    std::string                                          text;
    PascalSourceMap                                      map;
    std::map<std::pair<std::string, int>, std::string>   procedures;      // identifiers, by the segment's hash and the number
    std::map<std::string, std::string>                   segments;        // identifiers, by hash
    std::map<std::string, int>                           numbers;         // the listing's numbers of its segments, by hash
    std::vector<std::pair<int, int>>                     places;          // each row's segment and procedure
    std::vector<DecompiledProcedure>                     decompiled;
    std::shared_ptr<const PascalDeclarations>            declarations;
    std::shared_ptr<const PascalDeclarations>            generated;       // those of decompiled Pascal with none of the user's labels
    std::vector<UserLabel>                               labels;

    //  Of a unit's listing: the declarations with its variables where each program
    //  it is linked into has them, by the hash of the unit's segment there.
    std::map<std::string, std::shared_ptr<const PascalDeclarations>>  placed;

    //  Of a program's listing: the hashes of the units it has the interfaces of.
    std::set<std::string>                                interfaces;

    //  For Pascal made from the p-code: the hash of the code file, and whether
    //  that is the operating system's.
    std::string                                          codeHash;
    bool                                                 isSystem = false;

    bool         IsDecompiled      () const { return !codeHash.empty(); }

    std::string  FindProcedure     (const PascalPosition & position) const;

    //  The declarations for code of the segment with the hash.
    std::shared_ptr<const PascalDeclarations>  GetDeclarations (const std::string & hash) const;

    //  The scope of a procedure's declarations, or of a row's, -1 for none.
    int          FindScope         (const PascalPosition & position) const;
    int          FindScopeAt       (int line) const;

    //  A decompiled procedure's first and last lines, with the procedures in it.
    std::pair<int, int>  FindLines (int segment, int procedure) const;

    //  The lines with code, each with `file`. While the program isn't found it
    //  is every line with text, since a breakpoint moves to the next code then.
    void         AddBreakableLines (int file, std::set<std::pair<int, int>> & ioLines) const;
};

using PascalSourceList = std::vector<std::shared_ptr<const PascalSource>>;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLoadedListing
//
//  A listing that was loaded or is on a mounted disk. It waits until its program is
//  found, and one that is of another version of the program is not used.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLoadedListing
{
    enum class State
    {
        Waiting,
        Matched,
        OtherVersion,
    };

    PascalListing                        listing;
    State                                state = State::Waiting;
    std::string                          reason;       // of OtherVersion
    std::string                          codeFile;     // the program's file, VOLUME:FILE, or empty
    std::shared_ptr<const PascalSource>  source;
    std::set<std::string>                hashes;       // of the segments it was compared with

    //  Of a listing on a disk: what the disk has, and whether its code file has a
    //  later date.
    bool                                 isFromDisk = false;
    std::string                          volume;
    std::string                          text;
    Word                                 date       = 0;
    bool                                 isOlder    = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources
//
//  The Pascal text a debug session has: the listings that were loaded, matched
//  with the code on the mounted disks or in memory, and the Pascal made from the
//  code files with none. A lookup is by the hash of a
//  segment's code, so a line is never that of a program that was compiled again.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSources
{
public:
    //  Reads a listing in place of one with the same path or of the same
    //  program. It has no code until Match finds its program.
    HRESULT                                     Load           (const std::string & path, const std::string & text, std::string & outError);

    void                                        Unload         (const std::string & path);

    //  Adds the listings on the mounted disks, and removes those no longer there.
    //  One on a disk that was taken out stays, since its program can be running.
    //  True when anything changed.
    bool                                        UpdateDisk     (const PascalListingFinder & finder);

    //  Whether a listing on a disk isn't used because one of the same program was
    //  loaded.
    bool                                        IsReplaced     (const PascalLoadedListing & listing) const;
    const PascalLoadedListing                 * FindListing    (const std::string & path) const;

    //  Compares every listing with the code files, and one whose program is in
    //  no file with the segments in memory. True when anything changed.
    bool                                        Match          (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory);
    bool                                        HasUnmatched   () const;

    //  Adds the Pascal made from a code file. False when it is there already.
    bool                                        AddDecompiled  (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels = {});

    //  Makes the Pascal again when it is there, for other labels. Its id and
    //  its lines' numbers are the same.
    void                                 UpdateDecompiled (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels);
    std::shared_ptr<const PascalSource>  FindDecompiled   (const std::string & codeHash) const;

    static std::shared_ptr<PascalSource>        MakeDecompiled (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels = {});

    const std::vector<PascalLoadedListing>    & GetListings    () const { return m_listings; }

    //  The text of the infobar for a listing that is not used, or else for one on a
    //  disk that is, empty for neither. `running` has the hashes of the running
    //  program's segments. A listing on a disk has a text only for that program.
    std::string                                 GetNotice      (const std::set<std::string> & running) const;
    static std::string                          DescribeOther  (const PascalLoadedListing & listing);

    //  Every source but those of another version, the listings before the
    //  decompiled ones. The list is replaced, not changed, so the panes' thread
    //  can read it.
    std::shared_ptr<const PascalSourceList>     GetAll         () const { return m_all; }

    //  The source with a line of the position, and that line's range. Null for
    //  none.
    static const PascalSource *                 Find           (const PascalSourceList & sources, const PascalPosition & position, const PascalLineRange ** outRange);

    //  Whether an expression has a variable that a source declares.
    static bool                                 HasVariable    (const PascalSourceList & sources, const PascalSyntax & syntax);

    //  By path, or by the last part of one, in any case.
    static std::shared_ptr<const PascalSource>  FindFile       (const PascalSourceList & sources, const std::string & file);

    //  What FindFile finds the source by: the last part of its path, or the path
    //  when another source has the same last part.
    static std::string                          GetShortPath   (const PascalSourceList & sources, const PascalSource & source);

private:
    HRESULT                                           Read           (const std::string & path, const std::string & text, PascalLoadedListing & outListing, std::string & outError);
    static bool                                       IsSameProgram  (const PascalLoadedListing & a, const PascalLoadedListing & b);
    static std::string                                MakeText       (const PascalListing & listing);
    static std::string                                GetFilePart    (const std::string & path);
    static bool                                       IsSameText     (std::string_view a, std::string_view b);
    static bool                                       MatchListing   (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory, PascalLoadedListing & ioListing);
    bool                                              PlaceVariables (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory);
    static std::shared_ptr<const PascalDeclarations>  PlaceUnit      (const PascalLoadedListing & listing, int segment, const PascalCodeSegment & linked, std::span<const PascalCodeSegment * const> code, const PascalDeclarations * program);
    static void                                       AddInterfaces  (std::span<const PascalCodeSegment * const> code, PascalSource & ioSource);
    static bool                                       TryAddCode     (std::span<const PascalCodeSegment * const> code, PascalLoadedListing & ioListing, PascalSource & ioSource, std::vector<PascalLineRange> & ioRanges);
    void                                              Publish        ();

    std::vector<PascalLoadedListing>         m_listings;
    PascalSourceList                         m_decompiled;
    std::shared_ptr<const PascalSourceList>  m_all    = std::make_shared<const PascalSourceList>();
    int                                      m_nextId = 1;
};
