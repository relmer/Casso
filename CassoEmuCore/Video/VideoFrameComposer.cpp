#include "Pch.h"

#include "Video/VideoFrameComposer.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::Compose
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::Compose (
    MachineHost     & machine,
    MachineBuilder  & builder,
    uint32_t        * framebuffer,
    int               width,
    int               height)
{
    AdvanceToBeam (machine);
    SelectMode    (machine, builder);
    Draw          (machine, builder, framebuffer, width, height);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::AdvanceToBeam
//
//  Brings the table up to the beam's position. The display state is reported
//  first, for a switch that was changed without going through the soft
//  switch bank, such as 80STORE set on the MMU directly.
//
//  The position is the start of the next instruction, without the bus-cycle
//  estimate, which is ahead of it after a fast instruction on the //c Plus.
//  A keyframe is then the same whether or not the frame before it was drawn.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::AdvanceToBeam (MachineHost & machine)
{
    const VideoScanner  & scanner = machine.GetVideoScanner();



    if (machine.GetRefs().softSwitches != nullptr)
    {
        machine.GetRefs().softSwitches->ReportDisplayState();
    }

    machine.GetScanlineSwitches().Advance (scanner.GetInstructionCycleInFrame(), scanner.GetInstructionCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::SelectMode
//
//  Sets the active video mode and the switch mirror: from the table when one
//  state covers the frame, and from the live switches otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::SelectMode (MachineHost & machine, MachineBuilder & builder)
{
    const ScanlineSwitchTable  & table = machine.GetScanlineSwitches();



    if (table.IsUniform())
    {
        builder.SelectVideoMode (table.GetLineState (0));
    }
    else
    {
        builder.SelectVideoMode();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::Draw
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::Draw (
    MachineHost     & machine,
    MachineBuilder  & builder,
    uint32_t        * framebuffer,
    int               width,
    int               height)
{
    if (machine.GetRefs().text40 == nullptr)
    {
        return;
    }

    if (machine.GetScanlineSwitches().IsUniform())
    {
        DrawUniform (machine, framebuffer, width, height);
    }
    else
    {
        DrawRuns (machine, builder, framebuffer, width, height);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::DrawUniform
//
//  The active mode's whole frame, then the text rows of a mixed screen. The
//  text modes redraw only the rows that changed since the last frame.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::DrawUniform (MachineHost & machine, uint32_t * framebuffer, int width, int height)
{
    constexpr int  kMixedFirstRow = 20;
    constexpr int  kMixedLastRow  = 24;
    MachineRefs  & refs           = machine.GetRefs();
    Byte           state          = machine.GetScanlineSwitches().GetLineState (0);
    bool           isMixed        = (state & ScanlineSwitchTable::kGraphics) != 0 && (state & ScanlineSwitchTable::kMixed) != 0;



    if (refs.activeVideoMode != nullptr)
    {
        refs.activeVideoMode->Render (nullptr, framebuffer, width, height);
    }

    if (isMixed && (state & ScanlineSwitchTable::k80Col) != 0)
    {
        refs.text80->SetPage2       (false);
        refs.text80->RenderRowRange (kMixedFirstRow, kMixedLastRow, nullptr, framebuffer, width, height);
    }
    else if (isMixed)
    {
        refs.text40->SetPage2       ((state & ScanlineSwitchTable::kPage2) != 0);
        refs.text40->RenderRowRange (kMixedFirstRow, kMixedLastRow, nullptr, framebuffer, width, height);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::GetDrawnState
//
//  A line's state, with the text lines of a mixed screen as text, so a run of
//  equal states is drawn by one mode.
//
////////////////////////////////////////////////////////////////////////////////

Byte VideoFrameComposer::GetDrawnState (const MachineHost & machine, int line)
{
    Byte  state = machine.GetScanlineSwitches().GetLineState (line);



    if ((state & ScanlineSwitchTable::kMixed) != 0 && line >= kFirstMixedTextLine)
    {
        state = static_cast<Byte> (state & ~ScanlineSwitchTable::kGraphics);
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer::DrawRuns
//
//  Each run of lines in one state, drawn by that state's mode. Other
//  pictures are now over the text rows, so the text modes' row caches are
//  dropped, and the modes' pages and the active mode are set from the
//  live switches again.
//
////////////////////////////////////////////////////////////////////////////////

void VideoFrameComposer::DrawRuns (
    MachineHost     & machine,
    MachineBuilder  & builder,
    uint32_t        * framebuffer,
    int               width,
    int               height)
{
    MachineRefs  & refs      = machine.GetRefs();
    VideoOutput  * mode      = nullptr;
    Byte           state     = 0;
    int            firstLine = 0;
    int            endLine   = 0;



    while (firstLine < ScanlineSwitchTable::kLineCount)
    {
        state   = GetDrawnState (machine, firstLine);
        endLine = firstLine + 1;

        while (endLine < ScanlineSwitchTable::kLineCount && GetDrawnState (machine, endLine) == state)
        {
            endLine++;
        }

        mode = builder.PrepareVideoMode (state);
        mode->RenderScanlines (firstLine, endLine, nullptr, framebuffer, width, height);

        firstLine = endLine;
    }

    refs.text40->InvalidateCache();
    refs.text80->InvalidateCache();

    builder.SelectVideoMode();
}