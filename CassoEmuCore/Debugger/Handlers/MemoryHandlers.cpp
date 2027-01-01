#include "Pch.h"

#include "Debugger/Handlers/MemoryHandlers.h"

#include "Config/IFileSystem.h"
#include "Core/TextEncoding.h"
#include "ApplesoftTokenizer.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/BusinessBasicTokenizer.h"
#include "Debugger/BinaryImageReader.h"
#include "Debugger/DebugSession.h"
#include "Debugger/MemoryMap.h"
#include "Sha1.h"
#include "Utils.h"
#include "Core/AppleSingleCodec.h"
#include "Ui/Debugger/DroppedFiles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::DumpMemory:        Dump         (session, command, reply); return true;
    case DebugVerb::EnterBytes:
    case DebugVerb::EnterWords:        Enter        (session, command, reply); return true;
    case DebugVerb::PatchBytes:        Patch        (session, command, reply); return true;
    case DebugVerb::MoveMemory:        Move         (session, command, reply); return true;
    case DebugVerb::CompareMemory:     Compare      (session, command, reply); return true;
    case DebugVerb::FillMemory:        Fill         (session, command, reply); return true;
    case DebugVerb::SearchMemory:
    case DebugVerb::SearchHex:         Search       (session, command, reply); return true;
    case DebugVerb::ShowSearchResults: ShowResults  (session, reply);          return true;
    case DebugVerb::LoadBinary:        LoadBinary   (session, command, reply); return true;
    case DebugVerb::SaveBinary:        SaveBinary   (session, command, reply); return true;
    case DebugVerb::LoadBasic:         LoadBasic    (session, command, reply); return true;
    case DebugVerb::SaveBasic:         SaveBasic    (session, command, reply); return true;
    case DebugVerb::ClearBasic:        ClearBasic   (session, reply);          return true;
    case DebugVerb::SaveText:          SaveText     (session, command, reply); return true;
    case DebugVerb::ReadIo:            ReadIo       (session, command, reply); return true;
    case DebugVerb::WriteIo:           WriteIo      (session, command, reply); return true;
    case DebugVerb::ShowSwitches:      ShowSwitches (session, reply);          return true;
    case DebugVerb::ShowMemoryMap:     ShowMap      (session, reply);          return true;
    default:                                                                   return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::MakeRows
//
//  An I/O byte is what its device's side-effect-free peek returns, and a byte
//  no peek can read is an empty cell. A row ends early where the region
//  changes, so its region applies to every byte.
//
////////////////////////////////////////////////////////////////////////////////

