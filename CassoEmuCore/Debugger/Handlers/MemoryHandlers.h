#pragma once

#include "ApplesoftTokenizer.h"
#include "Debugger/IDebugCommandHandler.h"

class IDebugTarget;
class IFileSystem;
struct BinaryImage;
struct BinarySegment;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers
//
//  View and enter: D, MDB, ME, MEB, MEW, ME8, ME16 and the addr:bytes form.
//  Move, compare, fill: M, MM, MC, F. Search: S, MS, SH, @. Files: BLOAD,
//  BSAVE, TSAVE. I/O: IN, INPUT, OUT. And SWITCHES and MAP.
//
//  D with no range continues from where the last dump ended.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    // Rows of eight from first to last, with each row's region.
    static MemoryData  MakeRows (IDebugTarget & target, Word first, Word last);

private:
    static constexpr int   kBytesPerRow     = 8;
    static constexpr int   kDefaultDump     = 64;
    static constexpr Word  kAddressSpace    = 0xFFFF;
    static constexpr Word  kTextPage        = 0x0400;
    static constexpr int   kTextRows        = 24;
    static constexpr int   kTextColumns     = 40;
    static constexpr int   kTextRowGroups   = 8;
    static constexpr Word  kTextGroupStride = 0x0080;
    static constexpr Word  kTextRowOffset   = 0x0028;

    //  Applesoft's pointers past the program that a load sets, apart from
    //  TXTTAB, VARTAB, ARYTAB and STREND: the top of free string space, the
    //  top of memory it starts from, and the end of the program.
    static constexpr Word  kFreTop          = 0x006F;
    static constexpr Word  kMemSiz          = 0x0073;
    static constexpr Word  kPrgEnd          = 0x00AF;

    //  The tokenizer's reason for a program with no lines at all.
    static constexpr const char * kNoLinesReason = "holds no program lines at all";

    static std::string  DescribeListingError (const ApplesoftListingError & error, const char * subject);

    void                Dump          (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         Enter         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         Move          (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         Compare       (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         Fill          (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         Search        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         ShowResults   (DebugSession & session, Reply & reply);
    static void         LoadBinary    (DebugSession & session, const DebugCommand & command, Reply & reply);
    static std::string  LoadCompanion (DebugSession & session, IFileSystem & files, const std::string & name, bool isElf, Reply & reply);
    static size_t       GetLoadCount  (const DebugCommand & command, const BinaryImage & image, const BinarySegment & segment);
    static void         SaveBinary    (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         SaveText      (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void         LoadBasic     (DebugSession & session, const DebugCommand & command, Reply & reply);

    //  A file BASICLOAD reads as it is rather than tokenizing: an AppleSingle
    //  file, or one whose name has CiderPress's #fc for a BAS file. Its
    //  program, and its listing in `content`, for the lines Loaded counts.
    static bool  IsCiderPressBasic (const std::string & name);
    static bool  TryGetPackedBasic (const std::string & name, std::string & content, std::vector<Byte> & bytes, Reply & reply);
    static void  SaveBasic         (DebugSession & session, const DebugCommand & command, Reply & reply);

    //  BASICSAVE for a Business BASIC program: the rows LIST prints.
    static void  SaveBusinessBasic (DebugSession & session, const std::string & name, Reply & reply);

    //  BASICLOAD for Business BASIC, and the writes it shares with
    //  BASICCLEAR: a tokenized program made the one in memory.
    static void  LoadBusinessBasic   (DebugSession & session, const std::string & name, Reply & reply);
    static bool  TryPutBusinessBasic (DebugSession & session, std::span<const Byte> program, Reply & reply);

    //  The lines of a listing that have anything on them, and BASICLOAD's
    //  reply for them.
    static size_t       CountListingLines (const std::string & listing);
    static std::string  FormatLoaded      (size_t lines, size_t bytes, const std::string & pathEcho);

    //  Business BASIC's program after NEW: a line of zero length and number.
    static constexpr Byte  kEmptyBusinessBasic[] = { 0x00, 0x00, 0x00 };
    static void  ClearBasic        (DebugSession & session, Reply & reply);
    static bool  TryPokeWord       (IDebugTarget & target, Word address, Word value, Reply & reply);
    static bool  TryPeekWord       (IDebugTarget & target, Word address, Word & value, Reply & reply);
    static void  ReadIo            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  WriteIo           (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  ShowSwitches      (DebugSession & session, Reply & reply);
    static void  ShowMap           (DebugSession & session, Reply & reply);
    static void  Patch             (DebugSession & session, const DebugCommand & command, Reply & reply);

    static bool  TryPokeRange  (IDebugTarget & target, Word first, std::span<const Byte> bytes, Reply & reply);
    static bool  IsWritable    (const IDebugTarget & target, Word first, size_t count, Reply & reply);
    static bool  TryPeekByte   (IDebugTarget & target, Word address, Byte & value, Reply & reply);
    static void  AddRegionSpan (std::vector<RegionSpan> & spans, Word address, MemoryRegion region);
    static bool  TryGetFiles   (DebugSession & session, Reply & reply, IFileSystem *& files);
    static Word  GetLast       (const DebugCommand & command);
    static Byte  Peek          (IDebugTarget & target, Word address);

    static std::string  Unquote (const std::string & text);

    Word  m_nextDump = 0;
};
