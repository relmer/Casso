#pragma once

#include "Cc65/Ld65Config.h"
#include "Cc65/Ld65SymbolTable.h"

struct Cc65Library;





//  One module's part of a segment.
struct Ld65Section
{
    size_t              segment = 0;             // index into Ld65Program::segments
    uint32_t            offset  = 0;             // from the start of the segment
    uint32_t            fill    = 0;             // bytes before it, for its alignment
    uint32_t            size    = 0;
    const Cc65Section * source  = nullptr;
};





struct Ld65Module
{
    const Cc65Object          * object  = nullptr;
    const Cc65Library         * library = nullptr;      // the one it is from, or null
    std::vector<Ld65Section>    sections;
    std::vector<size_t>         symbols;                // for each import, its index in the symbol table
    bool                        isValid = true;
};





struct Ld65SectionId
{
    size_t  module  = 0;
    size_t  section = 0;
};





struct Ld65Segment
{
    static constexpr size_t  kNoSegment = SIZE_MAX;
    static constexpr size_t  kNoArea    = SIZE_MAX;

    std::string                 name;
    std::vector<Ld65SectionId>  sections;
    uint32_t                    size         = 0;
    uint32_t                    alignment    = 1;
    Byte                        addressSize  = Cc65Format::kAddressAbsolute;
    Byte                        fillValue    = 0;
    uint32_t                    address      = 0;           // where it runs
    size_t                      area         = kNoArea;     // where it runs, once it is placed
    bool                        isWritten    = false;
    bool                        isReadOnly   = false;
    std::string                 outputFile;                 // empty when it has no bytes in a file
    size_t                      outputOffset = 0;
};





//  A segment in a memory area. `segment` is an index into Ld65Program::segments.
struct Ld65AreaEntry
{
    const Ld65SegmentPlacement  * placement = nullptr;
    size_t                        segment   = 0;
};





struct Ld65Area
{
    const Ld65MemoryArea        * source       = nullptr;
    std::vector<Ld65AreaEntry>    entries;
    uint32_t                      start        = 0;
    uint32_t                      size         = 0;
    uint32_t                      fillLevel    = 0;
    uint64_t                      fileOffset   = 0;
    bool                          isPlaced     = false;
    bool                          isOverflowed = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program
//
//  A link in progress. Module 0 is the linker's: its object starts as the
//  configuration's, and the linker adds the tables, symbols and expressions
//  that it makes.
//
////////////////////////////////////////////////////////////////////////////////

struct Ld65Program
{
    static constexpr size_t  kLinkerModule = 0;

    Cc65Object                linkerObject;
    std::deque<Cc65Section>   linkerSections;          // sources of the linker's sections
    std::vector<Ld65Module>   modules;
    std::vector<size_t>       linkOrder;               // the modules, without the linker's, in the order they are linked
    std::vector<Ld65Segment>  segments;
    std::vector<Ld65Area>     areas;
    std::vector<uint64_t>     fileSizes;               // for each of Ld65Config::files
    Ld65SymbolTable           symbols;

    //  The segment, which is added on its first use.
    size_t  GetSegment  (const std::string & name, Byte addressSize);
    size_t  FindSegment (const std::string & name) const;       // Ld65Segment::kNoSegment when it is missing

    void     AddLinkerConstant (const std::string & name, uint32_t value, const std::vector<uint32_t> & lines);
    void     AddLinkerAddress  (const std::string & name, size_t area, uint32_t offset, const std::vector<uint32_t> & lines);
    int32_t  AddLinkerNode     (Byte op, size_t number);

    //  "main.o", or "apple2.lib(cout.o)" for a module of a library.
    std::string  GetModuleTitle (size_t module) const;

    //  "main.o: main.s(12), main.s(20)", for messages.
    std::string  DescribePlace  (size_t module, const std::vector<uint32_t> & lines) const;

private:
    std::unordered_map<std::string, size_t>  m_segmentIndices;
};
