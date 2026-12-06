#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorTips
//
//  The tip over the block map and the hex view. The map's appears at once
//  and follows the pointer, as the File map grid's does in the disk
//  inspector. The hex view's appears after the usual delay and is put up
//  again only when its text changes. While the bytes scroll under a stationary
//  pointer it is hidden, rather than moved at each step, and it appears
//  again after the delay once they stop. Both hide on a press, the wheel,
//  or the pointer leaving.
//
////////////////////////////////////////////////////////////////////////////////

class BlockInspectorTips
{
public:
    BlockInspectorTips (IBlockDisplay & display, IBlockJobs & jobs);

    void  SetPopupHost (DxuiHwndSource * host) { m_tooltip.SetPopupHost (host); }
    void  SetTheme     (const IDxuiTheme & theme) { m_tooltip.SetTheme (theme); }
    void  Layout       (const DxuiDpiScaler & scaler, int widthPx, int heightPx);
    void  Tick         (int64_t nowMs);
    void  OnMouse      (const DxuiMouseEvent & ev);

private:
    void  Update (POINT pointPx);

    IBlockDisplay  & m_display;
    IBlockJobs     & m_jobs;
    DxuiTooltip      m_tooltip;
    std::wstring     m_text;                  // the tip last requested
    POINT            m_point   = { -1, -1 };  // where it was requested
    POINT            m_moved   = {};          // where the pointer last moved to
    bool             m_isMoved = false;       // a move since the last tick
};
