#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSourceClientTests
//
//  Verifies the IDxuiHostClient dispatch wiring on DxuiHwndSource.
//  Uses adopt-mode hosts (which carry a null HWND) plus direct
//  WndProc invocation; the tests only exercise paths where the
//  client claims the message (returns DxuiMessageResult::Handled,
//  or a non-default LRESULT for rich-return hooks) so the host
//  returns without ever reaching DefWindowProc against the null
//  HWND.
//
////////////////////////////////////////////////////////////////////////////////







TEST_CLASS (DxuiHwndSourceClientTests)
{
public:

    DxuiHwndSource::CreateParams  MakeAdoptParams()
    {
        DxuiHwndSource::CreateParams  cp;

        cp.title           = L"ClientDispatchTest";
        cp.backdrop        = DxuiHwndSourceBackdrop::None;
        return cp;
    }



    //
    //  Recording client — every dispatched method bumps a counter
    //  and (for the calls that carry payload) stashes the most
    //  recent argument values so the test can assert them.
    //
    class RecordingClient : public IDxuiHostClient
    {
    public:
        DxuiMessageResult  claim                = DxuiMessageResult::Handled;
        LRESULT            onCreateReturn       = 0;
        LRESULT            onNcHitTestReturn    = HTCAPTION;
        LRESULT            onCtlColorReturn     = 0;
        LRESULT            onDrawItemReturn     = TRUE;

        int      onCreateCount         = 0;
        int      onNcHitTestCount      = 0;
        int      onCtlColorCount       = 0;
        HDC      lastCtlColorHdc       = nullptr;
        HWND     lastCtlColorHwnd      = nullptr;

        int      onDrawItemCount       = 0;
        WPARAM   lastDrawItemWParam    = 0;
        LPARAM   lastDrawItemLParam    = 0;

        int      onCharCount           = 0;
        WPARAM   lastCharCh            = 0;

        int      onCommandCount        = 0;
        WORD     lastCommandId         = 0;
        WORD     lastNotifyCode        = 0;

        int      onKeyDownCount        = 0;
        WPARAM   lastKeyDownVk         = 0;

        int      onKeyUpCount          = 0;
        int      onMouseMoveCount      = 0;
        int      onMouseLeaveCount     = 0;
        int      onLButtonDownCount    = 0;
        int      onLButtonUpCount      = 0;
        int      onMoveCount           = 0;
        int      onSizeCount           = 0;
        UINT     lastSizeWidth         = 0;
        UINT     lastSizeHeight        = 0;

        int      onModalLoopTickCount  = 0;
        int      onTimerCount          = 0;
        UINT_PTR lastTimerId           = 0;

        int      onNotifyCount         = 0;
        int      onInitMenuPopupCount  = 0;
        int      onPaintCount          = 0;
        int      onCloseCount          = 0;
        int      onEndSessionCount     = 0;
        bool     isLastSessionEnding   = false;
        int      onSetFocusCount       = 0;
        int      onKillFocusCount      = 0;
        int      onDestroyCount        = 0;
        int      onNcMouseMoveCount    = 0;
        int      onNcMouseLeaveCount   = 0;
        int      onNcLButtonDownCount  = 0;
        int      onNcLButtonUpCount    = 0;
        LRESULT  lastNcHitTest         = HTNOWHERE;

        std::wstring  sessionBlockReason;

        LRESULT            OnCreate         (HWND, UINT, WPARAM, LPARAM)        override { ++onCreateCount;                                                            return onCreateReturn;    }
        LRESULT            OnNcHitTest      (HWND, UINT, WPARAM, LPARAM)        override { ++onNcHitTestCount;                                                         return onNcHitTestReturn; }
        LRESULT            OnCtlColorStatic (HDC hdc, HWND hCtl)                override { ++onCtlColorCount; lastCtlColorHdc = hdc; lastCtlColorHwnd = hCtl;          return onCtlColorReturn;  }
        LRESULT            OnDrawItem       (HWND, UINT, WPARAM wp, LPARAM lp)  override { ++onDrawItemCount; lastDrawItemWParam = wp; lastDrawItemLParam = lp;        return onDrawItemReturn;  }

        DxuiMessageResult  OnChar           (WPARAM ch, LPARAM)                 override { ++onCharCount;          lastCharCh = ch;                                    return claim; }
        DxuiMessageResult  OnCommandEx      (WORD id, WORD notify, HWND)        override { ++onCommandCount;       lastCommandId = id; lastNotifyCode = notify;        return claim; }
        DxuiMessageResult  OnKeyDown        (WPARAM vk, LPARAM)                 override { ++onKeyDownCount;       lastKeyDownVk = vk;                                 return claim; }
        DxuiMessageResult  OnKeyUp          (WPARAM, LPARAM)                    override { ++onKeyUpCount;         return claim; }
        DxuiMessageResult  OnMouseMove      (WPARAM, LPARAM)                    override { ++onMouseMoveCount;     return claim; }
        DxuiMessageResult  OnMouseLeave     ()                                  override { ++onMouseLeaveCount;    return claim; }
        DxuiMessageResult  OnLButtonDown    (WPARAM, LPARAM)                    override { ++onLButtonDownCount;   return claim; }
        DxuiMessageResult  OnLButtonUp      (WPARAM, LPARAM)                    override { ++onLButtonUpCount;     return claim; }
        DxuiMessageResult  OnMove           (int, int)                          override { ++onMoveCount;          return claim; }
        DxuiMessageResult  OnSize           (UINT w, UINT h)                    override { ++onSizeCount; lastSizeWidth = w; lastSizeHeight = h;                       return claim; }
        DxuiMessageResult  OnTimer          (UINT_PTR id)                       override { ++onTimerCount; lastTimerId = id;                                           return claim; }
        DxuiMessageResult  OnNotify         (WPARAM, LPARAM)                    override { ++onNotifyCount;        return claim; }
        DxuiMessageResult  OnInitMenuPopup  (HMENU, UINT, bool)                 override { ++onInitMenuPopupCount; return claim; }
        DxuiMessageResult  OnPaint          ()                                  override { ++onPaintCount;         return claim; }
        DxuiMessageResult  OnClose          ()                                  override { ++onCloseCount;         return claim; }
        std::wstring       GetSessionBlockReason() const                        override { return sessionBlockReason; }
        DxuiMessageResult  OnEndSession     (bool ending)                       override { ++onEndSessionCount; isLastSessionEnding = ending;                          return claim; }
        DxuiMessageResult  OnSetFocus       ()                                  override { ++onSetFocusCount;      return claim; }
        DxuiMessageResult  OnKillFocus      ()                                  override { ++onKillFocusCount;     return claim; }
        void               OnModalLoopTick  ()                                  override { ++onModalLoopTickCount; }
        void               OnDestroy        ()                                  override { ++onDestroyCount; }
        DxuiMessageResult  OnNcMouseMove    (LRESULT ht, int, int)              override { ++onNcMouseMoveCount; lastNcHitTest = ht;                                   return claim; }
        DxuiMessageResult  OnNcMouseLeave()                                     override { ++onNcMouseLeaveCount; return claim; }
        DxuiMessageResult  OnNcLButtonDown  (LRESULT ht, int, int)              override { ++onNcLButtonDownCount; lastNcHitTest = ht;                                 return claim; }
        DxuiMessageResult  OnNcLButtonUp    (LRESULT ht, int, int)              override { ++onNcLButtonUpCount; lastNcHitTest = ht;                                   return claim; }
    };



    //
    //  Build a synthetic host (no HWND, no device) suitable for
    //  driving WndProc against client-claimed messages. Synthetic
    //  hosts skip CreateDeviceAndSwapChain entirely, so they're
    //  the cheapest seam for dispatch testing.
    //
    std::unique_ptr<DxuiHwndSource>  BuildSyntheticHost()
    {
        RECT                            bounds = { 0, 0, 800, 600 };
        std::unique_ptr<DxuiPanel>      root   = std::make_unique<DxuiPanel>();

        return std::make_unique<DxuiHwndSource> (bounds, 6.0f, std::move (root));
    }



    //
    //  Spy panel that counts how many times the host drives its
    //  Layout. Used to prove the paint-pump-ownership gate: the host
    //  must NOT lay out the root while the consumer owns chrome
    //  layout (adopt / createSwapChain=false).
    //
    class LayoutSpyPanel : public DxuiPanel
    {
    public:
        int  layoutCount = 0;

        void Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override
        {
            layoutCount++;
            DxuiPanel::Layout (boundsDip, scaler);
        }
    };

    TEST_METHOD_INITIALIZE (Setup)
    {
        DxuiResetUiThreadIdForTest();
    }



    //
    //  With no client installed, the host's WndProc still routes
    //  messages without crashing — the per-message client checks
    //  are all null-guarded. (Smoke test: WM_TIMER falls through
    //  to DefWindowProc with a null HWND, which is benign.)
    //
    TEST_METHOD (NoClient_WndProc_DoesNotCrash)
    {
        std::unique_ptr<DxuiHwndSource>  host = BuildSyntheticHost();

        (void) host->WndProc (WM_TIMER, 0, 0);
    }



    //
    //  A window dragged, or a dialog opened and closed, over another modal
    //  dialog doesn't stop the frames behind the dialog.
    //
    TEST_METHOD (ModalKeepAlive_RunsUntilTheOutermostEnd)
    {
        std::unique_ptr<DxuiHwndSource>  host = BuildSyntheticHost();
        RecordingClient                  client;



        host->SetClient (&client);

        host->BeginModalKeepAlive();
        Assert::AreEqual (1, client.onModalLoopTickCount, L"one frame at once");

        host->BeginModalKeepAlive();
        host->EndModalKeepAlive();
        Assert::IsTrue (host->IsModalKeepAliveArmed(), L"after a nested dialog");

        host->ArmMoveKeepAlive();
        host->DisarmMoveKeepAlive();
        Assert::IsTrue (host->IsModalKeepAliveArmed(), L"after a move");

        host->EndModalKeepAlive();
        Assert::IsFalse (host->IsModalKeepAliveArmed(), L"after the dialog");
    }



    //
    //  Installed client receives WM_COMMAND with the right id and
    //  notification code. A claiming client (returns Handled)
    //  makes the host short-circuit DefWindowProc and return 0.
    //
    TEST_METHOD (Client_WmCommand_DispatchesAndClaims)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);

        result = host->WndProc (WM_COMMAND, MAKEWPARAM (0x1234, 0x5678), 0);

        Assert::AreEqual (1, client.onCommandCount);
        Assert::AreEqual ((int) 0x1234, (int) client.lastCommandId);
        Assert::AreEqual ((int) 0x5678, (int) client.lastNotifyCode);
        Assert::AreEqual ((LRESULT) 0, result);
    }



    //
    //  Focus leaving the window closes a pinned info tip, whatever the
    //  client does with WM_KILLFOCUS; the window's message, not the
    //  widget's OnFocusChanged, is what a change of window delivers.
    //
    TEST_METHOD (KillFocus_ClosesAPinnedInfoTip)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        DxuiInfoTip                      tip;
        DxuiMouseEvent                   press;

        tip.SetText    (L"Some tools read only 8-bit WAV files.");
        tip.SetRect    (RECT { 100, 10, 120, 30 });
        tip.SetVisible (true);

        press.kind        = DxuiMouseEventKind::Down;
        press.positionDip = { 110, 20 };
        tip.OnMouse (press);
        Assert::IsTrue (tip.GetTooltip().IsVisible(), L"the click pins it");

        host->SetClient (&client);
        (void) host->WndProc (WM_KILLFOCUS, 0, 0);

        Assert::IsFalse  (tip.GetTooltip().IsVisible());
        Assert::AreEqual (1, client.onKillFocusCount, L"the client has the message as well");
    }



    //
    //  WM_KEYDOWN dispatches through OnKeyDown. WM_SYSKEYDOWN is
    //  bundled into the same branch so menu-mnemonic Alt+letter
    //  presses reach the client identically.
    //
    TEST_METHOD (Client_WmKeyDown_DispatchesForBothKeyAndSysKey)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;

        host->SetClient (&client);

        (void) host->WndProc (WM_KEYDOWN,    VK_F10, 0);
        (void) host->WndProc (WM_SYSKEYDOWN, VK_F4,  0);

        Assert::AreEqual (2, client.onKeyDownCount);
        Assert::AreEqual ((WPARAM) VK_F4, client.lastKeyDownVk);
    }



    //
    //  WM_SIZE dispatches the unpacked client width/height to
    //  OnSize (in addition to the host's own panel-tree relayout).
    //
    TEST_METHOD (Client_WmSize_DispatchesUnpackedDimensions)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;

        host->SetClient (&client);

        (void) host->WndProc (WM_SIZE, 0, MAKELPARAM (640, 480));

        Assert::AreEqual (1,        client.onSizeCount);
        Assert::AreEqual ((UINT) 640, client.lastSizeWidth);
        Assert::AreEqual ((UINT) 480, client.lastSizeHeight);
    }



    //
    //  Paint-pump-ownership gate: the host drives the root panel's
    //  layout on resize ONLY when it owns its paint pump. In adopt
    //  mode / createSwapChain=false the consumer owns chrome layout,
    //  so the host must not run a second competing pass (which used
    //  to collapse menu-bar item spacing on resize by laying the
    //  adopted chrome out against the host's scaler).
    //
    TEST_METHOD (HostRelayout_OnlyWhenOwningPaintPump)
    {
        RECT                               bounds   = { 0, 0, 800, 600 };
        std::unique_ptr<LayoutSpyPanel>    spyOwned = std::make_unique<LayoutSpyPanel>();
        LayoutSpyPanel                   * spy      = spyOwned.get();
        RECT                               clientPx = {};
        DxuiHwndSource                  host (bounds, 6.0f, std::move (spyOwned));
        clientPx = { 0, 0, 800, 600 };

        // Dormant pump (the production Casso case): host must NOT lay
        // out the root -- the consumer owns it.
        host.SetOwnsPaintPumpForTest (false);
        host.RelayoutRootForTest (clientPx);
        Assert::AreEqual (0, spy->layoutCount);

        // Live pump (full-ownership host): host drives root layout.
        host.SetOwnsPaintPumpForTest (true);
        host.RelayoutRootForTest (clientPx);
        Assert::AreEqual (1, spy->layoutCount);
    }



    //
    //  WM_DESTROY fires OnDestroy (notification only — no claim
    //  semantics, so the message still falls through to whatever
    //  the OS does next).
    //
    TEST_METHOD (Client_WmDestroy_NotifiesClient)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;

        host->SetClient (&client);

        (void) host->WndProc (WM_DESTROY, 0, 0);

        Assert::AreEqual (1, client.onDestroyCount);
    }



    //
    //  WM_SETFOCUS and WM_KILLFOCUS each dispatch to their own client
    //  hook, so a client can bracket the span it holds keyboard focus.
    //
    TEST_METHOD (Client_WmSetFocusAndKillFocus_DispatchSeparately)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;

        host->SetClient (&client);

        (void) host->WndProc (WM_SETFOCUS, 0, 0);

        Assert::AreEqual (1, client.onSetFocusCount);
        Assert::AreEqual (0, client.onKillFocusCount);

        (void) host->WndProc (WM_KILLFOCUS, 0, 0);

        Assert::AreEqual (1, client.onSetFocusCount);
        Assert::AreEqual (1, client.onKillFocusCount);
    }



    //
    //  WM_CLOSE dispatches through OnClose; when the client
    //  claims (returns Handled), the host short-circuits so the
    //  default "DestroyWindow on close" behavior does not run.
    //
    TEST_METHOD (Client_WmClose_ClientCanSuppressDefault)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);
        client.claim = DxuiMessageResult::Handled;

        result = host->WndProc (WM_CLOSE, 0, 0);

        Assert::AreEqual (1, client.onCloseCount);
        Assert::AreEqual ((LRESULT) 0, result);
    }



    //
    //  With a reason, WM_QUERYENDSESSION returns FALSE and the reason is
    //  passed to Windows. A canceled sign-out removes it.
    //
    TEST_METHOD (Client_SessionBlockReason_BlocksTheSignOutUntilItIsCanceled)
    {
        std::unique_ptr<DxuiHwndSource>  host     = BuildSyntheticHost();
        RecordingClient                  client;
        std::vector<std::wstring>        reasons;
        int                              defaults = 0;



        client.sessionBlockReason = L"There are unsaved changes.";
        host->SetClient (&client);
        host->SetSessionBlockForTest ([&reasons] (LPCWSTR reason) { reasons.push_back (reason != nullptr ? reason : L"(removed)"); });
        host->SetDefaultProcForTest  ([&defaults] (HWND, UINT, WPARAM, LPARAM) -> LRESULT { defaults++; return TRUE; });

        Assert::AreEqual ((LRESULT) FALSE, host->WndProc (WM_QUERYENDSESSION, 0, ENDSESSION_LOGOFF));
        Assert::AreEqual (0, defaults, L"DefWindowProc's TRUE would let the sign-out go on");
        Assert::AreEqual ((size_t) 1, reasons.size());
        Assert::AreEqual (client.sessionBlockReason, reasons[0]);

        (void) host->WndProc (WM_ENDSESSION, FALSE, ENDSESSION_LOGOFF);

        Assert::AreEqual ((size_t) 2, reasons.size());
        Assert::AreEqual (std::wstring (L"(removed)"), reasons[1]);
        Assert::AreEqual (1, client.onEndSessionCount);
        Assert::IsFalse  (client.isLastSessionEnding);
    }



    //
    //  With no reason, WM_QUERYENDSESSION returns the default proc's TRUE,
    //  and a reason from an earlier query is removed first.
    //
    TEST_METHOD (Client_NoSessionBlockReason_LetsTheSignOutGoOn)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        int                              created = 0;
        int                              removed = 0;



        host->SetClient (&client);
        host->SetSessionBlockForTest ([&created, &removed] (LPCWSTR reason) { (reason != nullptr ? created : removed)++; });
        host->SetDefaultProcForTest  ([] (HWND, UINT, WPARAM, LPARAM) -> LRESULT { return TRUE; });

        Assert::AreEqual ((LRESULT) TRUE, host->WndProc (WM_QUERYENDSESSION, 0, 0));
        Assert::AreEqual (0, created);
        Assert::AreEqual (0, removed, L"there was no reason to remove");

        client.sessionBlockReason = L"There are unsaved changes.";
        Assert::AreEqual ((LRESULT) FALSE, host->WndProc (WM_QUERYENDSESSION, 0, 0));

        client.sessionBlockReason.clear();
        Assert::AreEqual ((LRESULT) TRUE, host->WndProc (WM_QUERYENDSESSION, 0, 0));
        Assert::AreEqual (1, created);
        Assert::AreEqual (1, removed);
    }



    //
    //  WM_NCLBUTTONUP dispatches the original hit-test code so a
    //  client can act on system-button releases (Min/Max/Close)
    //  without re-deriving the hit-test from the click position.
    //
    TEST_METHOD (Client_WmNcLButtonUp_ForwardsHitTestCode)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);

        result = host->WndProc (WM_NCLBUTTONUP, (WPARAM) HTCLOSE, MAKELPARAM (100, 50));

        Assert::AreEqual (1,                    client.onNcLButtonUpCount);
        Assert::AreEqual ((LRESULT) HTCLOSE,    client.lastNcHitTest);
        Assert::AreEqual ((LRESULT) 0,          result);
    }



    TEST_METHOD (Client_WmNcLButtonUp_SystemButtonsDispatchClientOnceWithoutDefaultProc)
    {
        std::unique_ptr<DxuiHwndSource>  host             = BuildSyntheticHost();
        RecordingClient                  client;
        int                              defaultProcCount = 0;
        LRESULT                          result           = 0;
        WPARAM                           hitTests[]       = { HTMINBUTTON, HTMAXBUTTON, HTCLOSE };



        host->SetClient (&client);
        host->SetDefaultProcForTest ([&defaultProcCount] (HWND, UINT, WPARAM, LPARAM) -> LRESULT
        {
            ++defaultProcCount;
            return 0;
        });

        for (WPARAM hitTest : hitTests)
        {
            result = host->WndProc (WM_NCLBUTTONUP, hitTest, MAKELPARAM (100, 50));

            Assert::AreEqual ((LRESULT) 0, result);
        }

        Assert::AreEqual (3, client.onNcLButtonUpCount);
        Assert::AreEqual (0, defaultProcCount);
    }



    TEST_METHOD (Client_WmNcLButtonUp_UnhandledCaptionFallsThroughToDefaultProc)
    {
        std::unique_ptr<DxuiHwndSource>  host             = BuildSyntheticHost();
        RecordingClient                  client;
        int                              defaultProcCount = 0;
        LRESULT                          result           = 0;



        host->SetClient (&client);
        host->SetDefaultProcForTest ([&defaultProcCount] (HWND, UINT, WPARAM, LPARAM) -> LRESULT
        {
            ++defaultProcCount;
            return 0;
        });
        client.claim = DxuiMessageResult::NotHandled;

        result = host->WndProc (WM_NCLBUTTONUP, (WPARAM) HTCAPTION, MAKELPARAM (100, 50));

        Assert::AreEqual (1,           client.onNcLButtonUpCount);
        Assert::AreEqual (1,           defaultProcCount);
        Assert::AreEqual ((LRESULT) 0, result);
    }



    TEST_METHOD (Client_WmNcMouseMessages_DispatchToClientHooks)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;



        host->SetClient (&client);

        (void) host->WndProc (WM_NCMOUSEMOVE,   (WPARAM) HTMAXBUTTON, MAKELPARAM (100, 50));
        (void) host->WndProc (WM_NCLBUTTONDOWN, (WPARAM) HTCLOSE,     MAKELPARAM (100, 50));
        (void) host->WndProc (WM_NCMOUSELEAVE,  0,                    0);

        Assert::AreEqual (1,                    client.onNcMouseMoveCount);
        Assert::AreEqual (1,                    client.onNcLButtonDownCount);
        Assert::AreEqual (1,                    client.onNcMouseLeaveCount);
        Assert::AreEqual ((LRESULT) HTCLOSE,    client.lastNcHitTest);
    }



    TEST_METHOD (Client_WmMouseMove_ArmsClientMouseLeaveTracking)
    {
        std::unique_ptr<DxuiHwndSource>  host       = BuildSyntheticHost();
        RecordingClient                  client;
        int                              trackCount = 0;
        DWORD                            lastFlags  = 0;



        host->SetClient (&client);
        host->SetTrackMouseEventForTest ([&trackCount, &lastFlags] (TRACKMOUSEEVENT * pEvent) -> BOOL
        {
            ++trackCount;
            lastFlags = pEvent->dwFlags;
            return TRUE;
        });

        (void) host->WndProc (WM_MOUSEMOVE, 0, MAKELPARAM (100, 50));

        Assert::AreEqual (1,             client.onMouseMoveCount);
        Assert::AreEqual (1,             trackCount);
        Assert::AreEqual ((DWORD) TME_LEAVE, lastFlags);
    }



    //
    //  Setting the client to nullptr after installing one
    //  detaches it cleanly; subsequent messages do not dispatch.
    //
    TEST_METHOD (Client_NullSetClient_DetachesPriorClient)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;

        host->SetClient (&client);
        (void) host->WndProc (WM_COMMAND, MAKEWPARAM (1, 0), 0);
        Assert::AreEqual (1, client.onCommandCount);

        host->SetClient (nullptr);
        (void) host->WndProc (WM_COMMAND, MAKEWPARAM (2, 0), 0);

        Assert::AreEqual (1, client.onCommandCount);
    }



    //
    //  WM_CREATE dispatches through OnCreate and the LRESULT the
    //  client returns is propagated verbatim from WndProc. A -1
    //  return aborts window creation; CreateWindowEx would return
    //  NULL in real use. The synthetic host just verifies the
    //  return-value passthrough.
    //
    TEST_METHOD (Client_WmCreate_PropagatesNegativeOneToAbort)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);
        client.onCreateReturn = (LRESULT) -1;

        result = host->WndProc (WM_CREATE, 0, 0);

        Assert::AreEqual (1,            client.onCreateCount);
        Assert::AreEqual ((LRESULT) -1, result);
    }



    //
    //  WM_NCHITTEST falls through to OnNcHitTest when the
    //  framework's classification yields HTCLIENT / HTNOWHERE.
    //  The synthetic host has no HWND so HandleNcHitTest returns
    //  HTNOWHERE, which trips the client fallback. The LRESULT
    //  the client returns is propagated verbatim.
    //
    TEST_METHOD (Client_WmNcHitTest_FallsThroughOnHostClientArea)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);
        client.onNcHitTestReturn = HTCAPTION;

        result = host->WndProc (WM_NCHITTEST, 0, MAKELPARAM (100, 10));

        Assert::AreEqual (1,                    client.onNcHitTestCount);
        Assert::AreEqual ((LRESULT) HTCAPTION,  result);
    }


    TEST_METHOD (Client_WmNcHitTest_DefaultClientKeepsClientArea)
    {
        class DefaultNcHitClient : public IDxuiHostClient
        {
        public:
            int  onMouseMoveCount = 0;

            DxuiMessageResult  OnMouseMove (WPARAM, LPARAM) override
            {
                ++onMouseMoveCount;
                return DxuiMessageResult::Handled;
            }
        };

        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        DefaultNcHitClient               client;
        LRESULT                          result  = 0;


        host->SetClient (&client);

        result = host->WndProc (WM_NCHITTEST, 0, MAKELPARAM (100, 50));
        if (result == HTCLIENT)
        {
            (void) host->WndProc (WM_MOUSEMOVE, 0, MAKELPARAM (100, 50));
        }

        Assert::AreEqual ((LRESULT) HTCLIENT, result);
        Assert::AreEqual (1,                  client.onMouseMoveCount);
    }



    //
    //  WM_CTLCOLORSTATIC forwards the HDC/HWND payload and
    //  propagates the LRESULT (an HBRUSH cast to LRESULT) when
    //  the client returns non-zero. A zero return means "use
    //  DefWindowProc's default brush" and the host falls through.
    //
    TEST_METHOD (Client_WmCtlColorStatic_ForwardsHdcAndHwnd)
    {
        std::unique_ptr<DxuiHwndSource>  host     = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result   = 0;
        HDC                              fakeHdc  = (HDC) 0x1234;
        HWND                             fakeHwnd = (HWND) 0x5678;

        host->SetClient (&client);
        client.onCtlColorReturn = (LRESULT) 0xABCD;

        result = host->WndProc (WM_CTLCOLORSTATIC, (WPARAM) fakeHdc, (LPARAM) fakeHwnd);

        Assert::AreEqual (1,                    client.onCtlColorCount);
        Assert::IsTrue   (client.lastCtlColorHdc  == fakeHdc);
        Assert::IsTrue   (client.lastCtlColorHwnd == fakeHwnd);
        Assert::AreEqual ((LRESULT) 0xABCD,     result);
    }



    //
    //  WM_DRAWITEM forwards the full WndProc payload so the
    //  client can reinterpret_cast lParam back to DRAWITEMSTRUCT
    //  on its end. The client's LRESULT (typically TRUE) is
    //  propagated verbatim.
    //
    TEST_METHOD (Client_WmDrawItem_ForwardsFullWndProcPayload)
    {
        std::unique_ptr<DxuiHwndSource>  host    = BuildSyntheticHost();
        RecordingClient                  client;
        LRESULT                          result  = 0;

        host->SetClient (&client);

        result = host->WndProc (WM_DRAWITEM, 42, (LPARAM) 0xDEADBEEF);

        Assert::AreEqual (1,                    client.onDrawItemCount);
        Assert::AreEqual ((WPARAM) 42,          client.lastDrawItemWParam);
        Assert::AreEqual ((LPARAM) 0xDEADBEEF,  client.lastDrawItemLParam);
        Assert::AreEqual ((LRESULT) TRUE,       result);
    }
};

