#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/InspectorSearch.h"
#include "Ui/DiskInspector/Components/IInspectorComponent.h"

class FindBar;
class IInspectorComponentHost;
class InspectorSession;
class InspectorTableView;





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart
//
//  Find: the bar docked under the toolbar, the Find results tab, stepping
//  through the hits, and the marks the views draw for them (FR-056).
//
////////////////////////////////////////////////////////////////////////////////

class FindPart : public IInspectorComponent
{
public:
    FindPart (InspectorSession & session, IInspectorComponentHost & host);

    void  Create () override;
    void  Tick   (int64_t nowMs) override;
    bool  OnKey  (const DxuiKeyEvent & ev) override;

    void  Layout             (const RECT & area, const DxuiDpiScaler & scaler);
    void  OpenFindBar        ();
    void  CloseFindBar       ();
    void  StepFind           (int step);
    void  RefreshFindResults ();
    void  RepeatFind         ();
    void  RebuildFindMarks   ();
    void  OnDiskStarted      (const DiskChange & change) override;
    void  OnAnalysisChanged  () override;
    void  OnPress            ();
    void  PaintBar           (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    bool  OnBarMouse         (const DxuiMouseEvent & ev);
    bool  IsBarAt            (POINT pointPx) const;

    //  The open bar's pattern box while it has the keys, or null; and the
    //  context menu of what is under a point on the bar. The bar isn't among
    //  the window's visible children, so the window passes both on.
    IDxuiControl *  GetFocusedInput   () const;
    bool            TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) const;

    InspectorTableView & GetResults () const { return *m_findResults; }

private:
    void  RunFind       (const DiskSearchQuery & query);
    void  SyncFindMarks ();
    void  SelectHit     (const SearchHit & hit);
    void  SelectHitB    (const SearchHit & hit);

    void                  AddImageHits (bool isRead);
    const DiskAnalysis &  GetSearched  () const;
    const DiskAnalysis *  GetSecond    () const;

    InspectorSession         & m_session;
    IInspectorComponentHost  & m_host;
    FindBar                  * m_findBar       = nullptr;
    InspectorTableView       * m_findResults   = nullptr;
    bool                       m_isImageColumn = false;
};
