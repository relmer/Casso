#include "Pch.h"

#include "CassoExplorer/Window/AlignmentTestView.h"
#include "CassoExplorer/Window/DriveAlignmentChart.h"
#include "CassoExplorer/Window/DriveTestPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestView::CreateResults
//
//  A dot's color is the health its line has when it is painted.
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTestView::CreateResults()
{
    DxuiScrollPanel  & panel = m_pane.GetPanel();



    for (Line & line : m_lines)
    {
        line.dot = panel.CreateChild<DxuiStatusDot>();
        line.dot->SetColorFn ([&line] (const IDxuiTheme & theme) { return DriveTestTreeModel::GetHealthColor (line.health, theme); });
        line.dot->SetVisible (false);

        line.word = m_pane.CreateLabel (L"");
        line.text = m_pane.CreateLabel (L"");
    }

    m_chart = panel.CreateChild<DriveAlignmentChart>();
    m_chart->GetTips().SetHost (m_pane.GetHost().GetPopupHost(), &panel);

    m_pane.AddStop (*m_chart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestView::PlaceResults
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTestView::PlaceResults (int left, int right, int top)
{
    DxuiScrollPanel  & panel  = m_pane.GetPanel();
    int                labelH = m_pane.ToPx (DriveTestPage::kLabelHeightDip);
    int                dotPx  = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_pane.GetHost().GetScaler()));
    int                wordL  = left + dotPx + m_pane.ToPx (DriveTestAreaPane::kDotGapDip);
    int                textL  = wordL + m_pane.ToPx (DriveTestPage::kWordWidthDip);
    int                dotY   = 0;



    for (const Line & line : m_lines)
    {
        dotY = top + (labelH - dotPx) / 2;

        panel.PlaceChild (*line.dot,  RECT { left, dotY, left + dotPx, dotY + dotPx });
        panel.PlaceChild (*line.word, RECT { wordL, top, textL, top + (line.dot->IsVisible() ? labelH : 0) });

        top = m_pane.PlaceText (*line.text, textL, right, top);
    }

    panel.PlaceChild (*m_chart, RECT { left, top, right, top + m_pane.ToPx ((int) std::ceil (DriveAlignmentChart::GetHeightDip())) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTestView::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTestView::Apply (const DriveTestPageModel & model)
{
    DriveTestPageModel::AlignmentLines  lines     = model.GetAlignmentLines();
    bool                                isChanged = false;



    for (size_t index = 0; index < m_lines.size(); index++)
    {
        Line  & line = m_lines[index];

        isChanged   = SetText (*line.text, lines[index].text) || isChanged;
        line.health = DriveTestTreeModel::GetLevelHealth (lines[index].level);

        line.word->SetText   (lines[index].isShown ? DriveTestTreeModel::GetHealthText (line.health) : std::wstring());
        line.dot->SetVisible (lines[index].isShown);
    }

    m_chart->SetRun       (model.GetAlignmentRun());
    m_chart->SetFocusable (model.HasAlignmentReads());

    return isChanged;
}
