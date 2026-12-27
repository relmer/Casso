#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/Panes/Preview/PreviewView.h"
#include "Ui/Debugger/SourceSyntax.h"

struct PreviewContent;





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewTextView
//
//  A preview drawn as text, which wraps and selects by character: a listing,
//  a document, a disassembly's lines.
//
////////////////////////////////////////////////////////////////////////////////

class PreviewTextView : public PreviewView
{
public:
    PreviewTextView (ExplorerPreviewManager & manager, ExplorerContext & context);

    void            Create                () override;
    void            Configure             () override;
    void            Layout                (const RECT & content) override;
    void            Hide                  () override;
    bool            UpdateScrollbarHover  (POINT at) override;
    bool            TickScrollbars        (int64_t nowMs) override;
    void            Fill                  (const PreviewContent & preview);

    //  A document filled before that has more in it now, at the same place in
    //  the text. UpdatePictures is for one that has only new pictures.
    void            Refill                (const PreviewContent & preview) { FillRows (preview, true); }
    void            UpdatePictures        (const PreviewContent & preview);
    void            SetVisible            (bool visible);
    void            SetZoom               (float zoom, std::optional<POINT> anchor = std::nullopt);
    bool            IsShowing             () const;
    bool            IsPinging             () const;
    LPCWSTR         GetCursorForPoint     (POINT clientPx) const;
    bool            TryGetScrollbarMenu   (const DxuiMouseEvent & ev, std::vector<DxuiPopupMenuItem> & outItems) const;
    bool            TryGetSelectionDetail (std::wstring & outDetail) const;
    void            ToggleLineAddresses   ();
    void            ToggleCrossReference  ();
    bool            IsCrossReference      () const { return m_crossReference; }
    IDxuiControl  * GetControl            () const { return m_text; }
    bool            IsOverMap             (POINT point) const { return m_text->IsVisible() && m_text->GetPictures().IsOverMap (point); }
    int             GetContentHeightPx    () const override { return m_text->IsVisible() ? m_text->GetContentHeightPx() : 0; }
    bool            IsAtTop               () const override { return !m_text->IsVisible() || m_text->GetScroll().GetTopLine() == 0; }
    int             GetScrollPx           () const override { return m_text->GetScroll().GetTopLine() * m_text->GetLayout().GetCellHeightPx(); }
    void            SetScrollPx           (int scrollPx) override { m_text->GetScroll().SetTopLine ((scrollPx + m_text->GetLayout().GetCellHeightPx() / 2) / (std::max) (1, m_text->GetLayout().GetCellHeightPx())); }
    void            SetScrollbarHidden    (bool isHidden) override { m_text->GetScroll().SetVerticalScrollbarHidden (isHidden); }

    bool            HandleKey             (const DxuiKeyEvent & ev);

    //  Every mouse event in the window: a move over a document's picture with
    //  tips, such as a Wizardry map, puts up the tip of the cell under the
    //  pointer, and any other event hides it.
    void            UpdateTipAt           (const DxuiMouseEvent & ev);

    //  The width a document's record tables are drawn as tables from;
    //  narrower, they are fields or cards.
    static constexpr int  s_kWideTableDip = 640;

private:
    void  ShowContextMenu   (int x, int y, int mapRow);
    void  CopyMap           (int row);
    bool  HandleTextMouse   (const DxuiMouseEvent & ev);
    bool  IsWide            () const;
    void  FillRows          (const PreviewContent & preview, bool keepPlace = false);
    void  GetPlace          (int & outParagraph, float & outWithin) const;
    void  SetPlace          (int paragraph, float within);
    int   GetLineParagraph  (int line) const;
    void  ArmPing           ();
    int   FindLegendColumns (const PreviewContent & preview, const SourceSyntax::Colors & colors, int entries);

    //  Where the keyboard opens the context menu, from the text's top left.
    static constexpr int  s_kMenuLeftDip = 24;
    static constexpr int  s_kMenuTopDip  = 40;

    static int  GetLegendEntryCount (const PreviewContent & preview);

    DxuiTextView      * m_text           = nullptr;
    bool                m_crossReference = false;
    LONG                m_tableWidth     = 0;      // the text's width the rows were built for
    std::vector<int>    m_rowParagraph;   // the document paragraph of each row
};
