#pragma once

#include "Pch.h"

class MachineBuilder;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposer
//
//  Draws one frame of a machine's screen from its scanline switch table. A
//  frame drawn in one state goes through the mode's Render, with the mixed-
//  mode text rows over it. A frame whose state changes partway down is drawn
//  in runs of lines, each in its mode. The caller sets the text color, the
//  flash state and the monochrome decode on the modes first.
//
////////////////////////////////////////////////////////////////////////////////

class VideoFrameComposer
{
public:
    //  AdvanceToBeam, SelectMode, and Draw together.
    static void  Compose       (MachineHost & machine, MachineBuilder & builder, uint32_t * framebuffer, int width, int height);

    static void  AdvanceToBeam (MachineHost & machine);
    static void  SelectMode    (MachineHost & machine, MachineBuilder & builder);
    static void  Draw          (MachineHost & machine, MachineBuilder & builder, uint32_t * framebuffer, int width, int height);

private:
    static constexpr int  kFirstMixedTextLine = 160;

    static Byte  GetDrawnState (const MachineHost & machine, int line);
    static void  DrawUniform   (MachineHost & machine, uint32_t * framebuffer, int width, int height);
    static void  DrawRuns      (MachineHost & machine, MachineBuilder & builder, uint32_t * framebuffer, int width, int height);
};