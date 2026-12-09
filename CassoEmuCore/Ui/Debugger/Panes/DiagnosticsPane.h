#pragma once

#include "Debugger/DiagnosticsSnapshot.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/Panes/DiskHeadView.h"

class CharacterSetView;
class DacMeterView;
class DebuggerPaneFrame;
class MemoryMapBar;
class MeterBar;
class SoundBoardView;





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane
//
//  One device's panel: its groups and rows in a list, with the bit decode of a
//  row beside its value, and above them the graphic the device's payload asks
//  for, if any.
//
//  NOTHING HERE KNOWS A DEVICE. The rows are drawn as published and the
//  graphic is chosen by the payload's type, so a device on a future machine
//  gets a panel by publishing rows. The panel is read-only: it shows state and
//  changes none.
//
//  The window owns the list and the graphics as child controls; the pane
//  holds pointers to them and a frame that stacks them into one dockable pane.
//
////////////////////////////////////////////////////////////////////////////////

class DiagnosticsPane
{
public:
    //  The bar, when given, is visible over a disk head alone, for its choice
    //  of drives. The character set and DAC views, when given, are visible over
    //  their payloads.
    DiagnosticsPane (std::string id, std::wstring title, DxuiListView * list, MemoryMapBar * map, DiskHeadView * head, MeterBar * meters, SoundBoardView * board,
                     IDxuiControl * driveBar = nullptr, CharacterSetView * charset = nullptr, DacMeterView * dac = nullptr);

    DiagnosticsPane (const DiagnosticsPane &)             = delete;
    DiagnosticsPane & operator= (const DiagnosticsPane &) = delete;

    const std::string   & GetId           () const { return m_id; }
    const std::wstring  & GetTitle        () const { return m_title; }
    DxuiListView        * GetList         () const { return m_list; }
    DiskHeadView        * GetHead         () const { return m_head; }
    MemoryMapBar        * GetMap          () const { return m_map; }
    SoundBoardView      * GetBoard        () const { return m_board; }
    CharacterSetView    * GetCharacterSet () const { return m_charset; }
    DacMeterView        * GetDac          () const { return m_dac; }
    DebuggerPaneFrame   * GetFrame        () const { return m_frame.get(); }

    //  The key the info button opens, or none: a memory map's or a disk
    //  head's colors.
    std::optional<ColorLegend::Pane>  GetColorKey () const;

    //  Every control of the pane, graphics first, in the order they stack.
    std::vector<IDxuiControl *>     GetControls () const;

    //  The list's columns; the window makes it dense as it does every pane.
    void  Configure ();

    //  Shows a snapshot, and returns whether the graphic changed kind, which
    //  the frame has to lay out again to show.
    bool  Apply     (const DiagnosticsSnapshot & snapshot);

    //  The disk head's marker sweeps and fades between snapshots.
    void  Tick      (int64_t nowMs) { m_head->Tick (nowMs); }

    //  The list rows for a snapshot: a row for each group's title, then its
    //  rows as label, value and bits, a clear bit's name dimmed.
    static std::vector<std::vector<DxuiListView::Cell>>  MakeRows (const DiagnosticsSnapshot & snapshot);

    //  The bit decode as one cell: the names in order, each clear one dimmed.
    static DxuiListView::Cell  MakeBitsCell (const std::vector<DiagnosticsBit> & bits);

    //  A switch's value: ON at full strength, off dimmed. Any other value
    //  as published.
    static DxuiListView::Cell  MakeValueCell (const DiagnosticsRow & row);

    //  The graphic is kept this far below the pane's top; its sides line its
    //  labels up with the pane's title.
    static constexpr int  kGraphicInsetDip = 6;

private:
    enum class Visual
    {
        None,
        MemoryMap,
        DiskHead,
        Meters,
        SoundBoard,
        CharacterSet,
        DacMeter,
    };

    std::string                         m_id;
    std::wstring                        m_title;
    DxuiListView                      * m_list    = nullptr;
    MemoryMapBar                      * m_map     = nullptr;
    DiskHeadView                      * m_head    = nullptr;
    MeterBar                          * m_meters  = nullptr;
    SoundBoardView                    * m_board   = nullptr;
    CharacterSetView                  * m_charset = nullptr;
    DacMeterView                      * m_dac     = nullptr;
    std::unique_ptr<DebuggerPaneFrame>  m_frame;

    Visual                              m_visual = Visual::None;
};
