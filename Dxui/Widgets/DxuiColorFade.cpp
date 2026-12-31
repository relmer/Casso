#include "Pch.h"

#include "Widgets/DxuiColorFade.h"
#include "Core/DxuiSystemSettings.h"
#include "Theme/DxuiColor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFade::DxuiColorFade
//
////////////////////////////////////////////////////////////////////////////////

DxuiColorFade::DxuiColorFade()
    : m_isAnimated (DxuiSystemSettings::Instance().AreAnimationsEnabled())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFade::GetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DxuiColorFade::GetColor (size_t index, uint32_t target, int durationMs)
{
    int64_t   now   = GetNow();
    uint32_t  color = target;



    if (index >= m_cells.size())
    {
        m_cells.resize (index + 1);
    }

    Cell  & cell = m_cells[index];

    if (!cell.isSet || !m_isAnimated)
    {
        cell = Cell { target, target, now, 0, true };
    }
    else if (cell.to != target)
    {
        cell = Cell { GetFaded (cell, now), target, now, durationMs, true };
    }

    color      = GetFaded (cell, now);
    m_isActive = m_isActive || color != target;

    return color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFade::IsActive
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiColorFade::IsActive()
{
    return std::exchange (m_isActive, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFade::GetFaded
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DxuiColorFade::GetFaded (const Cell & cell, int64_t now) const
{
    float  share = (cell.durationMs > 0) ? std::clamp ((float) (now - cell.startMs) / (float) cell.durationMs, 0.0f, 1.0f) : 1.0f;



    return DxuiColor::Lerp (cell.from, cell.to, share);
}