MemoryData MemoryHandlers::MakeRows (IDebugTarget & target, Word first, Word last)
{
    MemoryData  data;
    uint32_t    address = first;



    while (address <= last)
    {
        MemoryRow  row;



        row.address = (Word) address;
        row.region  = target.GetRegion ((Word) address);

        for (int i = 0; i < kBytesPerRow && address <= last && target.GetRegion ((Word) address) == row.region; ++i, ++address)
        {
            Byte  value = 0;



            bool  isRead = (row.region == MemoryRegion::Io) ? target.TryPeekIo ((Word) address, value) : target.TryPeek ((Word) address, value);



            row.bytes.push_back (isRead ? std::optional<Byte> (value) : std::nullopt);
        }

        data.rows.push_back (row);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Dump
//
//  D range shows the range; D addr shows 64 bytes from it; D alone continues
//  from the last dump's end, in the same bank. A dump of a bank stops at the
//  end of it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Dump (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    MemoryData   data;
    std::string  space;
    Word         first = 0;
    Word         last  = 0;



    if (session.GetProcessor() == DebugProcessor::Z80)
    {
        first         = command.hasA1 ? command.a1 : m_nextZ80Dump;
        last          = command.hasA2 ? command.a2 : (Word) std::min<uint32_t> ((uint32_t) first + kDefaultDump - 1, kAddressSpace);
        reply.data    = MakeRows (session.GetTarget(), first, last);
        m_nextZ80Dump = (Word) (last + 1);
        return;
    }

    first      = m_dump.Begin (session, command, space);
    last       = command.hasA2 ? command.a2 : (Word) std::min<uint32_t> ((uint32_t) first + kDefaultDump - 1, m_dump.GetLast());
    data       = MakeRows (session.GetTarget(), first, last);
    data.space = space;

    m_dump.End (session, (Word) (last + 1));
    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Enter
//
//  ME, MEB and the addr:bytes form take bytes, with a value above $FF as two
//  bytes; MEW takes words. The parser has already laid the bytes out low
//  byte first. The reply shows the rows written.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Enter (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Word  last = (Word) (command.a1 + command.values.size() - 1);



    if (command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("{} takes an address and one or more values.", command.sourceName));
        return;
    }

    if (command.a1 + command.values.size() - 1 > 0xFFFF)
    {
        reply.SetError (CommandStatus::Error, "value out of range", std::format ("The values run past $FFFF from ${:04X}.", command.a1));
        return;
    }

    if (TryPokeRange (session.GetTarget(), command.a1, command.values, reply))
    {
        reply.data = MakeRows (session.GetTarget(), command.a1, last);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Patch
//
//  A memory window's edit, and a command a person can type: RAM takes it as a
//  write and ROM into the image the CPU reads from. An I/O address stops it,
//  because writing one has effects only OUT should cause.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Patch (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget  & target = session.GetTarget();
    Word            last   = (Word) (command.a1 + command.values.size() - 1);



    if (command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PATCH takes an address and one or more values.");
        return;
    }

    if (command.a1 + command.values.size() - 1 > 0xFFFF)
    {
        reply.SetError (CommandStatus::Error, "value out of range", std::format ("The values run past $FFFF from ${:04X}.", command.a1));
        return;
    }

    for (size_t i = 0; i < command.values.size(); ++i)
    {
        Word  address = (Word) (command.a1 + i);



        if (!target.TryPatch (address, command.values[i]))
        {
            reply.SetError (CommandStatus::Error, "memory not writable",
                            target.GetRegion (address) == MemoryRegion::Io
                                ? std::format ("${:04X} is I/O. Use OUT to write it. {} of {} bytes were written.", address, i, command.values.size())
                                : std::format ("${:04X} cannot be written. {} of {} bytes were written.", address, i, command.values.size()));
            return;
        }
    }

    reply.data = MakeRows (target, command.a1, last);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Move
//
//  M dest range: the source is read whole before anything is written, so an
//  overlapping move is as if through a buffer.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Move (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget      & target = session.GetTarget();
    Word                last   = GetLast (command);
    std::vector<Byte>   bytes;



    if (!command.hasA3)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("{} takes a destination and a source range.", command.sourceName));
        return;
    }

    for (uint32_t address = command.a1; address <= last; ++address)
    {
        Byte  value = 0;



        if (!TryPeekByte (target, (Word) address, value, reply))
        {
            return;
        }

        bytes.push_back (value);
    }

    if (command.a3 + bytes.size() - 1 > 0xFFFF)
    {
        reply.SetError (CommandStatus::Error, "value out of range", std::format ("{} bytes run past $FFFF from ${:04X}.", bytes.size(), command.a3));
        return;
    }

    if (TryPokeRange (target, command.a3, bytes, reply))
    {
        reply.data = MessageData { { std::format ("Moved {} byte{} from ${:04X} to ${:04X}.", bytes.size(), bytes.size() == 1 ? "" : "s", command.a1, command.a3) } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Compare
//
//  MC dest range: each byte of the range against the byte at the same offset
//  from dest.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Compare (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget  & target = session.GetTarget();
    Word            last   = GetLast (command);
    CompareData     data;



    for (uint32_t address = command.a1; address <= last; ++address)
    {
        Word  other      = (Word) (command.a3 + (address - command.a1));
        Byte  value      = 0;
        Byte  otherValue = 0;



        if (!TryPeekByte (target, (Word) address, value, reply) || !TryPeekByte (target, other, otherValue, reply))
        {
            return;
        }

        ++data.compared;

        if (value != otherValue)
        {
            data.differences.push_back ({ (Word) address, value, other, otherValue });
        }
    }

    session.SetCompareResults (data.differences);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Fill
//
//  The values repeat across the range.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Fill (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Word               last = GetLast (command);
    std::vector<Byte>  bytes;



    if (command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "F takes a range and one or more values.");
        return;
    }

    for (uint32_t address = command.a1; address <= last; ++address)
    {
        bytes.push_back (command.values[(address - command.a1) % command.values.size()]);
    }

    if (TryPokeRange (session.GetTarget(), command.a1, bytes, reply))
    {
        reply.data = MessageData { { std::format ("Filled {} byte{} at {}${:04X}-${:04X}.", bytes.size(), bytes.size() == 1 ? "" : "s",
                                                   DebugProcessorText::GetPrefix (session.GetProcessor()), command.a1, last) } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Search
//
//  Every position in the range where each pattern byte matches under its
//  mask. A byte the debugger cannot read matches nothing, not even a
//  wildcard. The results replace the session's, so @1 is the first hit.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::Search (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget    & target = session.GetTarget();
    Word              last   = GetLast (command);
    SearchHitsData    data;



    for (uint32_t address = command.a1; address + command.values.size() - 1 <= last; ++address)
    {
        bool  isMatch = true;



        for (size_t i = 0; i < command.values.size() && isMatch; ++i)
        {
            Byte  value = 0;



            isMatch = target.TryPeek ((Word) (address + i), value) &&
                      (value & command.mask[i]) == (command.values[i] & command.mask[i]);
        }

        if (isMatch)
        {
            data.addresses.push_back ((Word) address);
            data.regions.push_back   (target.GetRegion ((Word) address));
        }
    }

    session.SetSearchResults (data.addresses, data.regions);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::ShowResults
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::ShowResults (DebugSession & session, Reply & reply)
{
    reply.data = SearchHitsData { session.GetSearchResults(), session.GetSearchRegions(), session.GetSearchProcessor() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::GetLoadCount
//
//  A length caps a single-segment load; otherwise the whole segment loads.
//
////////////////////////////////////////////////////////////////////////////////

size_t MemoryHandlers::GetLoadCount (const DebugCommand & command, const BinaryImage & image, const BinarySegment & segment)
{
    size_t  count = segment.bytes.size();



    if (command.hasA2 && image.segments.size() == 1)
    {
        count = std::min<size_t> (count, (size_t) (command.a2 - command.a1) + 1);
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::LoadBinary
//
//  BLOAD file[,DOS|RAW|HEX|SREC|AS] [addr[,len]]. Intel HEX, S-records and
//  AppleSingle are known from their content and carry their own addresses;
//  raw bytes need one, and a DOS 3.3 binary is chosen by the word after the
//  file name because its header cannot be told from data. A length caps a
//  single-segment load.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::LoadBinary (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem                  * files     = nullptr;
    std::string                    name      = command.text;
    std::optional<BinaryFormat>    format;
    std::optional<Word>            address;
    BinaryFormat                   chosen    = BinaryFormat::Raw;
    size_t                         comma     = 0;
    std::string                    content;
    std::string                    error;
    BinaryImage                    image;
    size_t                         requested = 0;
    size_t                         loaded    = 0;
    FileIoData                     data;
    HRESULT                        hr        = S_OK;



    // A name quoted whole may carry the format word inside the quotes.
    if (name.size() >= 2 && name.front() == '"' && name.back() == '"')
    {
        name = name.substr (1, name.size() - 2);
    }

    comma = name.rfind (',');

    if (command.hasA2 && command.a2 < command.a1)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "The range ends before it starts.");
        return;
    }

    if (comma != std::string::npos && BinaryImageReader::TryGetFormatName (name.substr (comma + 1), chosen))
    {
        format = chosen;
        name   = name.substr (0, comma);
    }

    name = Unquote (name);

    if (command.hasA1)
    {
        address = command.a1;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    hr = BinaryImageReader::Read (std::span<const Byte> ((const Byte *) content.data(), content.size()), format, address, image, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not loadable", error);
        return;
    }

    //  A load that would stop short is refused before anything is written:
    //  a file smaller than the length given, bytes that run past $FFFF, or
    //  any address in any segment that cannot be written.
    for (const BinarySegment & segment : image.segments)
    {
        size_t  room  = (size_t) (kAddressSpace - segment.address) + 1;
        size_t  count = GetLoadCount (command, image, segment);



        if (command.hasA2 && image.segments.size() == 1 && segment.bytes.size() < (size_t) (command.a2 - command.a1) + 1)
        {
            reply.SetError (CommandStatus::Error, "file too short",
                            std::format ("{} holds {} bytes, fewer than the {} asked for.", name, segment.bytes.size(), (command.a2 - command.a1) + 1));
            return;
        }

        if (count > room)
        {
            reply.SetError (CommandStatus::Error, "file too long",
                            std::format ("{} holds {} bytes, which run past $FFFF from ${:04X}.", name, count, segment.address));
            return;
        }

        if (!IsWritable (session.GetTarget(), segment.address, count, reply))
        {
            return;
        }
    }

    for (const BinarySegment & segment : image.segments)
    {
        size_t  count = GetLoadCount (command, image, segment);



        requested += count;

        if (!TryPokeRange (session.GetTarget(), segment.address, std::span<const Byte> (segment.bytes.data(), count), reply))
        {
            return;
        }

        loaded += count;
    }

    //  An ELF is a program to run: the PC goes to its entry point.
    if (image.format == BinaryFormat::Elf && image.entry.has_value())
    {
        Cpu6502Registers  registers = session.GetTarget().GetRegisters();



        registers.pc = *image.entry;
        session.GetTarget().SetRegisters (registers);
        data.entry = image.entry;
    }

    session.GetTarget().NoteHostFile (session.GetHostFiles().ResolvePath (name));
    session.GetLevels().SetCompanion (true);
    data.companion   = LoadCompanion (session, *files, name, image.format == BinaryFormat::Elf, reply);
    session.GetLevels().SetCompanion (false);

    data.path        = std::format ("{} ({})", name, BinaryImageReader::GetFormatName (image.format));
    data.echo        = session.GetHostFiles().GetPathEcho (name, "from", reply);
    data.address     = image.segments.empty() ? (Word) 0 : image.segments.front().address;
    data.isLoad      = true;
    data.requested   = (uint32_t) requested;
    data.transferred = (uint32_t) loaded;
    reply.data       = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::LoadCompanion
//
//  The program's debug info, loaded as SYM LOAD would: an ELF program is its
//  own; otherwise the first of <program>.elf, a debug file (.dbg), and a
//  symbol file (.sym) beside it under the same base name. Returns that load's
//  reply, one line for a .dbg or .sym file and every line for an ELF, or
//  empty when there is no such file.
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryHandlers::LoadCompanion (DebugSession & session, IFileSystem & files, const std::string & name, bool isElf, Reply & reply)
{
    size_t                    slash         = name.find_last_of ("/\\:");
    size_t                    dot           = name.rfind ('.');
    std::string               base          = name;
    std::vector<std::string>  candidates;
    std::string               resolved;
    std::string               line;
    DebugCommand              symbols;
    Reply                     loaded;



    if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
    {
        base = name.substr (0, dot);
    }

    candidates = isElf ? std::vector<std::string> { name } : std::vector<std::string> { name + ".elf", base + ".dbg", base + ".sym" };

    for (const std::string & sibling : candidates)
    {
        bool  isElfFile = sibling.ends_with (".elf") || isElf;



        if ((sibling == name && !isElf) || !files.Exists (session.GetHostFiles().ResolvePath (sibling)))
        {
            continue;
        }

        resolved            = TextEncoding::WideToNarrow (session.GetHostFiles().ResolvePath (sibling));
        symbols.verb        = DebugVerb::LoadSymbols;
        symbols.sourceName  = "BLOAD";
        symbols.text        = std::format ("\"{}\"", resolved);
        loaded              = session.Execute (symbols);
        AppleWinFormatter::Format (loaded);

        if (loaded.status != CommandStatus::Ok || loaded.text.empty())
        {
            return loaded.error.detail.empty() ? std::string() : std::format ("{} was not loaded: {}", sibling, loaded.error.detail);
        }

        //  The file was never typed, so its line always gives the path it
        //  was read from.
        line = loaded.text.front();

        if (line.ends_with ('.') && line.find (" from ") == std::string::npos)
        {
            line.insert (line.size() - 1, " from " + resolved);
        }

        for (size_t i = 1; isElfFile && i < loaded.text.size(); i++)
        {
            line += "\n" + loaded.text[i];
        }

        return line;
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::SaveBinary
//
//  BSAVE file range writes the range's bytes as they read now.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::SaveBinary (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem  * files = nullptr;
    Word           last  = GetLast (command);
    std::string    content;
    FileIoData     data;
    HRESULT        hr    = S_OK;



    if (!command.hasA1)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "BSAVE takes a file name and the range to save.");
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    for (uint32_t address = command.a1; address <= last; ++address)
    {
        Byte  value = 0;



        if (!TryPeekByte (session.GetTarget(), (Word) address, value, reply))
        {
            return;
        }

        content.push_back ((char) value);
        AddRegionSpan (data.regions, (Word) address, session.GetTarget().GetRegion ((Word) address));
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (Unquote (command.text))));
        return;
    }

    data.path        = Unquote (command.text);
    data.echo        = session.GetHostFiles().GetPathEcho (command.text, "to", reply);
    data.address     = (Word) command.a1;
    data.requested   = (uint32_t) content.size();
    data.transferred = (uint32_t) content.size();
    reply.data       = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::AddRegionSpan
//
//  Extends the last span when the address continues it in the same region,
//  and starts a new span otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::AddRegionSpan (std::vector<RegionSpan> & spans, Word address, MemoryRegion region)
{
    if (!spans.empty() && spans.back().region == region && spans.back().last + 1 == address)
    {
        spans.back().last = address;
    }
    else
    {
        spans.push_back (RegionSpan { address, address, region });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::DescribeListingError
//
//  The tokenizer's reason as a sentence: most reasons are about a line,
//  "is too long for ...", so the line's number or `subject` goes first;
//  one about the whole listing or program starts with "the".
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryHandlers::DescribeListingError (const ApplesoftListingError & error, const char * subject)
{
    std::string  reason = error.reason;



    if (reason.starts_with ("the "))
    {
        reason[0] = 'T';
        return reason + ".";
    }

    return error.hasLineNumber ? std::format ("Line {} {}.", error.lineNumber, reason) : std::format ("{} {}.", subject, reason);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::LoadBasic
//
//  BASICLOAD file tokenizes a listing and puts it at $0801 in place of the
//  program there, with Applesoft's pointers set as its LOAD sets them: the
//  variables, arrays and strings empty after the program, and string space
//  from the top of memory down. Nothing is written when the listing does not
//  tokenize. An AppleSingle file, or one whose name has its ProDOS type as
//  CiderPress writes it ("HELLO#fc0801"), is loaded as the emulator window
//  loads it when dropped (DroppedFiles::TryGetBasicProgram). On an Apple ///
//  outside Apple II emulation the program is Business BASIC's
//  (LoadBusinessBasic).
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::LoadBasic (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget           & target  = session.GetTarget();
    IFileSystem            * files   = nullptr;
    std::string              name    = Unquote (command.text);
    std::string              content;
    std::vector<Byte>        bytes;
    ApplesoftListingError    error;
    Word                     top     = 0;
    HRESULT                  hr      = S_OK;



    if (name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Type a file name after BASICLOAD.");
        return;
    }

    if (BasicProgramFactory::IsBusinessBasicMachine (session))
    {
        LoadBusinessBasic (session, name, reply);
        return;
    }

    if (!BasicProgramFactory::HasApplesoft (session, target))
    {
        reply.SetError (CommandStatus::Error, BasicProgramFactory::GetMissingLabel (BasicProgramFactory::kNoApplesoft), BasicProgramFactory::kNoApplesoft);
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    if (AppleSingleCodec::IsAppleSingle (std::vector<Byte> (content.begin(), content.end())) || IsCiderPressBasic (name))
    {
        if (!TryGetPackedBasic (name, content, bytes, reply))
        {
            return;
        }
    }
    else
    {
        hr = ApplesoftTokenizer::Tokenize (content, bytes, error);

        if (FAILED (hr))
        {
            reply.SetError (CommandStatus::Error, "file not loadable", DescribeListingError (error, "A line"));
            return;
        }
    }

    if (!IsWritable (target, ApplesoftTokenizer::kProgramBase, bytes.size(), reply) || !TryPeekWord (target, kMemSiz, top, reply))
    {
        return;
    }

    for (const auto & [address, write] : ApplesoftProgram::MakeLoadWrites (bytes, top))
    {
        if (!TryPokeRange (target, address, write, reply))
        {
            return;
        }
    }

    target.NoteHostFile (session.GetHostFiles().ResolvePath (name));

    reply.data = MessageData { { FormatLoaded (CountListingLines (content), bytes.size(), session.GetHostFiles().GetPathEcho (name, "from", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::LoadBusinessBasic
//
//  The listing is tokenized as Business BASIC stores typed lines and put at
//  TXTTAB in place of the program there, with the arrays, variables and
//  strings empty. Nothing is written when the listing does not tokenize or
//  the interpreter is not in memory.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::LoadBusinessBasic (DebugSession & session, const std::string & name, Reply & reply)
{
    IFileSystem                           * files   = nullptr;
    std::unique_ptr<BusinessBasicProgram>   basic   = BasicProgramFactory::CreateBusinessBasic (session);
    std::string                             content;
    std::vector<Byte>                       bytes;
    ApplesoftListingError                   error;
    HRESULT                                 hr      = S_OK;



    if (basic == nullptr)
    {
        reply.SetError (CommandStatus::Error, BasicProgramFactory::GetMissingLabel (BasicProgramFactory::kNoBusinessBasic), BasicProgramFactory::kNoBusinessBasic);
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    hr = BusinessBasicTokenizer::Tokenize (content, basic->GetRelease(), bytes, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not loadable", DescribeListingError (error, "A line"));
        return;
    }

    if (!TryPutBusinessBasic (session, bytes, reply))
    {
        return;
    }

    session.GetTarget().NoteHostFile (session.GetHostFiles().ResolvePath (name));

    reply.data = MessageData { { FormatLoaded (CountListingLines (content), bytes.size(), session.GetHostFiles().GetPathEcho (name, "from", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryPutBusinessBasic
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryPutBusinessBasic (DebugSession & session, std::span<const Byte> program, Reply & reply)
{
    IDebugTarget                              & target = session.GetTarget();
    std::unique_ptr<BusinessBasicProgram>       basic  = BasicProgramFactory::CreateBusinessBasic (session);
    std::vector<BusinessBasicProgram::Write>    writes;
    size_t                                      count  = 0;



    if (basic == nullptr)
    {
        reply.SetError (CommandStatus::Error, BasicProgramFactory::GetMissingLabel (BasicProgramFactory::kNoBusinessBasic), BasicProgramFactory::kNoBusinessBasic);
        return false;
    }

    if (!basic->TryMakeLoadWrites (program, writes))
    {
        reply.SetError (CommandStatus::Error, "file not loadable", BusinessBasicProgram::kNoRoom);
        return false;
    }

    for (const BusinessBasicProgram::Write & write : writes)
    {
        if (!target.TryPoke (write.at, write.value))
        {
            reply.SetError (CommandStatus::Error, "memory not writable",
                            std::format ("{} cannot be written. {} of {} bytes were written.", write.at.FormatListed(), count, writes.size()));
            return false;
        }

        count++;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::CountListingLines
//
////////////////////////////////////////////////////////////////////////////////

size_t MemoryHandlers::CountListingLines (const std::string & listing)
{
    size_t  lines   = 0;
    bool    isBlank = true;



    for (char ch : listing + "\n")
    {
        if (ch == '\n')
        {
            lines   += isBlank ? 0 : 1;
            isBlank  = true;
        }
        else if (!std::isspace ((unsigned char) ch))
        {
            isBlank = false;
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::FormatLoaded
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryHandlers::FormatLoaded (size_t lines, size_t bytes, const std::string & pathEcho)
{
    return std::format ("Loaded {} {}, {} {}, as the BASIC program{}.", lines, Utils::GetSingularOrPluralForm ((long long) lines, "line", "lines"),
                        bytes, Utils::GetSingularOrPluralForm ((long long) bytes, "byte", "bytes"), pathEcho);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::IsCiderPressBasic
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::IsCiderPressBasic (const std::string & name)
{
    std::wstring  file = std::filesystem::path (TextEncoding::Utf8ToWide (name)).filename().wstring();



    std::ranges::transform (file, file.begin(), [] (wchar_t ch) { return (wchar_t) towlower (ch); });

    return file.find (L"#fc") != std::wstring::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryGetPackedBasic
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryGetPackedBasic (const std::string & name, std::string & content, std::vector<Byte> & bytes, Reply & reply)
{
    std::vector<Byte>      raw     (content.begin(), content.end());
    std::string            reason;
    std::string            listing;
    ApplesoftListingError  error;
    HRESULT                hr      = S_OK;



    if (!DroppedFiles::TryGetBasicProgram (TextEncoding::Utf8ToWide (name), raw, bytes, reason))
    {
        reply.SetError (CommandStatus::Error, "file not loadable", reason);
        return false;
    }

    hr = ApplesoftTokenizer::Detokenize (bytes, listing, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not loadable", DescribeListingError (error, "A line in the file"));
        return false;
    }

    content = listing;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::ClearBasic
//
//  BASICCLEAR does what Applesoft's NEW does: the program at TXTTAB is made
//  the empty one, a zero link, and the variables, arrays and strings are
//  empty after it, with string space from the top of memory down. For
//  Business BASIC the empty program is a line of zero length and number.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::ClearBasic (DebugSession & session, Reply & reply)
{
    IDebugTarget             & target = session.GetTarget();
    const std::vector<Byte>    empty  = { 0x00, 0x00 };
    Word                       start  = 0;
    Word                       end    = 0;
    Word                       top    = 0;



    if (BasicProgramFactory::IsBusinessBasicMachine (session))
    {
        if (TryPutBusinessBasic (session, kEmptyBusinessBasic, reply))
        {
            reply.data = MessageData { { "Cleared the BASIC program." } };
        }

        return;
    }

    if (!BasicProgramFactory::HasApplesoft (session, target))
    {
        reply.SetError (CommandStatus::Error, BasicProgramFactory::GetMissingLabel (BasicProgramFactory::kNoApplesoft), BasicProgramFactory::kNoApplesoft);
        return;
    }

    if (!TryPeekWord (target, ApplesoftProgram::kTxtTab, start, reply) || !TryPeekWord (target, kMemSiz, top, reply))
    {
        return;
    }

    end = (Word) (start + empty.size());

    if (!IsWritable (target, start, empty.size(), reply))
    {
        return;
    }

    if (!TryPokeRange (target, start, empty, reply) ||
        !TryPokeWord  (target, ApplesoftProgram::kVarTab, end, reply) ||
        !TryPokeWord  (target, ApplesoftProgram::kAryTab, end, reply) ||
        !TryPokeWord  (target, ApplesoftProgram::kStrEnd, end, reply) ||
        !TryPokeWord  (target, kPrgEnd, end, reply) ||
        !TryPokeWord  (target, kFreTop, top, reply))
    {
        return;
    }

    reply.data = MessageData { { "Cleared the BASIC program." } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::SaveBasic
//
//  BASICSAVE file writes the program from TXTTAB to VARTAB as a listing.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::SaveBasic (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget           & target  = session.GetTarget();
    IFileSystem            * files   = nullptr;
    std::string              name    = Unquote (command.text);
    std::vector<Byte>        bytes;
    std::string              listing;
    ApplesoftListingError    error;
    Word                     first   = 0;
    Word                     end     = 0;
    HRESULT                  hr      = S_OK;



    if (name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Type a file name after BASICSAVE.");
        return;
    }

    if (BasicProgramFactory::IsBusinessBasicMachine (session))
    {
        SaveBusinessBasic (session, name, reply);
        return;
    }

    if (!TryGetFiles (session, reply, files) || !TryPeekWord (target, ApplesoftProgram::kTxtTab, first, reply) ||
        !TryPeekWord (target, ApplesoftProgram::kVarTab, end, reply))
    {
        return;
    }

    if (first != ApplesoftTokenizer::kProgramBase || end <= first || end > ApplesoftTokenizer::kProgramCeiling)
    {
        reply.SetError (CommandStatus::Error, "no program", "There is no BASIC program in memory.");
        return;
    }

    for (Word at = first; at < end; at++)
    {
        Byte  value = 0;



        if (!TryPeekByte (target, at, value, reply))
        {
            return;
        }

        bytes.push_back (value);
    }

    hr = ApplesoftTokenizer::Detokenize (bytes, listing, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, error.reason == ApplesoftTokenizer::kEmptyProgramReason ? "no program" : "program not listable",
                        error.reason == ApplesoftTokenizer::kEmptyProgramReason ? std::string ("There is no BASIC program in memory.") : DescribeListingError (error, "A line in memory"));
        return;
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (name), listing);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    reply.data = MessageData { { std::format ("Saved the BASIC program, {} bytes{}.", bytes.size(), session.GetHostFiles().GetPathEcho (name, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::SaveBusinessBasic
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::SaveBusinessBasic (DebugSession & session, const std::string & name, Reply & reply)
{
    IFileSystem                           * files   = nullptr;
    std::unique_ptr<BusinessBasicProgram>   program = BasicProgramFactory::CreateBusinessBasic (session);
    std::vector<BasicLine>                  lines;
    std::string                             listing;
    HRESULT                                 hr      = S_OK;



    if (program == nullptr)
    {
        reply.SetError (CommandStatus::Error, BasicProgramFactory::GetMissingLabel (BasicProgramFactory::kNoBusinessBasic), BasicProgramFactory::kNoBusinessBasic);
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    if (!program->TryGetListing (lines) || lines.empty())
    {
        reply.SetError (CommandStatus::Error, "no program", "There is no BASIC program in memory.");
        return;
    }

    for (const std::string & row : BusinessBasicProgram::GetListRows (lines))
    {
        listing += row + "\n";
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (name), listing);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    reply.data = MessageData { { std::format ("Saved the BASIC program, {} bytes{}.", program->GetProgramBytes().size(), session.GetHostFiles().GetPathEcho (name, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryPokeWord
//
//  A pointer, low byte first.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryPokeWord (IDebugTarget & target, Word address, Word value, Reply & reply)
{
    Byte  bytes[] = { (Byte) (value & 0xFF), (Byte) (value >> 8) };



    return TryPokeRange (target, address, bytes, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryPeekWord
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryPeekWord (IDebugTarget & target, Word address, Word & value, Reply & reply)
{
    Byte  low  = 0;
    Byte  high = 0;



    if (!TryPeekByte (target, address, low, reply) || !TryPeekByte (target, (Word) (address + 1), high, reply))
    {
        return false;
    }

    value = (Word) (low | (high << 8));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::SaveText
//
//  TSAVE file writes the 40-column text page as 24 lines of 40 characters,
//  read from main memory in the interleaved order the screen holds them,
//  with the high bit dropped and control characters as periods.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::SaveText (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    static constexpr Byte  kLowBits    = 0x7F;
    static constexpr Byte  kFirstPrint = 0x20;
    static constexpr Byte  kDelete     = 0x7F;
    IFileSystem          * files       = nullptr;
    std::string            content;
    HRESULT                hr          = S_OK;



    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "TSAVE takes a file name.");
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    for (int row = 0; row < kTextRows; ++row)
    {
        Word  base = (Word) (kTextPage + (row % kTextRowGroups) * kTextGroupStride + (row / kTextRowGroups) * kTextRowOffset);



        for (int column = 0; column < kTextColumns; ++column)
        {
            Byte  ch = (Byte) (Peek (session.GetTarget(), (Word) (base + column)) & kLowBits);



            content.push_back ((ch < kFirstPrint || ch == kDelete) ? '.' : (char) ch);
        }

        content.push_back ('\n');
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    reply.data = MessageData { { std::format ("Saved the text screen{}.", session.GetHostFiles().GetPathEcho (command.text, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::ReadIo
//
//  IN addr is a real bus read, with its side effects.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::ReadIo (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    MemoryData  data;
    MemoryRow   row;



    if (!command.hasA1)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "IN takes an address.");
        return;
    }

    row.address = command.a1;
    row.region  = session.GetTarget().GetRegion (command.a1);
    row.bytes.push_back (session.GetTarget().ReadIo (command.a1));
    data.rows.push_back (row);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::WriteIo
//
//  OUT addr value...: each value goes to the next address, through the bus.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::WriteIo (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    if (!command.hasA1 || command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "OUT takes an address and one or more values.");
        return;
    }

    for (size_t i = 0; i < command.values.size(); ++i)
    {
        uint32_t  address = command.a1 + (uint32_t) i;



        if (address > kAddressSpace || session.GetTarget().GetRegion ((Word) address) != MemoryRegion::Io)
        {
            reply.SetError (CommandStatus::Error, "invalid arguments",
                            std::format ("${:04X} is not an I/O address. OUT writes $C000-$C0FF.", address));
            return;
        }
    }

    for (size_t i = 0; i < command.values.size(); ++i)
    {
        session.GetTarget().WriteIo ((Word) (command.a1 + i), command.values[i]);
    }

    reply.data = MessageData { { std::format ("Wrote {} byte{} at ${:04X}.", command.values.size(), command.values.size() == 1 ? "" : "s", command.a1) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::ShowSwitches
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::ShowSwitches (DebugSession & session, Reply & reply)
{
    SoftSwitchData  data;



    session.GetTarget().GetSoftSwitches (data.switches);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::ShowMap
//
////////////////////////////////////////////////////////////////////////////////

void MemoryHandlers::ShowMap (DebugSession & session, Reply & reply)
{
    std::vector<SoftSwitch>  switches;
    std::optional<int>       expansionSlot;
    DiagnosticsMemoryMap     pages;
    int                      slot = 0;



    if (session.GetTarget().TryGetPageMap (pages))
    {
        reply.data = MessageData { MemoryMap::Format (MemoryMap::Build (pages)) };
        return;
    }

    session.GetTarget().GetSoftSwitches (switches);

    if (session.GetTarget().TryGetExpansionRomSlot (slot))
    {
        expansionSlot = slot;
    }

    reply.data = MessageData { MemoryMap::Format (MemoryMap::Build (switches, expansionSlot)) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryPokeRange
//
//  Nothing is written when any address in the range cannot be written: ROM
//  or I/O.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryPokeRange (IDebugTarget & target, Word first, std::span<const Byte> bytes, Reply & reply)
{
    if (!IsWritable (target, first, bytes.size(), reply))
    {
        return false;
    }

    for (size_t i = 0; i < bytes.size(); ++i)
    {
        Word  address = (Word) (first + i);



        if (!target.TryPoke (address, bytes[i]))
        {
            reply.SetError (CommandStatus::Error, "memory not writable",
                            std::format ("${:04X} cannot be written. {} of {} bytes were written.", address, i, bytes.size()));
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::IsWritable
//
//  Each address is tested by region before anything is written, so a write
//  that would stop partway fails before its first byte. RAM and language-card
//  RAM are writable; ROM, slot ROM and I/O are not.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::IsWritable (const IDebugTarget & target, Word first, size_t count, Reply & reply)
{
    for (size_t i = 0; i < count; ++i)
    {
        Word          address = (Word) (first + i);
        MemoryRegion  region  = target.GetRegion (address);



        if (region == MemoryRegion::Rom || region == MemoryRegion::SlotRom || region == MemoryRegion::Io)
        {
            reply.SetError (CommandStatus::Error, "memory not writable", std::format ("${:04X} cannot be written. Nothing was written.", address));
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryPeekByte
//
//  A byte a command copies, compares or saves. I/O cannot be read without
//  side effects, so it fails rather than reading as zero.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryPeekByte (IDebugTarget & target, Word address, Byte & value, Reply & reply)
{
    if (!target.TryPeek (address, value))
    {
        reply.SetError (CommandStatus::Error, "unreadable memory", std::format ("${:04X} cannot be read.", address));
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::TryGetFiles
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryHandlers::TryGetFiles (DebugSession & session, Reply & reply, IFileSystem *& files)
{
    files = session.GetHostFiles().GetFileSystem();

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::GetLast
//
////////////////////////////////////////////////////////////////////////////////

Word MemoryHandlers::GetLast (const DebugCommand & command)
{
    return command.hasA2 ? std::max (command.a1, command.a2) : command.a1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Peek
//
//  An unreadable byte reads as zero.
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryHandlers::Peek (IDebugTarget & target, Word address)
{
    Byte  value = 0;



    target.TryPeek (address, value);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryHandlers::Unquote
//
//  A file name with spaces in it is quoted; the quotes are not part of it.
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryHandlers::Unquote (const std::string & text)
{
    bool  isQuoted = text.size() >= 2
                  && (text.front() == '"' || text.front() == '\'')
                  && text.back() == text.front();



    return isQuoted ? text.substr (1, text.size() - 2) : text;
}
