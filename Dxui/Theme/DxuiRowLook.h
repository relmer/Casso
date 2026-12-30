#pragma once

#include "Pch.h"
#include "Theme/DxuiColor.h"
#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRowLook
//
//  How a row in a list or tree is filled and outlined, from its state, as
//  File Explorer draws its own. Measured from Explorer in the dark theme:
//
//    Selected, the row the keyboard is on, its pane focused   #505050, outlined #C3C3C3
//    Selected, another row, its pane focused (multi-select)   #626262, outlined in the accent
//    Selected, its pane not focused                           #333333, no outline
//    Under the pointer                                        #4D4D4D
//
//  The light theme outlines a selected row in a pane without focus as well;
//  the dark theme's outline for it is none.
//
//  A selected row under the pointer while its pane is not focused takes the
//  hover fill and the #C3C3C3 outline; the row the keyboard is on, with its
//  pane focused, is outlined whether it is selected or not. That outline is the
//  focus rectangle, so it is drawn only while that is visible.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiRowLook
{
    //  A drop target's outline is thicker than a selected row's, and its
    //  contrast with the pane and with a selected row is at least WCAG's
    //  minimum for a control's edge.
    static constexpr float     kDropOutlineDip   = 2.0f;
    static constexpr float     kDropEdgeContrast = 3.0f;
    static constexpr uint32_t  kDropFillAlpha    = 0x50000000u;

    uint32_t  fill = 0;
    uint32_t  edge = 0;

    //  The outline's thickness: one DIP in whole pixels, as Explorer draws it. A
    //  fraction, at 150% one and a half pixels, is smeared across two and reads
    //  as heavier than Explorer's.
    static float  GetOutlinePx (float oneDipPx) { return (std::max) (1.0f, std::floor (oneDipPx)); }

    static DxuiRowLook  Resolve (const IDxuiTheme & theme, bool selected, bool keyboardRow, bool hovered, bool paneFocused, bool cueShown = true)
    {
        DxuiRowLook  look;



        if (selected && paneFocused)
        {
            look.fill = keyboardRow ? theme.ContentSelection()     : theme.ContentSelectionMulti();
            look.edge = !keyboardRow ? theme.ContentSelectionMultiEdge() : cueShown ? theme.ContentSelectionEdge() : 0u;
        }
        else if (selected)
        {
            look.fill = hovered ? theme.ContentHover()         : theme.ContentSelectionInactive();
            look.edge = hovered ? theme.ContentSelectionEdge() : theme.ContentSelectionInactiveEdge();
        }
        else
        {
            look.fill = hovered ? theme.ContentHover() : 0u;
            look.edge = (keyboardRow && paneFocused && cueShown) ? theme.ContentSelectionEdge() : 0u;
        }

        return look;
    }

    //  The row a dragged item would be dropped on: tinted and outlined in the
    //  accent, so it is easy to see beside the selected row.
    static DxuiRowLook  ResolveDropTarget (const IDxuiTheme & theme)
    {
        uint32_t     pane      = theme.ContentBackground() | 0xFF000000u;
        uint32_t     selection = DxuiColor::Composite (theme.ContentSelection(), pane);
        uint32_t     accent    = theme.Accent() | 0xFF000000u;
        DxuiRowLook  look;



        look.fill = DxuiColor::Composite ((accent & 0x00FFFFFFu) | kDropFillAlpha, pane);
        look.edge = DxuiColor::ComputeInkForContrast (accent,    pane,      kDropEdgeContrast);
        look.edge = DxuiColor::ComputeInkForContrast (look.edge, selection, kDropEdgeContrast);

        return look;
    }
};
