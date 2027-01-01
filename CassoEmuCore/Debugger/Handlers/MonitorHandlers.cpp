#include "Pch.h"

#include "Debugger/Handlers/MonitorHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Handlers/RegisterHandlers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool MonitorHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::Examine:              Examine       (session, command, reply);        return true;
    case DebugVerb::Deposit:              Deposit       (session, command, reply);        return true;
    case DebugVerb::List:                 List          (session, command, reply);        return true;
    case DebugVerb::Verify:               Verify        (session, command, reply);        return true;
    case DebugVerb::Arithmetic:           Arithmetic    (command, reply);                 return true;
    case DebugVerb::SetInverse:           SetTextMode   (session, true,  reply);          return true;
    case DebugVerb::SetNormal:            SetTextMode   (session, false, reply);          return true;
    case DebugVerb::SetInputSlot:         SetHook       (session, command, true,  reply); return true;
    case DebugVerb::SetOutputSlot:        SetHook       (session, command, false, reply); return true;
    case DebugVerb::BasicColdStart:       RunAt         (session, kBasicCold,  reply);    return true;
    case DebugVerb::BasicWarmStart:       RunAt         (session, kBasicWarm,  reply);    return true;
    case DebugVerb::UserVector:           RunAt         (session, kUserVector, reply);    return true;
    case DebugVerb::ShowRegistersForEdit: ShowRegisters (session, reply);                 return true;
    case DebugVerb::EditRegisters:        EditRegisters (session, command, reply);        return true;
    case DebugVerb::ReadFile:             ReadFile      (session, command, reply);        return true;
    case DebugVerb::WriteFile:            WriteFile     (session, command, reply);        return true;
    default:                                                                              return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::MakeRows
//
//  ROWS BREAK ON EIGHT-BYTE BOUNDARIES, NOT ON THE RANGE.
//
//  `303.30F` prints five bytes against $0303 and then eight against $0308,
//  because the Monitor labels a row with the address that starts it. The
//  AppleWin dump starts its first row wherever the reader asked, so the two
//  cannot share a row builder.
//
////////////////////////////////////////////////////////////////////////////////

