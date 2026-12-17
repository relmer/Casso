#pragma once

#include "Pch.h"

#include "Seams/Win32ShellIcons.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture
//
//  The CassoLink apple, a row of dots and the This PC icon, left to right.
//  The dots light from the apple to the PC and go dark in the same order,
//  then light from the PC to the apple and go dark in that order.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkConnectPicture : public IDxuiControl
{
public:
    static constexpr int      kIconDip     = 64;
    static constexpr int      kDotCount    = 6;
    static constexpr int      kDotDip      = 10;
    static constexpr int      kDotGapDip   = 14;    // between dots, and between an icon and its nearest dot
    static constexpr int      kPhaseCount  = 4;
    static constexpr int64_t  kDotStepMs   = 180;
    static constexpr int64_t  kCycleMs     = kDotStepMs * kDotCount * kPhaseCount;

    //  Whether a dot, 0 for the one nearest the apple, is lit at a time since
    //  the sequence started.
    static bool  IsDotLit     (int dot, int64_t elapsedMs);
    static int   GetWidthDip  ();

    //  The rows of clear pixels under an icon's art, for drawing icons whose art ends at
    //  different heights with their bottoms level.
    static int   GetClearRowsBelow (const DxuiIconImage & icon);

    void  SetElapsedMs (int64_t elapsedMs) { m_elapsedMs = elapsedMs; }

    void  Layout       (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  DrawIcon     (IDxuiTextRenderer & text, IShellIcons::Kind kind, float leftPx, float topPx, float sizePx);

    Win32ShellIcons  m_icons;
    DxuiDpiScaler    m_scaler;
    int64_t          m_elapsedMs = 0;
};
