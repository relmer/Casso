#pragma once

#include "Debugger/Handlers/ListingCursor.h"
#include "Debugger/IDebugCommandHandler.h"

class IDebugTarget;
struct DataBlockEntry;
class DataBlockTable;
class Microcode;
class SymbolTable;





////////////////////////////////////////////////////////////////////////////////
//
//  DataDirectiveHandlers
//
//  The data directives Z, DB, DB2, DB4, DB8, DW, DW2, DW4, ASC, DF and DA,
//  X to remove a range and B to list the blocks; U, which disassembles and
//  shows a data block's range as its directive; and A, which enters the
//  line assembler.
//
//  U with no range continues from where the last listing ended, in the same
//  bank.
//
////////////////////////////////////////////////////////////////////////////////

class DataDirectiveHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    // Lines from first, until last or count lines, whichever comes first
    // when both are given. The end address of the listing is returned. With
    // pc, an instruction that would run over it stops short of it, as bytes,
    // so the PC always starts a line; the same for start, an address a view
    // was sent to.
    static Word  Disassemble (DebugSession & session, Word first, std::optional<Word> last, int count, DisassemblyData & data, std::optional<Word> pc = std::nullopt,
                              std::optional<Word> start = std::nullopt);

    // The same for Z80 code at Z80 addresses, with no data blocks or labels.
    static Word  DisassembleZ80 (IDebugTarget & target, const SymbolTable * symbols, Word first, std::optional<Word> last, int count, DisassemblyData & data, std::optional<Word> pc = std::nullopt,
                                 std::optional<Word> start = std::nullopt);

    // The one of the two for the session's current processor.
    static Word  DisassembleCurrent (DebugSession & session, Word first, std::optional<Word> last, int count, DisassemblyData & data, std::optional<Word> pc = std::nullopt,
                                     std::optional<Word> start = std::nullopt);

    // The symbol put in a line's operand: for an I/O address, the one for the
    // direction the opcode accesses it in.
    static void  ChooseOperandSymbol (DebugSession & session, DisassemblyLine & line);
    static void  ChooseOperandSymbol (const SymbolTable & symbols, const Microcode * instructionSet, DisassemblyLine & line, const DebugAddress & resolved = {});

    // Whether an address has a symbol that could label code, where a
    // listing cuts an instruction running over it.
    static bool  IsCodeLabel    (const DebugSession & session, Word address);
    static bool  IsZ80CodeLabel (const SymbolTable & symbols, Word address);

    // The directive's kind, items per line and bytes per item from its name.
    static bool  TryGetShape   (const std::string & name, DataBlockKind & kind, int & perLine, int & itemBytes);

private:
    static constexpr int   kDefaultLines   = 20;
    static constexpr int   kMaxLines       = 0x10000;
    static constexpr int   kFloatBytes     = 5;
    static constexpr int   kWordBytes      = 2;
    static constexpr int   kBytesPerLine   = 8;
    static constexpr int   kWordsPerLine   = 4;
    static constexpr int   kTextPerLine    = 32;
    static constexpr Word  kIoFirst        = 0xC000;
    static constexpr Word  kIoLast         = 0xC0FF;
    static constexpr Byte  kHighBit        = 0x80;
    static constexpr Byte  kLowBits        = 0x7F;
    static constexpr Byte  kFirstPrint     = 0x20;
    static constexpr Byte  kDelete         = 0x7F;

    void         Define         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Remove         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  ListBlocks     (DebugSession & session, Reply & reply);
    void         List           (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  EnterAssembler (DebugSession & session, const DebugCommand & command, Reply & reply);

    static void         MakeDataLine (DebugSession & session, const DataBlockEntry & block, Word address, DisassemblyLine & line);
    static std::string  FormatItems  (const DataBlockEntry & block, std::span<const Byte> bytes);
    static bool         IsControl    (Byte b);
    static double       DecodeFloat  (std::span<const Byte> bytes);
    static Byte         Peek         (IDebugTarget & target, Word address);

    ListingCursor  m_list;
    Word           m_nextZ80List = 0;
};
