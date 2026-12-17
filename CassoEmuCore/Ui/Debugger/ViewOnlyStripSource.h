#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ViewOnlyStripSource
//
//  An image strip source that passes another source's pictures, labels and
//  playhead through and ignores every click and drag, for a strip that is
//  only looked at. The end labels are not buttons.
//
////////////////////////////////////////////////////////////////////////////////

class ViewOnlyStripSource : public IDxuiImageStripSource
{
public:
    explicit ViewOnlyStripSource (IDxuiImageStripSource & inner) : m_inner (inner) {}

    void          SetCellLayout            (int count, SIZE cellPx) override                                         { m_inner.SetCellLayout (count, cellPx); }
    Image         GetCellImage             (int index) override                                                      { return m_inner.GetCellImage (index); }
    Image         GetPreviewImage          (int index) override                                                      { return m_inner.GetPreviewImage (index); }
    void          OnCellClicked            (int index) override                                                      { (void) index; }
    int           GetMarkedCell            () override                                                               { return m_inner.GetMarkedCell(); }
    void          SetHoveredCell           (int index) override                                                      { m_inner.SetHoveredCell (index); }
    bool          TryGetCellLabels         (int index, std::wstring & outTop, std::wstring & outBottom) override     { return m_inner.TryGetCellLabels (index, outTop, outBottom); }
    bool          TryGetLabelsAt           (int index, float offset, std::wstring & outTop, std::wstring & outBottom) override { return m_inner.TryGetLabelsAt (index, offset, outTop, outBottom); }
    void          OnStripClicked           (int index, float offset) override                                        { (void) index; (void) offset; }
    bool          TryGetPlayhead           (float & outOffset, std::wstring & outTop, std::wstring & outBottom) override { return m_inner.TryGetPlayhead (outOffset, outTop, outBottom); }
    void          OnPlayheadDragged        (float offset, bool isFinal) override                                     { (void) offset; (void) isFinal; }
    std::wstring  GetLeadingLabel          () override                                                               { return m_inner.GetLeadingLabel(); }
    std::wstring  GetLeadingTip            () override                                                               { return m_inner.GetLeadingTip(); }
    void          OnLeadingLabelClicked    () override                                                               {}
    std::wstring  GetTrailingLabel         () override                                                               { return m_inner.GetTrailingLabel(); }
    bool          IsTrailingLabelAccented  () override                                                               { return m_inner.IsTrailingLabelAccented(); }
    bool          IsTrailingLabelClickable () override                                                               { return false; }
    std::wstring  GetTrailingTip           () override                                                               { return m_inner.GetTrailingTip(); }
    void          OnTrailingLabelClicked   () override                                                               {}

private:
    IDxuiImageStripSource  & m_inner;
};
