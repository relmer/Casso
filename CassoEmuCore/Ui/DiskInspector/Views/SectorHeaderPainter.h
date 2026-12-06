#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/InspectorView.h"

struct HeaderItem;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorHeaderPainter
//
//  The Sector data tab's header over the bytes: the selected sector's place,
//  its checks, its role and owners in a mapped volume, and the guest's
//  reads, writes and scans of it, on fixed lines.
//
////////////////////////////////////////////////////////////////////////////////

class SectorHeaderPainter
{
public:
    static constexpr int    kLines  = 2;
    static constexpr int    kRowDip = 22;
    static constexpr float  kGapDip = 20.0f;
    static constexpr size_t kGroups = 4;       // the header's groups of items: where, checks, role, owners and counts

    //  Where the header goes: the view's bounds, with its first line cut
    //  off at `firstLineRightPx`, short of the edit bar and the buttons.
    struct Target
    {
        IDxuiTextRenderer             & text;
        const IDxuiTheme              & theme;
        const DxuiDpiScaler           & scaler;
        const InspectorViewContext    & context;
        const RECT                    & bounds;
        float                           firstLineRightPx;
    };

    static void  Paint (const Target & to, const AnalyzedSector & sector, const TrackAnalysis & track);

private:
    static void  PaintItem (const Target & to, const HeaderItem & item, float x, float y, float rowH);
};
