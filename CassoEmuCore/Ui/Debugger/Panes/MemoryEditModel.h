#pragma once

#include "Debugger/Reply.h"
#include "Ui/Debugger/ByteChanges.h"
#include "Ui/Debugger/MemoryRegionKeys.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryEditModel
//
//  One memory window's bytes, as the hex view reads them, and its edits.
//
//  THE WHOLE ADDRESS SPACE, FROM ONE SNAPSHOT'S WINDOW. The view asks for the
//  rows it draws anywhere in the 64K; the model answers from the bytes the
//  CPU thread last read for this window and zero elsewhere, and the window
//  moves what the CPU thread reads as the view scrolls.
//
//  AN EDIT IS A PATCH ACTION. Each write from the view becomes a PATCH action
//  for the host to run, and its bytes are drawn at once rather than after the
//  next snapshot. A write to an I/O address, or to a byte outside every read
//  for this window, fails: writing I/O has effects only OUT should cause, and
//  an unread byte has no replaced value for undo to restore.
//
//  UNDO IS THIS WINDOW'S. Each edit in the history has the bytes it replaced
//  and the bytes it wrote. Undo writes the replaced bytes back, most recent
//  first, and redo writes an undone edit's bytes again; a new edit clears
//  what could be redone. Either one writes only while memory contains the
//  step's bytes there: the bytes the edit wrote, for undo, and the bytes it
//  replaced, for redo. The model compares the bytes it last read, and the
//  session compares memory itself before it writes. Neither runs while the
//  machine runs, which is when the session takes no memory writes, so the
//  edit stays in the history.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryEditModel : public IDxuiHexSource
{
public:
    static constexpr uint8_t  kMarkNone    = 0;
    static constexpr uint8_t  kMarkIo      = 1;
    static constexpr uint8_t  kMarkRom     = 2;
    static constexpr uint8_t  kMarkChanged = 3;

    //  A byte no read has reached yet, whose value and region are unknown.
    static constexpr uint8_t  kMarkUnread  = 4;

    //  A byte that differs from its counterpart in the range compared with.
    static constexpr uint8_t  kMarkDiffers = 5;

    //  The regions a window outlines, as MemoryRegionKeys has them.
    static constexpr uint16_t  kRegionRom          = MemoryRegionKeys::kRegionRom;
    static constexpr uint16_t  kRegionIo           = MemoryRegionKeys::kRegionIo;
    static constexpr uint16_t  kRegionLcBank1      = MemoryRegionKeys::kRegionLcBank1;
    static constexpr uint16_t  kRegionLcBank2      = MemoryRegionKeys::kRegionLcBank2;
    static constexpr uint16_t  kRegionAux          = MemoryRegionKeys::kRegionAux;
    static constexpr uint16_t  kRegionExpansionRom = MemoryRegionKeys::kRegionExpansionRom;
    static constexpr uint16_t  kRegionSlotRom      = MemoryRegionKeys::kRegionSlotRom;
    static constexpr uint16_t  kRegionSlotIo       = MemoryRegionKeys::kRegionSlotIo;

    using RegionColors = MemoryRegionKeys::Colors;

    static uint16_t      GetRegionKey   (MemoryRegion region, Word address) { return MemoryRegionKeys::GetKey (region, address); }
    static std::wstring  GetRegionLabel (uint16_t key)                       { return MemoryRegionKeys::GetLabel (key, {}); }

    void  SetRegionColors (const RegionColors & colors)             { m_regionColors = colors; }

    //  The card in each slot, which labels the slot's ranges, and the
    //  model's directory name, which labels the parts of its ROM.
    void  SetSlotCards    (const MemoryRegionKeys::SlotCards & cards) { m_slotCards = cards; }
    void  SetMachineId    (const std::string & machineId)             { m_machineId = machineId; }

    //  The symbols a byte's tip gives the name of.
    void  SetSymbols      (std::shared_ptr<const std::vector<SymbolInfo>> symbols) { m_symbols = std::move (symbols); }

    //  An edit's bytes, which the window writes at the address directly. For
    //  an undo or redo, `required` is what memory must contain there first;
    //  for a new edit it is empty.
    using PatchFn = std::function<void (Word address, std::span<const Byte> bytes, std::span<const Byte> required)>;

    void  SetOnPatch (PatchFn fn) { m_onPatch = std::move (fn); }

    //  The bytes a snapshot read for this window, one region per byte; an
    //  unreadable (I/O) byte is empty. A byte whose value differs from the
    //  one an earlier snapshot read at its address is marked changed, as
    //  ByteChanges says, whether the machine or an edit changed it.
    void  SetContents (Word first, std::vector<std::optional<Byte>> bytes, std::vector<MemoryRegion> regions);

    //  Every byte read, edit and comparison dropped, as the window moves to
    //  another memory space with other bytes at the same addresses.
    void  Clear       ();

    //  Whether the machine is stopped, which holds the changed marks.
    void  SetPaused   (bool isPaused) { m_isPaused = isPaused; }

    //  The machine's cycle count at the snapshot, which is how a stop after a
    //  run is told from another look at the same stop.
    void  SetCycles   (uint64_t cycles) { m_cycles = cycles; }

    uint64_t  GetByteCount      () const override { return kAddressSpace; }
    void      ReadBytes         (uint64_t offset, std::span<uint8_t> out) const override;
    void      ReadMarks         (uint64_t offset, std::span<uint8_t> out) const override;
    bool      WriteBytes        (uint64_t offset, std::span<const uint8_t> bytes) const override;
    bool      TryGetByteTip     (uint64_t offset, std::wstring & tip) const override;
    void      ReadRegions       (uint64_t offset, std::span<uint16_t> out) const override;
    bool      TryGetRegionStyle (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const override;

    //  Where the view's rows start relative to a row boundary, less than a
    //  row's bytes, which can be more than 16. Offset 0 is address `phase`, so
    //  Go to can put any address at a row's start.
    void  SetPhase     (Word phase) { m_phase = phase; }
    Word  GetPhase     () const     { return m_phase; }
    Word  GetAddressOf (uint64_t offset) const { return (Word) ((offset + m_phase) & 0xFFFF); }

    //  The region of a byte this window was shown, for saying why an edit there
    //  was refused.
    std::optional<MemoryRegion>  TryGetRegion (Word address) const;

    //  A comparison's differing bytes, each with the other range's value,
    //  marked; with `showOther`, drawn as the other range's values.
    void  SetComparison   (std::map<Word, Byte> others, bool showOther) { m_others = std::move (others); m_showOther = showOther; }
    void  ClearComparison ()       { m_others.clear(); m_showOther = false; }
    bool  HasComparison   () const { return !m_others.empty(); }
    bool  IsShowingOther  () const { return m_showOther; }
    void  SetShowOther    (bool showOther) { m_showOther = showOther; }

    //  False, with `outChanged` set, when memory at a byte the step writes
    //  over differs from the step's bytes. The step is dropped: it can
    //  never be taken, and the steps before it can.
    bool  Undo         (std::optional<Word> & outChanged);
    bool  Redo         (std::optional<Word> & outChanged);
    bool  Undo         () { std::optional<Word> changed; return Undo (changed); }
    bool  Redo         () { std::optional<Word> changed; return Redo (changed); }
    bool  CanUndo      () const { return m_isPaused && !m_history.empty(); }
    bool  CanRedo      () const { return m_isPaused && !m_redo.empty(); }
    void  ClearHistory ()       { m_history.clear(); m_redo.clear(); }

    //  The edits to undo and to redo as a debug project saves them, the two
    //  lists apart at a bar and each edit its address, the bytes it replaced
    //  and the bytes it wrote, apart at colons. FromText replaces the
    //  history; the history is left empty for text it cannot read.
    std::string   GetHistoryText () const;
    void          SetHistoryText (const std::string & text);

    //  The newest edit Undo or Redo would act on, as "change 2 bytes at $0300".
    std::wstring  GetUndoText () const;
    std::wstring  GetRedoText () const;

private:
    static constexpr uint64_t  kAddressSpace = 0x10000;

    struct Edit
    {
        Word               address = 0;
        std::vector<Byte>  replaced;
        std::vector<Byte>  written;
    };

    bool  TryGetShown   (uint64_t address, size_t & outIndex) const;
    void  SendPatch     (Word address, std::span<const Byte> bytes, std::span<const Byte> required = {}) const;

    //  The first byte from `address` whose last read value differs from
    //  `required`. A byte with no read value counts as a match.
    std::optional<Word>  FindChanged (Word address, const std::vector<Byte> & required) const;

    //  Puts `bytes` from `address` into the current read and into the bytes
    //  of earlier reads, so the window draws them at once.
    void  ShowWritten   (Word address, const std::vector<Byte> & bytes);

    //  The byte and region at an address from the current read, or else from
    //  the last read that reached it. False for an address none has.
    bool  TryGetKnown   (Word address, std::optional<Byte> & outByte, MemoryRegion & outRegion) const;

    //  An undo or redo checked against bytes only an earlier read had, out
    //  of the window: the next read of them confirms it or puts it back.
    struct Unconfirmed
    {
        bool               isUndo  = true;
        Word               address = 0;
        std::vector<Byte>  sent;
        std::vector<Byte>  before;
    };

    bool  IsShownWhole  (Word address, size_t count) const;
    void  ConfirmStep   ();

    Word                                      m_first    = 0;
    ByteChanges                               m_changes;
    Word                                      m_phase    = 0;
    bool                                      m_isPaused = true;
    uint64_t                                  m_cycles   = 0;
    mutable std::vector<std::optional<Byte>>  m_bytes;
    std::vector<MemoryRegion>                 m_regions;

    //  A comparison's other values by address, and whether they are drawn.
    std::map<Word, Byte>                      m_others;
    bool                                      m_showOther = false;

    //  Every read's bytes and regions, kept by address, so a window scrolled
    //  past its read draws what it was last shown there rather than unmarked
    //  zeros until the next read arrives. A region is kept one above its
    //  value; zero is an address no read has reached.
    std::vector<std::optional<Byte>>                m_keptBytes;
    std::vector<uint8_t>                            m_keptRegions;
    mutable std::vector<Edit>                       m_history;
    mutable std::vector<Edit>                       m_redo;
    std::optional<Unconfirmed>                      m_unconfirmed;
    PatchFn                                         m_onPatch;
    RegionColors                                    m_regionColors;
    MemoryRegionKeys::SlotCards                     m_slotCards;
    std::string                                     m_machineId;
    std::shared_ptr<const std::vector<SymbolInfo>>  m_symbols;
};
