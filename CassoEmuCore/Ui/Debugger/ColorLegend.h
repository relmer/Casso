#pragma once

#include "Debugger/HeatMapOptions.h"
#include "Ui/Debugger/DebuggerTextColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend
//
//  What each color the debugger window draws with means, said once: the
//  same sentence is a hovered element's tip and its line in its pane's color
//  key, and the swatch beside it is the color the theme in force gives it.
//  Syntax colors are not listed; they mean what the text says.
//
////////////////////////////////////////////////////////////////////////////////

class ColorLegend
{
public:
    enum class Meaning
    {
        PcMarker,
        PcRow,
        NavigatedRow,
        TargetRow,
        BranchTaken,
        BranchNotTaken,
        JumpTarget,
        JumpTaken,
        JumpNotTaken,
        BreakpointEnabled,
        BreakpointDisabled,
        BreakpointHover,
        Changed,
        Annotation,
        Result,
        DisabledWatch,
        UnverifiedFrame,
        LastReturn,
        RomByte,
        IoByte,
        LcBank1Box,
        LcBank2Box,
        AuxBox,
        MapMain,
        MapAux,
        MapLcBank1,
        MapLcBank2,
        MapRom,
        MapSlotRom,
        MapIo,
        MapSystemBank,
        MapBank,
        MapProtectedRam,
        HeatCode,
        HeatRead,
        HeatWrite,
        HeatSelfModifying,
        HeatSymbol,
        HeatPc,
        HeatStack,
        HeatBreakpoint,
        HeatReadWatch,
        HeatWriteWatch,
        HeadMotorOff,
        HeadMoving,
        HeadSettled,
        LampLit,
        HistoryEmpty,
        HistoryFull,
        HeatUnwritten,
        HeatChanged,
        MemoryUnread,
        Count,
    };

    //  How a meaning's swatch is drawn: a filled square for a fill or a
    //  bar, a square shaded across from a heat color's faintest shade to its
    //  full color, a sample of text on a row's fill, a sample of text in a
    //  text color, the PC's arrow, a dot, a ring, a short line, or a square's
    //  outline.
    enum class Swatch
    {
        Fill,
        Ramp,
        Row,
        Text,
        Italic,         // a sample in the text's own color, in italics
        Marker,
        Dot,
        Ring,
        Line,
        Outline,
    };

    //  Every color a meaning can take, which the window gathers from the theme
    //  in force.
    struct Palette
    {
        DebuggerTextColors::Set  text;
        uint32_t                 background = 0;
        uint32_t                 pcMarker   = 0;
        uint32_t                 breakpoint = 0;
        uint32_t                 muted      = 0;
        uint32_t                 disabled   = 0;
        uint32_t                 accent     = 0;
        uint32_t                 flash      = 0;
        uint32_t                 meterEmpty = 0;
        uint32_t                 meterFull  = 0;
    };

    //  The panes whose colors mean something, each with a legend of its own
    //  behind the info button on its toolbar. The status bar's history meter
    //  has its own tip and no button.
    enum class Pane
    {
        Disassembly,
        PCode,
        Source,
        Registers,
        Watch,
        Stack,
        CallStack,
        Memory,
        MemoryMap,
        BankedMemoryMap,
        HeatMap,
        HeatMapBlend,
        HeatMapCode,
        HeatMapData,
        HeatMapChanged,
        DiskHead,
        Breakpoints,
        StatusBar,
        SoftStack,          // a note and no colors
        SoftRegisters,      // a note and no colors
        Count,
    };

    struct Entry
    {
        Pane     pane    = Pane::Disassembly;
        Meaning  meaning = Meaning::PcRow;
        Swatch   swatch  = Swatch::Fill;
    };

    //  The legend's lines, grouped by the pane they are seen in, in the order
    //  the panes are listed; one pane's alone; and a pane's title.
    static const std::vector<Entry>  & GetEntries    ();
    static std::vector<Entry>          GetEntriesFor (Pane pane);
    static const wchar_t             * GetPaneTitle  (Pane pane);

    //  A paragraph above a pane's lines, about the pane rather than a color,
    //  or null for none.
    static const wchar_t             * GetPaneNote   (Pane pane);

    //  The heat map's legend for a view and Blend: only the colors that view
    //  can draw. HeatMap is the All view without Blend; HeatMapBlend adds the
    //  self-modifying color, and Code, Data and Changed list the colors they
    //  draw.
    static Pane  GetHeatMapPane (HeatMapOptions::View view, bool isBlend);

    //  The one-line meaning, which is also the tip over what it colors.
    static const wchar_t *  GetText (Meaning meaning);

    //  The sentence up to its colon, for a place with room for a few words:
    //  "Value changed" for "Value changed: a write that stored a different
    //  value". A sentence without a colon is whole.
    static std::wstring  GetLabel (Meaning meaning);

    //  The meaning's color in a palette.
    static uint32_t  GetArgb (Meaning meaning, const Palette & palette);

    //  The tip over the PC's branch arrow, whether it will be taken: "This
    //  branch will be taken", "This call will be taken".
    static std::wstring  GetBranchTip (const std::string & instruction, bool isTaken);

    //  The dotted arrow's, of the one the last step took: "This branch was
    //  taken".
    static std::wstring  GetTakenBranchTip (const std::string & instruction);

    //  The tip over the status bar's history meter, whose colors are fixed.
    static const wchar_t *  GetHistoryMeterTip();

    //  A swatch drawn as an image, for the shapes that are not text: a square
    //  filled or outlined, a dot, a ring, or a line across. Its edges are
    //  smoothed, so it scales down cleanly.
    static constexpr int  kSwatchPx = 48;

    //  A Ramp runs from `fromArgb` at the left to `argb` at the right.
    static std::shared_ptr<DxuiIconImage>  MakeSwatchIcon (Swatch swatch, uint32_t argb, uint32_t fromArgb = 0);

    //  A heat color's faintest shade, the left end of its Ramp swatch.
    static uint32_t  GetFaintest (Meaning meaning, uint32_t argb, const Palette & palette);

    //  A Ramp's colors, faintest to full, where the heat map draws a meaning
    //  on a scale of more than two stops; empty for the rest.
    static std::vector<uint32_t>  GetRampStops (Meaning meaning, const Palette & palette);
    //  Lines joined one to a line, empty ones left out.
    static std::wstring  JoinLines (const std::vector<std::wstring> & lines);

    //  A color in a word or two, for a tip that names one: its hue, "Dark"
    //  ahead of a deep one, and gray, black or white for one with little
    //  color, "Blue", "Dark green".
    static std::wstring  GetColorName (uint32_t argb);

private:
    static const wchar_t *  GetTransferNoun (const std::string & instruction);
};
