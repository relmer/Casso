#pragma once

#include "Cc65/Cc65Object.h"





enum class Ld65SegmentType
{
    ReadOnly,
    ReadWrite,
    Bss,
    ZeroPage,
    Overwrite,
};





//  One entry of MEMORY. The expressions are in Ld65Config::module.
struct Ld65MemoryArea
{
    std::string            name;
    std::vector<uint32_t>  lines;
    int32_t                start      = Cc65ExprNode::kNone;
    int32_t                size       = Cc65ExprNode::kNone;
    int32_t                bank       = Cc65ExprNode::kNone;
    bool                   isReadOnly = false;
    bool                   isDefined  = false;     // has __NAME_START__ and the others
    bool                   isFilled   = false;
    Byte                   fillValue  = 0;
    size_t                 file       = 0;         // index into Ld65Config::files
};





//  One entry of SEGMENTS.
struct Ld65SegmentPlacement
{
    std::string            name;
    std::vector<uint32_t>  lines;
    size_t                 loadArea     = 0;       // indices into Ld65Config::areas
    size_t                 runArea      = 0;
    Ld65SegmentType        type         = Ld65SegmentType::ReadWrite;
    uint32_t               align        = 1;
    uint32_t               loadAlign    = 1;
    uint32_t               address      = 0;       // for hasStart and hasOffset
    bool                   hasAlign     = false;
    bool                   hasLoadAlign = false;
    bool                   hasStart     = false;
    bool                   hasOffset    = false;
    bool                   isDefined    = false;   // has __NAME_LOAD__ and the others
    bool                   isOptional   = false;
    bool                   hasFillValue = false;
    Byte                   fillValue    = 0;

    bool  IsBss      () const { return type == Ld65SegmentType::Bss || type == Ld65SegmentType::ZeroPage; }
    bool  IsReadOnly () const { return type == Ld65SegmentType::ReadOnly || type == Ld65SegmentType::Overwrite; }
};





//  A table of constructors, destructors or interruptors. It has no segment
//  when the configuration does not define it.
struct Ld65CondesTable
{
    std::string            segment;
    std::string            label;
    std::string            countLabel;
    std::string            import;                 // a module with an entry also refers to this symbol
    std::vector<uint32_t>  lines;
    bool                   isDecreasing = false;
};





//  An export or a weak entry of SYMBOLS. An import is in Ld65Config::module.
struct Ld65ConfigSymbol
{
    std::string            name;
    std::vector<uint32_t>  lines;
    int32_t                expr        = Cc65ExprNode::kNone;
    Byte                   addressSize = Cc65Format::kAddressAbsolute;
    bool                   isWeak      = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Config
//
//  A linker configuration. `module` has the text's expressions, line numbers
//  and references to symbols, so the linker evaluates them as it does those of
//  an object file.
//
////////////////////////////////////////////////////////////////////////////////

struct Ld65Config
{
    Cc65Object                                             module;
    std::vector<std::string>                               files;       // an empty path is not written
    uint32_t                                               startAddress = 0;    // the value of %S
    std::vector<Ld65MemoryArea>                            areas;
    std::vector<Ld65SegmentPlacement>                      segments;
    std::vector<Ld65ConfigSymbol>                          symbols;
    std::array<Ld65CondesTable, Cc65Format::kCondesTypes>  condes;
};
