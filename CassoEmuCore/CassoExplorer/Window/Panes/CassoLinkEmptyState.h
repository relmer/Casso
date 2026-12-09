#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CatalogModel.h"
#include "CassoExplorer/Model/Location.h"

struct ExplorerContext;
class  MarkdownPane;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState
//
//  The CassoLink folder with no connections. A short description of
//  CassoLink and buttons to get started, take the CassoLink tour and save
//  the CassoLink disk are drawn in the list's place.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkEmptyState
{
public:
    explicit CassoLinkEmptyState (ExplorerContext & context);

    static constexpr int  kPaddingDip      = 24;
    static constexpr int  kButtonHeightDip = 32;
    static constexpr int  kButtonGapDip    = 8;
    static constexpr int  kStartWidthDip   = 140;
    static constexpr int  kTourWidthDip    = 200;
    static constexpr int  kSaveWidthDip    = 230;
    static constexpr int  kPageWidthDip    = 760;   // past this, the page is not widened

    static constexpr const wchar_t *  kStartLabel = L"Get started";
    static constexpr const wchar_t *  kTourLabel  = L"Take the CassoLink tour";
    static constexpr const wchar_t *  kSaveLabel  = L"Save CassoLink disk image...";
    static constexpr const char    *  kAbout      = "CassoLink lets you connect your PC to your Apple and transfer files or whole disks between "
                                                    "them. CassoLink can connect to your Apple over a serial null-modem cable, an Ethernet "
                                                    "cable, a Wi-Fi modem, or an audio cable.";

    //  Whether the location is the CassoLink folder and none of its rows is a
    //  connection.
    static bool  IsEmptyCassoLink (const Location & location, const std::vector<CatalogRow> & rows);

    void  Create      ();
    void  Layout      (const RECT & rect);
    void  SetVisible  (bool visible);
    bool  IsVisible   () const { return m_isVisible; }

    //  Returns true when the page's height changed since the last paint, so
    //  the window paints again.
    bool  Tick        ();

private:
    void  OpenLink    (const std::string & url);

    ExplorerContext   & m_context;
    MarkdownPane      * m_page      = nullptr;
    DxuiButton        * m_start     = nullptr;
    DxuiButton        * m_tour      = nullptr;
    DxuiButton        * m_save      = nullptr;
    bool                m_isVisible = false;
};
