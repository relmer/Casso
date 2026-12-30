#include "Pch.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalDecompiler.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalListingCheck.h"
#include "Debugger/Pascal/PascalListingLines.h"
#include "Debugger/Pascal/PascalUnitPlacer.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSource::FindProcedure (const PascalPosition & position) const
{
    auto  found = procedures.find ({ position.segmentHash, position.procedure });



    return (found != procedures.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::FindScope
//
////////////////////////////////////////////////////////////////////////////////

int PascalSource::FindScope (const PascalPosition & position) const
{
    auto  number = numbers.find (position.segmentHash);



    return (declarations != nullptr && number != numbers.end()) ? declarations->FindScope (number->second, position.procedure) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::GetDeclarations
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalDeclarations> PascalSource::GetDeclarations (const std::string & hash) const
{
    auto  found = placed.find (hash);



    return (found != placed.end()) ? found->second : declarations;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::FindScopeAt
//
////////////////////////////////////////////////////////////////////////////////

int PascalSource::FindScopeAt (int line) const
{
    bool  isRow = declarations != nullptr && line > 0 && line <= (int) places.size();



    return isRow ? declarations->FindScope (places[(size_t) line - 1].first, places[(size_t) line - 1].second) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::FindLines
//
////////////////////////////////////////////////////////////////////////////////

std::pair<int, int> PascalSource::FindLines (int segment, int procedure) const
{
    auto  found = std::ranges::find_if (decompiled, [=] (const DecompiledProcedure & each) { return each.segment == segment && each.procedure == procedure; });



    return (found != decompiled.end()) ? std::pair (found->first, found->last) : std::pair (0, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSource::AddBreakableLines
//
////////////////////////////////////////////////////////////////////////////////

void PascalSource::AddBreakableLines (int file, std::set<std::pair<int, int>> & ioLines) const
{
    std::istringstream  rows (map.IsEmpty() ? text : std::string());
    std::string         row;



    for (int line = 1; std::getline (rows, row); line++)
    {
        if (row.find_first_not_of (' ') != std::string::npos)
        {
            ioLines.insert ({ file, line });
        }
    }

    for (const PascalLineRange & range : map.GetRanges())
    {
        ioLines.insert ({ file, range.line });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalSources::Load (const std::string & path, const std::string & text, std::string & outError)
{
    HRESULT                        hr     = S_OK;
    PascalLoadedListing            loaded;
    std::shared_ptr<PascalSource>  source = std::make_shared<PascalSource>();
    auto                           isSame = [&] (const PascalLoadedListing & other)
    {
        return IsSameText (other.source->path, path) ||
               (!loaded.listing.identifier.empty() && other.listing.identifier == loaded.listing.identifier && other.listing.isUnit == loaded.listing.isUnit);
    };



    hr = PascalListingReader::Read (text, loaded.listing, outError);
    CHR (hr);

    source->id    = m_nextId++;
    source->path  = path;
    source->file  = GetFilePart (path);
    source->text  = MakeText (loaded.listing);

    for (const PascalListingLine & line : loaded.listing.lines)
    {
        source->places.resize ((size_t) (std::max) (line.number, 0));

        if (!source->places.empty())
        {
            source->places.back() = { line.segment, line.procedure };
        }
    }

    source->declarations = std::make_shared<const PascalDeclarations> (PascalDeclarationParser::Parse (loaded.listing));
    loaded.source        = source;

    std::erase_if (m_listings, isSame);
    m_listings.push_back (std::move (loaded));
    Publish();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Unload
//
////////////////////////////////////////////////////////////////////////////////

void PascalSources::Unload (const std::string & path)
{
    std::erase_if (m_listings, [&path] (const PascalLoadedListing & each) { return IsSameText (each.source->path, path); });
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::GetNotice
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::GetNotice() const
{
    for (const PascalLoadedListing & listing : m_listings)
    {
        if (listing.state == PascalLoadedListing::State::OtherVersion)
        {
            return std::format ("This listing is from a different version of {}. Casso is showing decompiled Pascal.",
                                listing.codeFile.empty() ? listing.listing.identifier : GetFilePart (listing.codeFile));
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::MakeText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::MakeText (const PascalListing & listing)
{
    std::string  text;
    int          row  = 1;



    for (const PascalListingLine & line : listing.lines)
    {
        for (; row < line.number; row++)
        {
            text += '\n';
        }

        text += line.text;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::GetFilePart
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::GetFilePart (const std::string & path)
{
    size_t  slash = path.find_last_of ("/\\:");



    return (slash != std::string::npos && slash + 1 < path.size()) ? path.substr (slash + 1) : path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::IsSameText
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::IsSameText (std::string_view a, std::string_view b)
{
    return std::ranges::equal (a, b, [] (char x, char y) { return toupper ((unsigned char) x) == toupper ((unsigned char) y); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::AddInterfaces
//
//  The variables of a unit in the program's file are the program's words. A unit that
//  isn't in the file is one of a library's with a data segment of its variables.
//
////////////////////////////////////////////////////////////////////////////////

void PascalSources::AddInterfaces (std::span<const PascalCodeSegment * const> code, PascalSource & ioSource)
{
    std::shared_ptr<PascalDeclarations>  changed = std::make_shared<PascalDeclarations> (*ioSource.declarations);



    for (int scope : changed->extraScopes)
    {
        PascalScope  & unit  = changed->scopes[(size_t) scope];
        auto           found = std::ranges::find (code, unit.segment, &PascalCodeSegment::number);

        if (found != code.end())
        {
            ioSource.interfaces.insert ((*found)->hash);
        }

        for (PascalVariable & variable : unit.variables)
        {
            variable.isPlaced = found != code.end();
        }
    }

    ioSource.declarations = changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::TryAddCode
//
//  Adds the lines' code in one program's segments. False when the listing is not
//  of it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::TryAddCode (
    std::span<const PascalCodeSegment * const>    code,
    PascalLoadedListing                         & ioListing,
    PascalSource                                & ioSource,
    std::vector<PascalLineRange>                & ioRanges)
{
    PCodeCalleeTable              callees;
    PascalListingCheck::Segments  segments;



    if (!PascalListingCheck::TryMatch (ioListing.listing, code, segments, ioListing.reason))
    {
        return false;
    }

    for (const PascalCodeSegment * segment : code)
    {
        callees.AddSegment (*segment);
    }

    for (const auto & [number, segment] : segments)
    {
        auto  name = ioListing.listing.segments.find (number);



        //  A unit linked into two programs is the same code in both.
        if (std::ranges::any_of (ioRanges, [segment] (const PascalLineRange & range) { return range.first.segmentHash == segment->hash; }))
        {
            continue;
        }

        PascalListingLines::AddRanges (ioListing.listing, number, *segment, callees, ioRanges);
        ioSource.numbers[segment->hash] = number;

        if (name != ioListing.listing.segments.end())
        {
            ioSource.segments[segment->hash] = name->second;
        }

        for (const auto & [place, identifier] : ioListing.listing.procedures)
        {
            if (place.first == number)
            {
                ioSource.procedures[{ segment->hash, place.second }] = identifier;
            }
        }

        //  The body of a program or unit has no heading line.
        if (name != ioListing.listing.segments.end())
        {
            ioSource.procedures.try_emplace ({ segment->hash, 1 }, name->second);
        }
    }

    AddInterfaces (code, ioSource);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::MatchListing
//
//  Every file that has the program is compared, since an older version of it can
//  be on another disk. With the program nowhere, a listing that was matched stays
//  so: its disk was taken out. True when the listing's state changed.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::MatchListing (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory, PascalLoadedListing & ioListing)
{
    PascalLoadedListing            now      = ioListing;
    std::shared_ptr<PascalSource>  source   = std::make_shared<PascalSource> (*ioListing.source);
    std::vector<PascalLineRange>   ranges;
    std::string                    reason;
    std::string                    other;
    bool                           isFound  = false;
    bool                           isChange = false;



    source->map.Set ({});
    source->procedures.clear();
    source->segments.clear();
    source->numbers.clear();
    source->placed.clear();
    source->interfaces.clear();
    now.codeFile.clear();

    for (const PascalCodeImage & file : files.GetFiles())
    {
        std::vector<const PascalCodeSegment *>  code;
        std::string                             name = file.GetId().volume + ":" + file.GetId().file;



        for (const PascalCodeSegment & segment : file.GetSegments())
        {
            code.push_back (&segment);
        }

        if (!PascalListingCheck::IsSameProgram (now.listing, code))
        {
            continue;
        }

        isFound = true;

        if (TryAddCode (code, now, *source, ranges))
        {
            now.codeFile = now.codeFile.empty() ? name : now.codeFile;
        }
        else
        {
            reason = reason.empty() ? now.reason : reason;
            other  = other.empty()  ? name       : other;
        }
    }

    //  A segment in memory has no identifier, so it is compared by its code
    //  alone.
    if (ranges.empty() && !inMemory.empty())
    {
        isFound = TryAddCode (inMemory, now, *source, ranges) || isFound;
    }

    if (!isFound)
    {
        return false;
    }

    now.state    = ranges.empty() ? PascalLoadedListing::State::OtherVersion : PascalLoadedListing::State::Matched;
    now.reason   = ranges.empty() ? reason : std::string();
    now.codeFile = ranges.empty() ? other  : now.codeFile;
    source->map.Set (std::move (ranges));

    isChange = now.state != ioListing.state || source->map.GetRanges() != ioListing.source->map.GetRanges();

    if (isChange)
    {
        now.source = source;
        ioListing  = std::move (now);
    }

    return isChange;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::PlaceUnit
//
//  The program with the unit is the one whose listing has the unit's interface and the
//  same file.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalDeclarations> PascalSources::PlaceUnit (
    const PascalLoadedListing                   & listing,
    int                                           segment,
    const PascalCodeSegment                     & linked,
    std::span<const PascalCodeSegment * const>    code,
    const PascalDeclarations                    * program)
{
    auto  unit = std::ranges::find_if (code, [&linked] (const PascalCodeSegment * each) { return PascalUnitPlacer::IsSameCode (linked, *each); });



    return std::make_shared<const PascalDeclarations> (PascalUnitPlacer::Place (*listing.source->declarations, segment, linked, (unit != code.end()) ? *unit : nullptr, program));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::PlaceVariables
//
//  Finds where each program has the variables of the units with a listing. A unit's
//  segment with the Linker's list isn't linked, so no program runs it. True when
//  any variable has another place.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::PlaceVariables (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory)
{
    std::vector<const PascalCodeSegment *>  code (inMemory.begin(), inMemory.end());
    bool                                    isChange = false;



    for (const PascalCodeImage & file : files.GetFiles())
    {
        for (const PascalCodeSegment & segment : file.GetSegments())
        {
            code.push_back (&segment);
        }
    }

    for (PascalLoadedListing & listing : m_listings)
    {
        std::map<std::string, std::shared_ptr<const PascalDeclarations>>  placed;
        bool                                                              isSame = true;



        if (!listing.listing.isUnit || listing.state != PascalLoadedListing::State::Matched)
        {
            continue;
        }

        for (const auto & [hash, number] : listing.source->numbers)
        {
            auto                        linked  = std::ranges::find (code, hash, &PascalCodeSegment::hash);
            const PascalDeclarations  * program = nullptr;

            for (const PascalLoadedListing & other : m_listings)
            {
                program = (!other.listing.isUnit && other.source->interfaces.contains (hash)) ? other.source->declarations.get() : program;
            }

            if (linked != code.end() && (*linked)->variables.empty())
            {
                placed[hash] = PlaceUnit (listing, number, **linked, code, program);
            }
        }

        //  With its disk taken out, a program's code is only in memory, or nowhere.
        for (const auto & [hash, declarations] : listing.source->placed)
        {
            placed.try_emplace (hash, declarations);
        }

        for (const auto & [hash, declarations] : placed)
        {
            auto  before = listing.source->placed.find (hash);

            isSame = isSame && before != listing.source->placed.end() &&
                     std::ranges::equal (before->second->scopes, declarations->scopes, {}, &PascalScope::variables, &PascalScope::variables);
        }

        if (!isSame)
        {
            std::shared_ptr<PascalSource>  source = std::make_shared<PascalSource> (*listing.source);



            source->placed = std::move (placed);
            listing.source = source;
            isChange       = true;
        }
    }

    return isChange;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Match
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::Match (const PascalCodeFiles & files, std::span<const PascalCodeSegment * const> inMemory)
{
    bool  isChange = false;



    for (PascalLoadedListing & listing : m_listings)
    {
        isChange = MatchListing (files, inMemory, listing) || isChange;
    }

    isChange = PlaceVariables (files, inMemory) || isChange;

    if (isChange)
    {
        Publish();
    }

    return isChange;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::HasUnmatched
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::HasUnmatched() const
{
    return std::ranges::any_of (m_listings, [] (const PascalLoadedListing & each) { return each.state != PascalLoadedListing::State::Matched; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::MakeDecompiled
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<PascalSource> PascalSources::MakeDecompiled (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels)
{
    std::shared_ptr<PascalSource>  source = std::make_shared<PascalSource>();
    PascalDecompiledText           text;



    PascalDecompiler::Decompile (file, instructionSet, text, labels);

    source->path     = file.GetId().volume + ":" + file.GetId().file;
    source->file     = file.GetId().file;
    source->codeHash = file.GetId().hash;
    source->isSystem = file.FindSegment (0) != nullptr;
    source->places.resize (text.lines.size());

    for (const std::string & line : text.lines)
    {
        source->text += line + "\n";
    }

    for (const PascalCodeSegment & segment : file.GetSegments())
    {
        source->numbers[segment.hash]  = segment.number;
        source->segments[segment.hash] = segment.name;
    }

    for (const DecompiledProcedure & procedure : text.procedures)
    {
        const PascalCodeSegment  * segment = file.FindSegment (procedure.segment);
        int                        scope   = text.declarations.FindScope (procedure.segment, procedure.procedure);

        if (segment != nullptr && scope >= 0)
        {
            source->procedures[{ segment->hash, procedure.procedure }] = text.declarations.scopes[(size_t) scope].identifier;
        }

        //  A procedure in another one is after it in the list or before it, and
        //  has fewer lines.
        for (int line = procedure.first; line <= procedure.last && line <= (int) source->places.size(); line++)
        {
            std::pair<int, int>        & place = source->places[(size_t) line - 1];
            const DecompiledProcedure  * other = text.Find (place.first, place.second);

            if (other == nullptr || other->last - other->first > procedure.last - procedure.first)
            {
                place = { procedure.segment, procedure.procedure };
            }
        }
    }

    source->decompiled = std::move (text.procedures);
    source->map.Set (std::move (text.ranges));
    source->declarations = std::make_shared<const PascalDeclarations> (std::move (text.declarations));
    source->labels.assign (labels.begin(), labels.end());
    source->generated    = std::make_shared<const PascalDeclarations> (std::move (text.generated));

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::FindDecompiled
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalSources::FindDecompiled (const std::string & codeHash) const
{
    auto  found = std::ranges::find_if (m_decompiled, [&codeHash] (const std::shared_ptr<const PascalSource> & each) { return each->codeHash == codeHash; });



    return (found != m_decompiled.end()) ? *found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::AddDecompiled
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::AddDecompiled (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels)
{
    std::shared_ptr<PascalSource>  source;
    bool                           isNew = FindDecompiled (file.GetId().hash) == nullptr;



    if (isNew)
    {
        source     = MakeDecompiled (file, instructionSet, labels);
        source->id = m_nextId++;

        m_decompiled.push_back (source);
        Publish();
    }

    return isNew;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::UpdateDecompiled
//
////////////////////////////////////////////////////////////////////////////////

void PascalSources::UpdateDecompiled (const PascalCodeImage & file, const Microcode * instructionSet, std::span<const UserLabel> labels)
{
    auto                           found = std::ranges::find_if (m_decompiled, [&file] (const std::shared_ptr<const PascalSource> & each) { return each->codeHash == file.GetId().hash; });
    std::shared_ptr<PascalSource>  source;



    if (found == m_decompiled.end())
    {
        return;
    }

    source     = MakeDecompiled (file, instructionSet, labels);
    source->id = (*found)->id;
    *found     = source;
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Publish
//
////////////////////////////////////////////////////////////////////////////////

void PascalSources::Publish()
{
    std::shared_ptr<PascalSourceList>  all = std::make_shared<PascalSourceList>();



    for (const PascalLoadedListing & listing : m_listings)
    {
        if (listing.state != PascalLoadedListing::State::OtherVersion)
        {
            all->push_back (listing.source);
        }
    }

    all->insert (all->end(), m_decompiled.begin(), m_decompiled.end());

    m_all = all;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalSource * PascalSources::Find (const PascalSourceList & sources, const PascalPosition & position, const PascalLineRange ** outRange)
{
    for (const std::shared_ptr<const PascalSource> & source : sources)
    {
        const PascalLineRange  * range = source->map.Find (position);



        if (range != nullptr)
        {
            *outRange = range;
            return source.get();
        }
    }

    *outRange = nullptr;
    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::HasVariable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::HasVariable (const PascalSourceList & sources, const PascalSyntax & syntax)
{
    std::vector<std::string>  identifiers;
    auto                      hasAny = [&identifiers] (const PascalScope & scope)
    {
        return std::ranges::any_of (identifiers, [&scope] (const std::string & each) { return scope.FindVariable (each) != nullptr; });
    };



    syntax.AddIdentifiers (identifiers);

    return std::ranges::any_of (sources, [&hasAny] (const std::shared_ptr<const PascalSource> & source)
    {
        return source->declarations != nullptr && std::ranges::any_of (source->declarations->scopes, hasAny);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::FindFile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalSources::FindFile (const PascalSourceList & sources, const std::string & file)
{
    auto  path = std::ranges::find_if (sources, [&file] (const std::shared_ptr<const PascalSource> & each) { return IsSameText (each->path, file); });
    auto  part = std::ranges::find_if (sources, [&file] (const std::shared_ptr<const PascalSource> & each) { return IsSameText (each->file, file); });



    return (path != sources.end()) ? *path
         : (part != sources.end()) ? *part
         :                           nullptr;
}
