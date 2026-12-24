#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/ActionsA2retroNet.h"

struct ExplorerContext;
class  DxuiInfoBar;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListBars
//
//  The infobars above the file list: a search's regular expression that
//  isn't valid, and an A2Pico card's A2retroNET drives at the card's root,
//  with Repair for a settings file with CR LF line ends, and an image on the
//  card offered as a free drive. Each is put away for
//  the location it was closed at.
//
//  The card is read on the calling thread until StartReading, and on a
//  worker thread after it. The bar is then filled from the last read of the
//  folder, and again when the worker posts its next read.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerListBars
{
public:
    using RelayoutFn = std::function<void ()>;

    explicit ExplorerListBars (ExplorerContext & context) : m_context (context) {}
    ~ExplorerListBars ();

    ExplorerListBars (const ExplorerListBars &)             = delete;
    ExplorerListBars & operator= (const ExplorerListBars &) = delete;

    //  The bars, as children of the window. `relayout` is called to lay the
    //  pane out again when a click in a bar makes a bar visible or hidden.
    void  Create        (RelayoutFn relayout);

    //  The card is read on a worker thread, which posts `msg` to `hwnd`
    //  after each read.
    void  StartReading  (HWND hwnd, UINT msg);

    //  The bars for the location on display. True when a bar became visible
    //  or hidden.
    bool  Fill          ();

    //  The card bar from the worker's last read. True when the bar became
    //  visible or hidden.
    bool  TakeCardRead  ();

    //  The visible bars at the top of the rect, and the rect below them.
    RECT  Layout        (const RECT & rect);

    DxuiInfoBar & GetCardBar () { return *m_cardBar; }

    //  The bars top to bottom, and the one the keyboard is on, or -1.
    static constexpr int  kBarCount = 2;

    DxuiInfoBar & GetBar      (int index) const { return (index == 0) ? *m_searchBar : *m_cardBar; }
    void          SetBarFocus (int index);

private:
    enum class CardAction { Drives, Repair, WritePo, SetDrive };

    struct CardRead
    {
        std::wstring               folder;        // the folder read, or empty for none
        std::vector<std::wstring>  candidates;    // the images offered as a drive, in order
        bool                       isCard   = false;
        ActionsA2retroNet::Card    card;
        std::vector<std::wstring>  convertible;
        std::wstring               setPath;
        int                        setDrive = 0;
    };

    static std::wstring  DescribeFiles (const std::vector<std::wstring> & paths);

    bool      FillSearchBar ();
    bool      FillCardBar   ();
    bool      ShowCardBar   ();
    CardRead  ReadCard      (const std::wstring & folder, const std::vector<std::wstring> & candidates);
    void      RunReads      ();
    void      RunCardAction (size_t index);

    ExplorerContext            & m_context;
    RelayoutFn                   m_relayout;
    DxuiInfoBar                * m_searchBar       = nullptr;
    DxuiInfoBar                * m_cardBar         = nullptr;
    std::wstring                 m_searchBarClosed;   // the search whose infobar was closed
    std::wstring                 m_cardBarClosed;   // the folder whose card infobar was closed
    ActionsA2retroNet::Card      m_card;
    std::vector<CardAction>      m_cardActions;   // the card infobar's buttons, in order
    std::vector<std::wstring>    m_cardLabels;   // the labels the buttons were made with
    std::vector<std::wstring>    m_convertible;   // the images to convert to .po
    std::vector<std::wstring>    m_settable;   // images copied or written to a card, offered as a drive
    std::wstring                 m_setPath;   // the image Set as drive sets
    int                          m_setDrive        = 0;   // its drive, from 1, or 0 for no offer
    CardRead                     m_read;   // the last read of the folder on display
    std::thread                  m_reader;
    std::mutex                   m_readLock;
    std::condition_variable      m_readWake;
    std::optional<CardRead>      m_readRequest;   // the folder to read next, set on the window's thread
    std::optional<CardRead>      m_readDone;   // the worker's last read, taken on the window's thread
    HWND                         m_readHwnd        = nullptr;
    UINT                         m_readMsg         = 0;
    bool                         m_isStopping      = false;
};
