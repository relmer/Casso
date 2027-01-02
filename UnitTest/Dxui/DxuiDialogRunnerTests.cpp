#include "Pch.h"

#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogRunnerTests
//
//  The modal loop over a fake window. Each fake dialog opens another or ends
//  one as it is shown, before its loop waits for a message.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiDialogRunnerTestTypes
{
    class FakeDialogHost : public IDxuiDialogHost
    {
    public:
        void          EndDialog          (int)                  override {}
        void          Invalidate         ()                     override {}
        bool          OnDialogTabSwitch  (bool)                 override { return false; }
        void          OnDialogKeyHandled (IDxuiControl *)       override {}
        std::wstring  GetDialogTitle     () const               override { return {}; }
        void          CopyDialogText     (const std::wstring &) override {}
    };


    class FakeKeyHost : public IDxuiKeyRouterHost
    {
    public:
        HWND             GetKeyHwnd              () const               override { return nullptr; }
        bool             RouteFilteredKey        (WPARAM)               override { return false; }
        bool             RouteOverlayKey         (WPARAM)               override { return false; }
        bool             RouteOverlayChar        (wchar_t)              override { return false; }
        DxuiPopupMenu *  GetOpenContextMenu      ()                     override { return nullptr; }
        bool             ShowKeyboardContextMenu ()                     override { return false; }
        bool             RouteKeyToControls      (const DxuiKeyEvent &) override { return false; }
        bool             RunMappedCommand        (int)                  override { return false; }
        void             ShowFocusCue            ()                     override {}
        void             BeginKeyBatch           ()                     override {}
        void             EndKeyBatch             ()                     override {}
    };


    class FakeDialog : public IDxuiDialogRunnerHost
    {
    public:
        FakeDialog()
        {
            constexpr LONG_PTR            kFakeHwnd = 0x12345678;
            DxuiHwndSource::CreateParams  params;
            HRESULT                       hr        = DxuiHwndSource::CreateInAdoptMode (reinterpret_cast<HWND> (kFakeHwnd), params, source);

            Assert::AreEqual (S_OK, hr);
        }

        DxuiHwndSource    * GetDialogSource     () const override { return source.get(); }
        const IDxuiTheme  * GetDialogTheme      () const override { return &theme; }
        void                ShowDialogWindow    (bool)   override { isVisible = true; onShown(); }
        void                HideDialogWindow    ()       override { isVisible = false; hides++; }
        void                NotifyDialogShowing()        override {}
        void                NotifyDialogTick    ()       override {}

        std::function<void()>            onShown;
        bool                             isVisible  = false;
        int                              hides      = 0;
        MockDxuiTheme                    theme;
        std::unique_ptr<DxuiHwndSource>  source;
        DxuiPanel                        root;
        DxuiFocusManager                 focus;
        FakeDialogHost                   host;
        FakeKeyHost                      keyHost;
        DxuiDialogController             controller { host, focus, root };
        DxuiKeyRouter                    keys       { keyHost, controller, focus };
        DxuiDialogRunner                 runner     { *this, controller, keys };
    };
}

using namespace DxuiDialogRunnerTestTypes;





TEST_CLASS (DxuiDialogRunnerTests)
{
public:

    TEST_METHOD_INITIALIZE (Setup)
    {
        DxuiResetUiThreadIdForTest();
    }


    TEST_METHOD (End_HidesTheModalDialogOnce)
    {
        FakeDialog  dialog;
        int         result = 0;



        dialog.onShown = [&dialog] { dialog.runner.End (IDYES); };
        result         = dialog.runner.RunModal (IDOK, nullptr);

        Assert::AreEqual (IDYES, result);
        Assert::IsFalse  (dialog.isVisible);
        Assert::AreEqual (1, dialog.hides);
        Assert::IsFalse  (dialog.controller.IsActive());
    }


    //  The loop of the dialog opened first can't exit before the other one's.
    TEST_METHOD (End_HidesTheDialogOpenedFirst_WhileAnotherIsOpen)
    {
        FakeDialog  first;
        FakeDialog  second;
        int         result        = 0;
        int         secondResult  = 0;
        bool        wasVisible    = true;
        bool        secondVisible = false;



        second.onShown = [&]
        {
            first.runner.End (IDCANCEL);
            wasVisible    = first.isVisible;
            secondVisible = second.isVisible;
            second.runner.End (IDOK);
        };

        first.onShown = [&] { secondResult = second.runner.RunModal (IDOK, nullptr); };
        result        = first.runner.RunModal (IDOK, nullptr);

        Assert::IsFalse  (wasVisible);
        Assert::IsTrue   (secondVisible);
        Assert::AreEqual (IDCANCEL, result);
        Assert::AreEqual (IDOK,     secondResult);
        Assert::AreEqual (1,        first.hides);
    }
};
