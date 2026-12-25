#include "Pch.h"

#include "DxuiDragDropTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDragDropTarget
//
////////////////////////////////////////////////////////////////////////////////

DxuiDragDropTarget::DxuiDragDropTarget()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiDragDropTarget
//
////////////////////////////////////////////////////////////////////////////////

DxuiDragDropTarget::~DxuiDragDropTarget()
{
    Shutdown();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::Initialize (HWND hwnd, HitTestFn hitTest)
{
    HRESULT  hr = S_OK;



    CBRAEx (hwnd, E_INVALIDARG);

    m_hwnd      = hwnd;
    m_hitTest   = std::move (hitTest);
    m_hitTester = nullptr;
    m_drop      = {};

    hr = RegisterDragDrop (hwnd, this);
    if (SUCCEEDED (hr))
    {
        m_registeredHwnds.push_back (hwnd);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::Initialize (HWND hwnd, DxuiHitTester * pHitTester, DropFn drop, FilterFn filter)
{
    HRESULT  hr = S_OK;



    CBRAEx (hwnd,       E_INVALIDARG);
    CBRAEx (pHitTester, E_INVALIDARG);

    m_hwnd      = hwnd;
    m_hitTester = pHitTester;
    m_drop      = std::move (drop);
    m_filter    = std::move (filter);
    m_hitTest   = {};

    hr = RegisterDragDrop (hwnd, this);
    if (SUCCEEDED (hr))
    {
        m_registeredHwnds.push_back (hwnd);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachAdditionalWindow
//
//  Registers the same IDropTarget instance with a second HWND so that
//  drag-overs on a child window (e.g. the CassoRenderSurface child that
//  occludes the parent's client area) get routed through the same
//  hit-test + dispatch path. Without this, OLE shows the not-allowed
//  cursor over the child because the child has no IDropTarget of its
//  own.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::AttachAdditionalWindow (HWND hwnd)
{
    HRESULT  hr = S_OK;



    CBRAEx (hwnd, E_INVALIDARG);

    hr = RegisterDragDrop (hwnd, this);
    if (SUCCEEDED (hr))
    {
        m_registeredHwnds.push_back (hwnd);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RevokeAllRegistrations
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDragDropTarget::RevokeAllRegistrations()
{
    size_t   i  = 0;
    HRESULT  hr = S_OK;



    for (auto & registeredHwnd : m_registeredHwnds)
    {
        if (registeredHwnd != nullptr)
        {
            hr = RevokeDragDrop (registeredHwnd);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }

    m_registeredHwnds.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Shutdown
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDragDropTarget::Shutdown()
{
    RevokeAllRegistrations();

    m_hwnd                  = nullptr;
    m_hitTest               = {};
    m_hitTester             = nullptr;
    m_drop                  = {};
    m_filter                = {};
    m_tagFilter             = {};
    m_lastHitTag            = -1;
    m_fDragActive           = false;
    m_fDragHasSupportedFile = false;
    m_dragPath.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IUnknown
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP DxuiDragDropTarget::QueryInterface (REFIID riid, void ** ppv)
{
    HRESULT  hr           = S_OK;
    bool     isSupported  = false;



    CBREx (ppv != nullptr, E_POINTER);

    isSupported = (riid == IID_IUnknown || riid == IID_IDropTarget);
    *ppv        = isSupported ? static_cast<IDropTarget *> (this) : nullptr;

    CBREx (isSupported, E_NOINTERFACE);

    AddRef();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  STDMETHODIMP_
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP_(ULONG) DxuiDragDropTarget::AddRef()
{
    return m_refCount.fetch_add (1, std::memory_order_acq_rel) + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  STDMETHODIMP_
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP_(ULONG) DxuiDragDropTarget::Release()
{
    ULONG  result = m_refCount.fetch_sub (1, std::memory_order_acq_rel) - 1;



    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractFirstHDropPath
//
//  Pulls the first file path out of a CF_HDROP data object. outPath is
//  cleared up front and only assigned on success, so a caller that ignores
//  the HRESULT still sees an empty string on every failure path.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::ExtractFirstHDropPath (IDataObject * pData, std::wstring & outPath)
{
    HRESULT       hr         = S_OK;
    FORMATETC     fmt        = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM     medium     = { };
    HDROP         hDrop      = nullptr;
    UINT          cFiles     = 0;
    UINT          cch        = 0;
    bool          fLocked    = false;
    bool          fGotMedium = false;
    std::wstring  path;



    outPath.clear();

    // A null data object from OLE is a caller bug, not a drag without files.
    CBRAEx (pData != nullptr, E_INVALIDARG);

    // Not a CF_HDROP drag (text, a URL, anything else) -- an expected miss,
    // so this does not assert.
    hr = pData->GetData (&fmt, &medium);
    CHR (hr);

    fGotMedium = true;

    // GlobalLock documents GetLastError, so CWRA keeps the real code rather
    // than flattening it.
    hDrop = static_cast<HDROP> (GlobalLock (medium.hGlobal));
    CWRA (hDrop);

    fLocked = true;

    cFiles = DragQueryFileW (hDrop, 0xFFFFFFFF, nullptr, 0);
    CBR (cFiles != 0);

    // Sized from the query, as a path past MAX_PATH does not fit a fixed buffer.
    cch = DragQueryFileW (hDrop, 0, nullptr, 0);
    CBR (cch != 0);

    path.resize (cch);
    DragQueryFileW (hDrop, 0, path.data(), cch + 1);

    outPath = std::move (path);

Error:
    if (fLocked)
    {
        GlobalUnlock (medium.hGlobal);
    }

    if (fGotMedium)
    {
        ReleaseStgMedium (&medium);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtractHDropPaths
//
//  Every file path in a CF_HDROP data object.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::ExtractHDropPaths (IDataObject * pData, std::vector<std::wstring> & outPaths)
{
    HRESULT    hr         = S_OK;
    FORMATETC  fmt        = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM  medium     = { };
    HDROP      hDrop      = nullptr;
    UINT       cFiles     = 0;
    bool       fLocked    = false;
    bool       fGotMedium = false;



    outPaths.clear();

    CBRAEx (pData != nullptr, E_INVALIDARG);

    hr = pData->GetData (&fmt, &medium);
    CHR (hr);

    fGotMedium = true;

    hDrop = static_cast<HDROP> (GlobalLock (medium.hGlobal));
    CWRA (hDrop);

    fLocked = true;

    cFiles = DragQueryFileW (hDrop, 0xFFFFFFFF, nullptr, 0);

    for (UINT i = 0; i < cFiles; i++)
    {
        UINT          cch  = DragQueryFileW (hDrop, i, nullptr, 0);
        std::wstring  path (cch, L'\0');

        if (cch == 0)
        {
            continue;
        }

        DragQueryFileW (hDrop, i, path.data(), cch + 1);
        outPaths.push_back (std::move (path));
    }

Error:
    if (fLocked)
    {
        GlobalUnlock (medium.hGlobal);
    }

    if (fGotMedium)
    {
        ReleaseStgMedium (&medium);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragEnter
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP DxuiDragDropTarget::DragEnter (
    IDataObject * pData,
    DWORD         grfKeyState,
    POINTL        pt,
    DWORD       * pdwEffect)
{
    std::wstring  path;
    HRESULT       hrExtract = S_OK;
    HRESULT       hr        = S_OK;
    POINT         screen    = { pt.x, pt.y };



    m_dragKeys              = grfKeyState;
    m_fDragActive           = true;
    m_fDragHasSupportedFile = false;
    m_dragPath.clear();

    //  A host that judges the drag itself keeps the data object for DragOver,
    //  which OLE does not pass again.
    if (m_over)
    {
        if (m_data != nullptr)
        {
            m_data->Release();
        }

        m_data = pData;

        if (m_data != nullptr)
        {
            m_data->AddRef();
        }

        m_fDragHasSupportedFile = m_data != nullptr;

        hr = DragOver (grfKeyState, pt, pdwEffect);

        if (m_helper == nullptr && m_hwnd != nullptr)
        {
            HRESULT  hrHelper = CoCreateInstance (CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&m_helper));

            IGNORE_RETURN_VALUE (hrHelper, S_OK);
        }

        if (m_helper != nullptr && m_hwnd != nullptr && pData != nullptr && pdwEffect != nullptr)
        {
            m_helper->DragEnter (m_hwnd, pData, &screen, *pdwEffect);
        }

        return hr;
    }

    // A drag carrying something other than files is routine, so a failed
    // extract is not propagated -- it just means there is nothing to accept.
    hrExtract = ExtractFirstHDropPath (pData, path);
    if (SUCCEEDED (hrExtract) && (!m_filter || m_filter (path)))
    {
        m_fDragHasSupportedFile = true;
        m_dragPath              = path;
    }

    hr = DragOver (grfKeyState, pt, pdwEffect);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragOver
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP DxuiDragDropTarget::DragOver (
    DWORD     grfKeyState,
    POINTL    pt,
    DWORD   * pdwEffect)
{
    HRESULT  hr  = S_OK;
    int      tag = -1;



    m_dragKeys = grfKeyState;

    CBREx (pdwEffect != nullptr, E_POINTER);

    //  On the way in, the effect is what the source allows.
    m_allowed    = *pdwEffect;
    tag          = PickAtScreen (pt);
    m_lastHitTag = tag;
    *pdwEffect   = IsAcceptedAt (tag) ? DROPEFFECT_COPY : DROPEFFECT_NONE;

    if (m_over && m_data != nullptr)
    {
        *pdwEffect = (tag >= 0) ? m_over (m_data, tag, POINT { pt.x, pt.y }) : DROPEFFECT_NONE;

        if (tag < 0 && m_leave)
        {
            m_leave();
        }

        if (m_helper != nullptr)
        {
            POINT  screen = { pt.x, pt.y };

            m_helper->DragOver (&screen, *pdwEffect);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDropDescription
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDragDropTarget::SetDropDescription (IDataObject * data, DROPIMAGETYPE type, const wchar_t * message, const wchar_t * insert)
{
    HRESULT              hr          = S_OK;
    FORMATETC            format      = { (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_DROPDESCRIPTION), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM            medium      = {};
    DROPDESCRIPTION    * description = nullptr;
    HGLOBAL              global      = nullptr;



    CBRAEx (data != nullptr, E_INVALIDARG);

    global = GlobalAlloc (GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof (DROPDESCRIPTION));
    CWR (global);

    description = (DROPDESCRIPTION *) GlobalLock (global);
    CWR (description);

    description->type = type;
    wcsncpy_s (description->szMessage, (message != nullptr) ? message : L"", _TRUNCATE);
    wcsncpy_s (description->szInsert,  (insert  != nullptr) ? insert  : L"", _TRUNCATE);
    GlobalUnlock (global);

    medium.tymed   = TYMED_HGLOBAL;
    medium.hGlobal = global;

    //  The object owns the memory once it takes it.
    hr = data->SetData (&format, &medium, TRUE);
    CHR (hr);

    global = nullptr;

Error:
    if (global != nullptr)
    {
        GlobalFree (global);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragLeave
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP DxuiDragDropTarget::DragLeave()
{
    if (m_helper != nullptr)
    {
        m_helper->DragLeave();
        m_helper.Reset();
    }

    if (m_data != nullptr)
    {
        m_data->Release();
        m_data = nullptr;
    }

    m_fDragActive           = false;
    m_fDragHasSupportedFile = false;
    m_dragPath.clear();
    m_lastHitTag            = -1;
    m_dragKeys              = 0;

    if (m_leave)
    {
        m_leave();
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Drop
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP DxuiDragDropTarget::Drop (
    IDataObject * pData,
    DWORD         grfKeyState,
    POINTL        pt,
    DWORD       * pdwEffect)
{
    int    tag    = PickAtScreen (pt);
    DWORD  effect = DROPEFFECT_NONE;



    //  The drop's key state has the button already up. The last drag-over's
    //  stands, as a forwarded shell target reads a drop with no button down
    //  as a right-button drag and asks what to do with a menu.
    UNREFERENCED_PARAMETER (grfKeyState);



    if (m_over && pData != nullptr)
    {
        effect = (tag >= 0) ? m_over (pData, tag, POINT { pt.x, pt.y }) : DROPEFFECT_NONE;

        if (pdwEffect != nullptr)
        {
            *pdwEffect = effect;
        }

        //  The drag image comes down before the drop runs, which may ask
        //  something in a window of its own.
        if (m_helper != nullptr)
        {
            POINT  screen = { pt.x, pt.y };

            m_helper->Drop (pData, &screen, effect);
            m_helper.Reset();
        }

        if (effect != DROPEFFECT_NONE && m_dataDrop)
        {
            m_hasDropResult = false;
            m_dataDrop (pData, tag, POINT { pt.x, pt.y });
            m_fSuppressNextClick = true;

            if (m_hasDropResult && pdwEffect != nullptr)
            {
                *pdwEffect = m_dropResult;
            }
        }

        return DragLeave();
    }

    if (pdwEffect != nullptr)
    {
        *pdwEffect = IsAcceptedAt (tag) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    }

    if (IsAcceptedAt (tag) && m_drop)
    {
        m_drop (tag, m_dragPath);
        m_fSuppressNextClick = true;   // swallow the post-drop WM_LBUTTONUP
    }

    m_fDragActive           = false;
    m_fDragHasSupportedFile = false;
    m_dragPath.clear();
    m_lastHitTag            = -1;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickAtClient
//
////////////////////////////////////////////////////////////////////////////////

int DxuiDragDropTarget::PickAtClient (const DxuiHitTester & hitTester, int xClient, int yClient)
{
    const DxuiHitRect * hit = hitTester.Pick (xClient, yClient);



    // -1 means "no drop target here". Only Custom-slot rects carry a
    // drop-target tag; chrome rects (caption, buttons) are not drop targets.
    return (hit != nullptr && hit->slot == DxuiHitSlot::Custom) ? hit->tag : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PickAtScreen
//
//  Resolves a screen point to a drop-target tag, or -1 for "not a target".
//
//  TWO target models are supported and the hit-tester WINS when both are
//  installed, because it answers a strictly better question: which REGION was
//  hit -- which drive widget -- while the legacy callback only reports whether
//  the window as a whole accepts the drop, and so can only ever return tag 0.
//
//  OLE delivers screen coordinates, so the hit-tester path converts to client
//  space first; the legacy callback takes screen coordinates directly, which
//  is why only one of the two arms converts.
//
//  A failed conversion falls through to -1 rather than hit-testing garbage
//  coordinates, so a drop over a window being torn down is simply refused.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiDragDropTarget::PickAtScreen (POINTL pt) const
{
    POINT  client = { pt.x, pt.y };
    int    tag    = -1;



    // Two target models, and the hit-tester wins when both are installed: it
    // reports WHICH region was hit, while the legacy callback only reports
    // whether the window as a whole accepts the drop (tag 0).
    if (m_hitTester != nullptr && m_hwnd != nullptr)
    {
        if (ScreenToClient (m_hwnd, &client))
        {
            tag = PickAtClient (*m_hitTester, client.x, client.y);
        }
    }
    else if (m_hitTest)
    {
        tag = m_hitTest (pt.x, pt.y) ? 0 : -1;
    }

    return tag;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAcceptedAt
//
//  Whether a drop on the widget with `tag` would be taken: the drag has a
//  file the filter took, the pointer is over a widget, and the widget takes
//  that file.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDragDropTarget::IsAcceptedAt (int tag) const
{
    if (!m_fDragHasSupportedFile || tag < 0)
    {
        return false;
    }

    return !m_tagFilter || m_tagFilter (tag, m_dragPath);
}