MemoryData MonitorHandlers::MakeRows (IDebugTarget & target, Word first, Word last)
{
    MemoryData  data;
    uint32_t    address = first;



    while (address <= last)
    {
        MemoryRow  row;
        uint32_t   rowEnd = (address | (kBytesPerRow - 1));



        row.address = (Word) address;
        row.region  = target.GetRegion ((Word) address);

        for (; address <= rowEnd && address <= last; ++address)
        {
            Byte  value = 0;

            row.bytes.push_back (target.TryPeek ((Word) address, value) ? std::optional<Byte> (value) : std::nullopt);
        }

        data.rows.push_back (row);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::Examine
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::Examine (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    reply.data = MakeRows (session.GetTarget(), command.a1, GetLast (command));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::Deposit
//
//  The reply shows what was written, as the Monitor does not echo it. A
//  deposit that runs past $FFFF wraps to $0000, and so do its rows.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::Deposit (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Word        last = 0;
    MemoryData  rows;
    MemoryData  wrapped;



    if (command.values.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "A deposit takes one or more bytes.");
        return;
    }

    last = (Word) (command.a1 + command.values.size() - 1);

    if (!TryPokeRange (session, command.a1, command.values, reply))
    {
        return;
    }

    if (last >= command.a1)
    {
        rows = MakeRows (session.GetTarget(), command.a1, last);
    }
    else
    {
        rows    = MakeRows (session.GetTarget(), command.a1, kLastAddress);
        wrapped = MakeRows (session.GetTarget(), 0, last);
        rows.rows.insert (rows.rows.end(), wrapped.rows.begin(), wrapped.rows.end());
    }

    reply.data = rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::List
//
//  Twenty instructions, which is what the Monitor's L shows, whatever the
//  end of a range says: the ROM's L ignores A2. Without an address it
//  continues from where the last listing stopped, in the same bank.
//
//  An undocumented opcode is listed as ??? over its first byte, and the
//  listing goes on from the next byte, as the ROM's LIST does: its opcode
//  table has the documented instructions only.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::List (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    DisassemblyData  data;
    DisassemblyData  one;
    Word             address = 0;
    Word             last    = 0;
    Word             next    = 0;
    bool             isEnded = false;
    int              i       = 0;



    if (session.GetProcessor() == DebugProcessor::Z80)
    {
        m_nextZ80List = DataDirectiveHandlers::DisassembleZ80 (session.GetTarget(), &session.GetSymbols (DebugProcessor::Z80), command.hasA1 ? command.a1 : m_nextZ80List, std::nullopt, kListLines, data);
        reply.data    = std::move (data);
        return;
    }

    address = m_list.Begin (session, command, data.space);
    last    = m_list.GetLast();

    for (i = 0; i < kListLines && !isEnded; i++)
    {
        one.lines.clear();
        next = DataDirectiveHandlers::Disassemble (session, address, last, 1, one);

        if (one.lines.empty())
        {
            break;
        }

        if (one.lines[0].instruction.isDefined && !one.lines[0].instruction.documented)
        {
            one.lines[0].instruction.bytes.resize (1);
            one.lines[0].instruction.mnemonic          = "???";
            one.lines[0].instruction.operand.clear();
            one.lines[0].instruction.isDefined         = false;
            one.lines[0].instruction.hasTarget         = false;
            one.lines[0].instruction.hasOperandAddress = false;
            one.lines[0].operandSymbol.clear();
            next = (Word) (address + 1);
        }

        data.lines.push_back (std::move (one.lines[0]));

        //  A line that ends at $FFFF wraps in the current view, and a bank's
        //  listing stops at the end of the bank.
        isEnded = !data.space.empty() && (next > last || next < address);
        address = next;
    }

    m_list.End (session, address);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::Verify
//
//  Each byte of the range against the byte at the same offset from the
//  destination. A range that matches produces no differences, and the
//  formatter prints nothing for it.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::Verify (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget & target = session.GetTarget();
    Word           last   = GetLast (command);
    CompareData    data;



    for (uint32_t address = command.a1; address <= last; ++address)
    {
        Word  other      = (Word) (command.a3 + (address - command.a1));
        Byte  value      = Peek (target, (Word) address);
        Byte  otherValue = Peek (target, other);

        ++data.compared;

        if (value != otherValue)
        {
            data.differences.push_back (CompareDifference { (Word) address, value, other, otherValue });
        }
    }

    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::Arithmetic
//
//  Eight-bit, as the Monitor's is: FF+FF is FE, not 01FE.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::Arithmetic (const DebugCommand & command, Reply & reply)
{
    Word  result = (command.text == "-")
                 ? (Word) ((command.a1 - command.a2) & kLowByte)
                 : (Word) ((command.a1 + command.a2) & kLowByte);



    reply.data = CalcData { result };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::SetTextMode
//
//  INVFLG is the mask the ROM's output routine ands each character with, so
//  $3F makes text inverse and $FF leaves it alone.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::SetTextMode (DebugSession & session, bool isInverse, Reply & reply)
{
    Byte  value = isInverse ? kInverseValue : kNormalValue;



    session.GetTarget().TryPoke (kInverseFlag, value);
    reply.data = MessageData { { isInverse ? "Inverse" : "Normal" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::SetHook
//
//  `n^K` points the input hook at slot n's $Cn00 and `n^P` the output hook;
//  slot 0 restores the ROM's own keyboard and screen routines. Only the low
//  four bits of n count, as in the ROM, so `8^K` is $C800 and `13^K` is $C300.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::SetHook (DebugSession & session, const DebugCommand & command, bool isInput, Reply & reply)
{
    Word                      hook    = isInput ? kInputHook : kOutputHook;
    Word                      restore = isInput ? kKeyIn : kCharacterOut;
    int                       slot    = (int) (command.count & kSlotMask);
    Word                      target  = 0;
    std::vector<std::string>  lines;



    target = (slot == 0) ? restore : (Word) (kSlotBase + kSlotStride * slot);

    PokeWord (session.GetTarget(), hook, target);

    if (command.count > kHighestSlot)
    {
        lines.push_back (std::format ("There is no slot {:X}; only its low hex digit is used.", command.count));
    }

    lines.push_back (std::format ("{} hook: ${:04X}", isInput ? "Input" : "Output", target));

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::ShowRegisters
//
//  The arming of the next `:` happened when the line was parsed, so this
//  only shows them.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::ShowRegisters (DebugSession & session, Reply & reply)
{
    reply.data = RegisterHandlers::MakeRegistersData (session.GetTarget(), session.GetTarget().GetRegisters());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::EditRegisters
//
//  A, X, Y, P and S in that order, as many as were given, then the
//  machine's registers, as the Apple ///'s E, B and Z, in the order of the
//  register line.
//
//  THE CPU IS THE TRUTH AND $45-$49 FOLLOW IT. The ROM's own G, S and T
//  reload the registers from those five bytes, so a program that changed
//  them would clobber what the reader set; Casso's never do, and the bytes
//  are written anyway so a guest that reads them sees what the reader typed.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::EditRegisters (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IDebugTarget                       & target    = session.GetTarget();
    Cpu6502Registers                     registers = target.GetRegisters();
    Byte                               * fields[]  = { &registers.a, &registers.x, &registers.y, &registers.p, &registers.sp };
    size_t                               count     = std::min (command.values.size(), std::size (fields));
    std::vector<DebugMachineRegister>    machine;



    for (size_t i = 0; i < count; ++i)
    {
        *fields[i] = command.values[i];
        target.TryPoke ((Word) (kRegisterSave + i), command.values[i]);
    }

    target.SetRegisters (registers);
    target.GetMachineRegisters (machine);

    for (size_t i = std::size (fields); i < command.values.size() && i - std::size (fields) < machine.size(); ++i)
    {
        target.TrySetMachineRegister (machine[i - std::size (fields)].name, command.values[i]);
    }

    reply.data = RegisterHandlers::MakeRegistersData (target, registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::ReadFile
//
//  Reads the smaller of the file and the range, and says so when they differ
//  (FR-020).
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::ReadFile (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem      * files   = nullptr;
    Word               last    = GetLast (command);
    uint32_t           wanted  = 0;
    std::string        content;
    std::vector<Byte>  bytes;
    FileIoData         data;
    HRESULT            hr      = S_OK;



    if (!HasRange (command))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "R takes a range, first.lastR.");
        return;
    }

    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Here R reads a host file: type its name after R. To load from a tape, type R in the guest's Monitor and start the tape.");
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (command.text), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    wanted = (uint32_t) (last - command.a1) + 1;
    bytes.assign (content.begin(), content.begin() + std::min<size_t> (content.size(), wanted));

    if (!TryPokeRange (session, command.a1, bytes, reply))
    {
        return;
    }

    data.path        = command.text;
    data.echo        = session.GetHostFiles().GetPathEcho (command.text, "from", reply);
    data.address     = (Word) command.a1;
    data.isLoad      = true;
    data.requested   = wanted;
    data.transferred = (uint32_t) bytes.size();
    data.mismatch    = content.size() != wanted;
    reply.data       = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::WriteFile
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::WriteFile (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem  * files = nullptr;
    Word           last  = GetLast (command);
    std::string    content;
    FileIoData     data;
    HRESULT        hr    = S_OK;



    if (!HasRange (command))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "W takes a range, first.lastW.");
        return;
    }

    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Here W writes a host file: type its name after W. To save to a tape, press Record on the deck and type W in the guest's Monitor.");
        return;
    }

    if (!TryGetFiles (session, reply, files))
    {
        return;
    }

    for (uint32_t address = command.a1; address <= last; ++address)
    {
        content.push_back ((char) Peek (session.GetTarget(), (Word) address));
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    data.path        = command.text;
    data.echo        = session.GetHostFiles().GetPathEcho (command.text, "to", reply);
    data.address     = (Word) command.a1;
    data.requested   = (uint32_t) content.size();
    data.transferred = (uint32_t) content.size();
    reply.data       = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::RunAt
//
//  Through the session's own run, so a run started this way is a run like
//  any other: the budget applies, the breakpoints apply, and the stop is
//  announced.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::RunAt (DebugSession & session, Word address, Reply & reply)
{
    DebugCommand  go;



    go.verb       = DebugVerb::Go;
    go.sourceName = "G";
    go.mode       = CommandMode::Monitor;
    go.a3         = address;
    go.hasA3      = true;

    reply = session.Execute (go);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::TryGetFiles
//
////////////////////////////////////////////////////////////////////////////////

bool MonitorHandlers::TryGetFiles (DebugSession & session, Reply & reply, IFileSystem *& files)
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
//  MonitorHandlers::TryPokeRange
//
////////////////////////////////////////////////////////////////////////////////

bool MonitorHandlers::TryPokeRange (DebugSession & session, Word first, std::span<const Byte> bytes, Reply & reply)
{
    IDebugTarget & target = session.GetTarget();



    for (size_t i = 0; i < bytes.size(); ++i)
    {
        Word  address = (Word) (first + i);

        if (!target.TryPoke (address, bytes[i]))
        {
            reply.SetError (CommandStatus::Error, "memory not writable", std::format ("${:04X} cannot be written.", address));
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::GetLast
//
//  An end before the start is the start itself. The ROM's loops test the end
//  after each byte, so examine, verify, read and write always handle the
//  start byte once.
//
////////////////////////////////////////////////////////////////////////////////

Word MonitorHandlers::GetLast (const DebugCommand & command)
{
    return (command.hasA2 && command.a2 > command.a1) ? command.a2 : command.a1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::HasRange
//
//  Both ends of first.last, which R and W need. An end before the start is
//  still a range: GetLast makes it the start byte alone, as the ROM does.
//
////////////////////////////////////////////////////////////////////////////////

bool MonitorHandlers::HasRange (const DebugCommand & command)
{
    return command.hasA1 && command.hasA2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::Peek
//
////////////////////////////////////////////////////////////////////////////////

Byte MonitorHandlers::Peek (IDebugTarget & target, Word address)
{
    Byte  value = 0;



    target.TryPeek (address, value);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorHandlers::PokeWord
//
//  Low byte first, as the 6502 stores an address.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorHandlers::PokeWord (IDebugTarget & target, Word address, Word value)
{
    target.TryPoke (address,             (Byte) (value & kLowByte));
    target.TryPoke ((Word) (address + 1), (Byte) (value >> 8));
}
