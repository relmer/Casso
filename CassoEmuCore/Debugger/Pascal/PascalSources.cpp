#include "Pch.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalDecompiler.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalListingCheck.h"
#include "Debugger/Pascal/PascalListingFinder.h"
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
//  PascalSources::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalSources::Read (const std::string & path, const std::string & text, PascalLoadedListing & outListing, std::string & outError)
{
    HRESULT                        hr     = S_OK;
    std::shared_ptr<PascalSource>  source = std::make_shared<PascalSource>();



    hr = PascalListingReader::Read (text, outListing.listing, outError);
    CHR (hr);

    source->id    = m_nextId++;
    source->path  = path;
    source->file  = GetFilePart (path);
    source->text  = MakeText (outListing.listing);

    for (const PascalListingLine & line : outListing.listing.lines)
    {
        source->places.resize ((size_t) (std::max) (line.number, 0));

        if (!source->places.empty())
        {
            source->places.back() = { line.segment, line.procedure };
        }
    }

    source->declarations = std::make_shared<const PascalDeclarations> (PascalDeclarationParser::Parse (outListing.listing));
    outListing.source    = source;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::IsSameProgram
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::IsSameProgram (const PascalLoadedListing & a, const PascalLoadedListing & b)
{
    return !a.listing.identifier.empty() && a.listing.identifier == b.listing.identifier && a.listing.isUnit == b.listing.isUnit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalSources::Load (const std::string & path, const std::string & text, std::string & outError)
{
    HRESULT              hr     = S_OK;
    PascalLoadedListing  loaded;



    hr = Read (path, text, loaded, outError);
    CHR (hr);

    std::erase_if (m_listings, [&] (const PascalLoadedListing & other)
    {
        return !other.isFromDisk && (IsSameText (other.source->path, path) || IsSameProgram (other, loaded));
    });

    m_listings.push_back (std::move (loaded));
    Publish();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::UpdateDisk
//
//  A listing that is cut short, as when the disk was full, is left out.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::UpdateDisk (const PascalListingFinder & finder)
{
    const std::vector<PascalDiskListing>  & found   = finder.GetFound();
    size_t                                  removed = 0;
    bool                                    isAdded = false;
    auto                                    isSame  = [] (const PascalLoadedListing & listing, const PascalDiskListing & file)
    {
        return listing.isFromDisk && listing.source->path == file.path && listing.date == file.date && listing.text == file.text;
    };



    removed = std::erase_if (m_listings, [&] (const PascalLoadedListing & listing)
    {
        return listing.isFromDisk && finder.HasVolume (listing.volume) &&
               std::ranges::none_of (found, [&] (const PascalDiskListing & file) { return isSame (listing, file); });
    });

    for (const PascalDiskListing & file : found)
    {
        PascalLoadedListing  loaded;
        std::string          error;
        bool                 isThere = std::ranges::any_of (m_listings, [&] (const PascalLoadedListing & listing) { return isSame (listing, file); });
        HRESULT              hr      = isThere ? S_FALSE : Read (file.path, file.text, loaded, error);

        if (hr != S_OK)
        {
            continue;
        }

        loaded.isFromDisk = true;
        loaded.volume     = file.volume;
        loaded.text       = file.text;
        loaded.date       = file.date;
        isAdded           = true;
        m_listings.push_back (std::move (loaded));
    }

    if (removed > 0 || isAdded)
    {
        Publish();
    }

    return removed > 0 || isAdded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::IsReplaced
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSources::IsReplaced (const PascalLoadedListing & listing) const
{
    return listing.isFromDisk && std::ranges::any_of (m_listings, [&listing] (const PascalLoadedListing & other)
    {
        return !other.isFromDisk && other.state != PascalLoadedListing::State::OtherVersion && IsSameProgram (other, listing);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::FindListing
//
////////////////////////////////////////////////////////////////////////////////

const PascalLoadedListing * PascalSources::FindListing (const std::string & path) const
{
    auto  found = std::ranges::find_if (m_listings, [&path] (const PascalLoadedListing & each) { return IsSameText (each.source->path, path); });



    return (found != m_listings.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::Unload
//
////////////////////////////////////////////////////////////////////////////////

void PascalSources::Unload (const std::string & path)
{
    std::erase_if (m_listings, [&path] (const PascalLoadedListing & each) { return !each.isFromDisk && IsSameText (each.source->path, path); });
    Publish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::GetNotice
//
//  With a program compiled again, a listing that was loaded can be of the last
//  version and the one on the disk of this one, and then nothing is wrong.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::GetNotice (const std::set<std::string> & running) const
{
    std::string  used;
    auto         isRunning = [&running] (const PascalLoadedListing & listing) { return std::ranges::any_of (listing.hashes, [&running] (const std::string & hash) { return running.contains (hash); }); };
    auto         hasOther  = [this] (const PascalLoadedListing & listing)
    {
        return std::ranges::any_of (m_listings, [&listing] (const PascalLoadedListing & other)
        {
            return other.state == PascalLoadedListing::State::Matched && IsSameProgram (other, listing);
        });
    };



    for (const PascalLoadedListing & listing : m_listings)
    {
        if (listing.isFromDisk && (!isRunning (listing) || IsReplaced (listing)))
        {
            continue;
        }

        if (listing.state == PascalLoadedListing::State::OtherVersion && !hasOther (listing))
        {
            return DescribeOther (listing);
        }

        if (listing.isFromDisk && listing.state == PascalLoadedListing::State::Matched && used.empty())
        {
            used = std::format ("Using the listing {} from the disk.", listing.source->file);
        }
    }

    return used;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::DescribeOther
//
//  The infobar's text for a listing that isn't used.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::DescribeOther (const PascalLoadedListing & listing)
{
    std::string  program = listing.codeFile.empty() ? listing.listing.identifier : GetFilePart (listing.codeFile);
    std::string  file    = listing.isFromDisk ? "The listing " + listing.source->file : std::string ("This listing");



    return std::format ("{} is {} {}. Casso is showing decompiled Pascal.", file, listing.isOlder ? "older than" : "from a different version of", program);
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
    std::set<std::string>          hashes;
    bool                           isOlder  = false;
    bool                           isFound  = false;
    bool                           isChange = false;



    source->map.Set ({});
    source->procedures.clear();
    source->segments.clear();
    source->numbers.clear();
    source->placed.clear();
    source->interfaces.clear();
    now.codeFile.clear();
    now.hashes.clear();
    now.isOlder = false;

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

        for (const PascalCodeSegment * segment : code)
        {
            hashes.insert (segment->hash);
        }

        if (now.isFromDisk && PascalListingCheck::IsOlder (now.date, file.GetDate()))
        {
            now.reason = std::format ("the date of {} is after the listing's", name);
            isOlder    = true;
        }
        else if (TryAddCode (code, now, *source, ranges))
        {
            now.codeFile = now.codeFile.empty() ? name : now.codeFile;
            continue;
        }

        reason = reason.empty() ? now.reason : reason;
        other  = other.empty()  ? name       : other;
    }

    //  A segment in memory has no identifier, so it is compared by its code
    //  alone, and no date, so a listing on a disk whose program is on one too isn't
    //  compared again.
    if (ranges.empty() && !inMemory.empty() && !(isFound && now.isFromDisk))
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
    now.isOlder  = ranges.empty() && isOlder;

    for (const auto & [hash, number] : source->numbers)
    {
        hashes.insert (hash);
    }

    now.hashes = std::move (hashes);
    source->map.Set (std::move (ranges));

    isChange = now.state != ioListing.state || now.hashes != ioListing.hashes || source->map.GetRanges() != ioListing.source->map.GetRanges();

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
        if (listing.state != PascalLoadedListing::State::OtherVersion && !IsReplaced (listing))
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





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSources::GetShortPath
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalSources::GetShortPath (const PascalSourceList & sources, const PascalSource & source)
{
    bool  isShared = std::ranges::any_of (sources, [&source] (const std::shared_ptr<const PascalSource> & each) { return each->path != source.path && IsSameText (each->file, source.file); });



    return isShared ? source.path : source.file;
}
