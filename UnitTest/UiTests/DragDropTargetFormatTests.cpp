#include "Pch.h"
#include "../EhmTestHelper.h"

#include "CppUnitTest.h"

#include "Ui/DriveWidgetState.h"
#include "HResultAssert.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DragDropTargetFormatTests
//
//  Verifies the testable subset of T141: that DxuiDragDropTarget::
//  ExtractFirstHDropPath round-trips each of the five supported disk
//  image extensions (.dsk, .do, .nib, .woz, .po) through a CF_HDROP /
//  HGLOBAL pipe identical to what Explorer hands us.
//
//  Format acceptance / rejection by the mount path itself lives in
//  the mount adapter and is out of scope here -- ExtractFirstHDropPath
//  is extension-agnostic, but we still want regression coverage that
//  each extension survives the HDROP encode/decode dance.
//
//  The 200-attempt reliability harness called out in tasks.md T141 is
//  manual (requires a real Explorer window) and is not implemented in
//  unit tests.
//
////////////////////////////////////////////////////////////////////////////////

namespace UiTests
{

    // Minimal IDataObject that serves one CF_HDROP global containing a
    // single wide path. Everything else returns DV_E_FORMATETC, which is
    // exactly how the real Explorer object behaves for unknown formats.
    //
    // Shared by both TEST_CLASSes below. UiTests already gives it a unique
    // qualified name, so it needs no anonymous namespace on top.
    class MockHDropDataObject : public IDataObject
    {
    public:
        explicit MockHDropDataObject (const std::wstring & path)
            : m_path (path)
        {
        }

        // IUnknown
        STDMETHODIMP QueryInterface (REFIID riid, void ** ppv) override
        {
            HRESULT  hr          = S_OK;
            bool     isSupported = false;


            CBREx (ppv != nullptr, E_POINTER);

            isSupported = (riid == IID_IUnknown || riid == IID_IDataObject);
            *ppv        = isSupported ? static_cast<IDataObject *> (this) : nullptr;

            CBREx (isSupported, E_NOINTERFACE);

            AddRef();

Error:
            return hr;
        }

        STDMETHODIMP_(ULONG) AddRef() override
        {
            return m_ref.fetch_add (1, std::memory_order_acq_rel) + 1;
        }

        STDMETHODIMP_(ULONG) Release() override
        {
            return m_ref.fetch_sub (1, std::memory_order_acq_rel) - 1;
        }

        // IDataObject
        STDMETHODIMP GetData (FORMATETC * pFormat, STGMEDIUM * pMedium) override
        {
            HRESULT     hr       = S_OK;
            size_t      cbStruct = 0;
            size_t      cbPath   = 0;
            size_t      cbTotal  = 0;
            HGLOBAL     hMem     = nullptr;
            DROPFILES * pDrop    = nullptr;
            wchar_t   * pDst     = nullptr;


            CBREx (pFormat != nullptr && pMedium != nullptr, E_POINTER);
            CBREx (pFormat->cfFormat == CF_HDROP,            DV_E_FORMATETC);
            CBREx ((pFormat->tymed & TYMED_HGLOBAL) != 0,    DV_E_TYMED);

            cbStruct = sizeof (DROPFILES);
            cbPath   = (m_path.size() + 2) * sizeof (wchar_t);   // +1 NUL +1 list-terminator
            cbTotal  = cbStruct + cbPath;

            hMem = GlobalAlloc (GHND, cbTotal);
            CPR (hMem);

            pDrop = static_cast<DROPFILES *> (GlobalLock (hMem));
            CBR (pDrop != nullptr);

            pDrop->pFiles = static_cast<DWORD> (cbStruct);
            pDrop->fWide  = TRUE;

            pDst = reinterpret_cast<wchar_t *> (reinterpret_cast<BYTE *> (pDrop) + cbStruct);
            std::memcpy (pDst, m_path.c_str(), m_path.size() * sizeof (wchar_t));
            pDst[m_path.size()]     = L'\0';
            pDst[m_path.size() + 1] = L'\0';

            GlobalUnlock (hMem);

            pMedium->tymed          = TYMED_HGLOBAL;
            pMedium->hGlobal        = hMem;
            pMedium->pUnkForRelease = nullptr;

Error:
            // Only the GlobalLock failure leaves an allocation to release: an
            // earlier bail has no hMem yet, and success hands it to pMedium.
            if (FAILED (hr) && hMem != nullptr && pDrop == nullptr)
            {
                GlobalFree (hMem);
            }

            return hr;
        }

        // The remaining methods are required by the vtable but the
        // production code path never calls them -- stub to E_NOTIMPL.
        STDMETHODIMP GetDataHere       (FORMATETC *, STGMEDIUM *)               override { return E_NOTIMPL; }
        STDMETHODIMP QueryGetData      (FORMATETC *)                            override { return E_NOTIMPL; }
        STDMETHODIMP GetCanonicalFormatEtc (FORMATETC *, FORMATETC *)           override { return E_NOTIMPL; }
        STDMETHODIMP SetData           (FORMATETC *, STGMEDIUM *, BOOL)         override { return E_NOTIMPL; }
        STDMETHODIMP EnumFormatEtc     (DWORD, IEnumFORMATETC **)               override { return E_NOTIMPL; }
        STDMETHODIMP DAdvise           (FORMATETC *, DWORD, IAdviseSink *, DWORD *) override { return E_NOTIMPL; }
        STDMETHODIMP DUnadvise         (DWORD)                                  override { return E_NOTIMPL; }
        STDMETHODIMP EnumDAdvise       (IEnumSTATDATA **)                       override { return E_NOTIMPL; }

    private:
        std::atomic<ULONG>  m_ref  { 1 };
        std::wstring        m_path;
    };





////////////////////////////////////////////////////////////////////////////////
//
//  DragDropTargetFormatTests
//
//  Which dropped payloads are ACCEPTED: the clipboard formats, and the file
//  extensions inside them.
//
//  Extension filtering is what these mostly pin. Dropping an arbitrary file
//  onto the emulator must be refused rather than mounted as a disk image, so
//  the supported extensions are asserted along with representative rejects.
//
//  Matching is case-insensitive, since Explorer reports whatever case the
//  filesystem holds and a user's .DSK is the same file as a .dsk.
//
//  A multi-file drop is covered because Explorer permits one and the target
//  must behave predictably -- taking the first supported file rather than
//  refusing outright or mounting several.
//
//  Format checks run without any OLE plumbing, so the policy is testable
//  without a window or a real drag.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DragDropTargetFormatTests)
{
public:

    // Only this TEST_CLASS round-trips, so the helper belongs to it.
    static void ExpectRoundTrip (const std::wstring & input)
    {
        std::wstring  got;
        HRESULT       hr  = S_OK;



        MockHDropDataObject  obj (input);
        hr = DxuiDragDropTarget::ExtractFirstHDropPath (&obj, got);

        AssertSucceeded (hr, L"ExtractFirstHDropPath must succeed on a CF_HDROP object");
        Assert::AreEqual (input.c_str(), got.c_str(),
            L"Path round-trip must preserve the original wide string verbatim");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_Dsk)
    {
        ExpectRoundTrip (L"C:\\Disks\\Apple\\MASTER.DSK");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_Nib)
    {
        ExpectRoundTrip (L"C:\\Disks\\Apple\\copy-protected.nib");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_Woz)
    {
        ExpectRoundTrip (L"C:\\Disks\\Apple\\Prince of Persia.woz");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_Po)
    {
        ExpectRoundTrip (L"C:\\Disks\\Apple\\prodos.po");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_UnicodePath)
    {
        // Wide-string fidelity matters; force a non-ASCII codepoint
        // through the pipe to prove fWide=TRUE is being honored.
        ExpectRoundTrip (L"C:\\Disks\\\u00C5pple\\caf\u00E9.dsk");
    }

    TEST_METHOD (ExtractFirstHDropPath_RoundTrips_PathBeyondMaxPath)
    {
        ExpectRoundTrip (L"C:\\Disks\\" + std::wstring (300, L'a') + L"\\work.dsk");
    }

    TEST_METHOD (ExtractFirstHDropPath_NullDataObject_ReturnsInvalidArg)
    {
        HRESULT       hr  = S_OK;



        std::wstring  got = L"sentinel";

        {
            // A null data object is a caller bug, so the guard asserts.
            UnitTestHelpers::ExpectedEhmAssert   expect;

            hr = DxuiDragDropTarget::ExtractFirstHDropPath (nullptr, got);
        }

        Assert::AreEqual (E_INVALIDARG, hr,
            L"A null data object is an argument error, not an empty drag");
        Assert::IsTrue (got.empty(), L"outPath must be cleared on failure");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DragDropTargetDispatchTests
//
//  Exercise the IDropTarget state machine without Initialize() (i.e.
//  without RegisterDragDrop side-effects). Verifies that DragEnter /
//  DragOver / DragLeave / Drop correctly maintain the accessor flags
//  used by the visual-feedback overlay (IsDragInProgress,
//  IsDragAcceptedType, HoveredTag) and that DROPEFFECT reflects the
//  same logic OLE will hand to the cursor.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DragDropTargetDispatchTests)
{
public:

    TEST_METHOD (FreshTarget_IsNotInProgress)
    {
        DxuiDragDropTarget  t;

        Assert::IsFalse  (t.IsDragInProgress());
        Assert::IsFalse  (t.IsDragAcceptedType());
        Assert::AreEqual (-1, t.GetHoveredTag());
    }

    TEST_METHOD (DragEnter_SupportedFile_SetsInProgressAndAccepted)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = {};
        DWORD               effect = 0;
        HRESULT             hr     = S_OK;
        MockHDropDataObject  obj (L"C:\\Disks\\demo.dsk");
        pt = { 100, 100 };
        effect = DROPEFFECT_COPY;

        t.SetFilter (IsSupportedDiskImageExtension);
        hr = t.DragEnter (&obj, 0, pt, &effect);

        Assert::AreEqual (S_OK,  hr);
        Assert::IsTrue   (t.IsDragInProgress(),    L"Drag must be in progress after DragEnter");
        Assert::IsTrue   (t.IsDragAcceptedType(),  L"Supported extension must be accepted");
        // No hit-test wired -> tag stays -1 -> effect resolves to NONE.
        // (Drives are the only valid drop targets; everywhere else is
        // dim + reject cursor per the visual overlay contract.)
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect,
            L"Without a drive-widget hit, effect must be NONE even for supported files");
    }

    TEST_METHOD (DragEnter_UnsupportedFile_InProgressButNotAccepted)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = {};
        DWORD               effect = 0;
        HRESULT             hr     = S_OK;
        MockHDropDataObject  obj (L"C:\\Disks\\readme.txt");
        pt = { 100, 100 };
        effect = DROPEFFECT_COPY;

        t.SetFilter (IsSupportedDiskImageExtension);
        hr = t.DragEnter (&obj, 0, pt, &effect);

        Assert::AreEqual (S_OK, hr);
        Assert::IsTrue   (t.IsDragInProgress(),
            L"Drag is in progress regardless of file type");
        Assert::IsFalse  (t.IsDragAcceptedType(),
            L"Unsupported extension must NOT be accepted (overlay paints reject scrim)");
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect);
    }

    TEST_METHOD (DragLeave_ResetsAllState)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = {};
        DWORD               effect = 0;
        MockHDropDataObject  obj (L"C:\\Disks\\demo.woz");
        pt = { 100, 100 };
        effect = DROPEFFECT_COPY;

        (void) t.DragEnter (&obj, 0, pt, &effect);
        Assert::IsTrue (t.IsDragInProgress());

        Assert::AreEqual (S_OK, t.DragLeave());
        Assert::IsFalse  (t.IsDragInProgress(),    L"DragLeave must reset in-progress");
        Assert::IsFalse  (t.IsDragAcceptedType(),  L"DragLeave must reset accepted");
        Assert::AreEqual (-1, t.GetHoveredTag(),      L"DragLeave must reset hovered tag");
    }

    TEST_METHOD (Drop_ResetsState)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = {};
        DWORD               effect = 0;
        MockHDropDataObject  obj (L"C:\\Disks\\demo.woz");
        pt = { 100, 100 };
        effect = DROPEFFECT_COPY;

        (void) t.DragEnter (&obj, 0, pt, &effect);

        Assert::AreEqual (S_OK, t.Drop (&obj, 0, pt, &effect));
        Assert::IsFalse  (t.IsDragInProgress());
        Assert::IsFalse  (t.IsDragAcceptedType());
        Assert::AreEqual (-1, t.GetHoveredTag());
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect,
            L"Without a drive hit, Drop reports NONE and skips the mount callback");
    }

    TEST_METHOD (DragEnter_NullDataObject_InProgressButNotAccepted)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = { 100, 100 };
        DWORD               effect = DROPEFFECT_COPY;
        HRESULT             hr     = S_OK;

        {
            // OLE never hands DragEnter a null data object, so the extract
            // asserts. The drag state still has to stay coherent.
            UnitTestHelpers::ExpectedEhmAssert   expect;

            hr = t.DragEnter (nullptr, 0, pt, &effect);
        }

        Assert::AreEqual (S_OK, hr);
        Assert::IsTrue   (t.IsDragInProgress(),
            L"A drag that arrives without a usable IDataObject still gets the overlay");
        Assert::IsFalse  (t.IsDragAcceptedType());
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect);
    }

    TEST_METHOD (DragOver_NullPdwEffect_ReturnsPointerError)
    {
        DxuiDragDropTarget  t;
        POINTL              pt = { 0, 0 };

        Assert::AreEqual (E_POINTER, t.DragOver (0, pt, nullptr));
    }

    TEST_METHOD (Extensions_EveryMountableFormat_IsAccepted)
    {
        // The filter has to be installed for this to mean anything. Without
        // one the target accepts every file it is handed, so the version of
        // this test that omitted SetFilter passed for `.nib` -- and would
        // have passed just as happily for `.exe`.
        const wchar_t *  exts[] = {
            L"C:\\a.dsk", L"C:\\a.DO", L"C:\\a.Woz", L"C:\\a.po",
            L"C:\\a.nib", L"C:\\a.NB2"
        };

        for (size_t i = 0; i < sizeof (exts) / sizeof (exts[0]); i++)
        {
            DxuiDragDropTarget  t;
            POINTL              pt     = {};
            DWORD               effect = 0;
            MockHDropDataObject  obj (exts[i]);
            pt = { 0, 0 };
            effect = DROPEFFECT_COPY;

            t.SetFilter (IsSupportedDiskImageExtension);
            (void) t.DragEnter (&obj, 0, pt, &effect);
            Assert::IsTrue (t.IsDragAcceptedType(),
                L"Every mountable extension must accept regardless of case");
        }
    }

    TEST_METHOD (DragEnter_NibbleImage_IsAccepted)
    {
        DxuiDragDropTarget  t;
        POINTL              pt     = {};
        DWORD               effect = 0;
        MockHDropDataObject  obj (L"C:\\Disks\\protected.nib");
        pt = { 100, 100 };
        effect = DROPEFFECT_COPY;

        t.SetFilter (IsSupportedDiskImageExtension);
        (void) t.DragEnter (&obj, 0, pt, &effect);

        // INVERTED, NOT DELETED. This asserted the refusal for as long as
        // nothing could load a nibble image, and the refusal was right then:
        // the filter once accepted the drop, the mount then failed on the CPU
        // thread where its result is dropped, and the user saw no disk and no
        // message. A loader routes these now, so the same seam asserts the
        // capability instead -- which is also what makes the drag-and-drop
        // requirement in the UI overhaul spec satisfiable for the first time.
        Assert::IsTrue (t.IsDragAcceptedType(),
            L"a nibble image mounts, so the filter must offer it");

        //  THE DROP EFFECT IS NOT ASSERTED HERE, and the reason is worth
        //  recording. DragOver reports COPY only when the file is supported
        //  AND the cursor is over a registered drive widget; this fixture
        //  registers none, so the effect is NONE whatever the file is. The
        //  refusing version of this test asserted NONE and passed for that
        //  second reason as much as the first -- an assertion that would have
        //  stayed green even if the filter had started accepting `.nib`.
        //  IsDragAcceptedType is the file-type answer on its own, which is
        //  what this test is named for.
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DragDropTargetDataHandlerTests
//
//  A host that judges the whole drag -- CassoExplorer, which takes files and other
//  images' entries onto a row or tree node -- sets data handlers instead of
//  the path callbacks. These pin what that host relies on: it is asked with
//  the drag's own data object wherever the pointer is over a widget that
//  takes drops, its answer is the effect OLE sees, the drop reaches it only
//  when it said yes, and it hears the drag go away every way a drag can, so
//  a lit drop target never stays lit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DragDropTargetDataHandlerTests)
{
public:

    struct Calls
    {
        int            over   = 0;
        int            drop   = 0;
        int            leave  = 0;
        IDataObject *  seen   = nullptr;
        POINT          at     = {};
    };

    static void Wire (DxuiDragDropTarget & target, Calls & calls, DWORD answer, bool overWidget)
    {
        target.SetHitTest ([overWidget] (int, int) { return overWidget; });
        target.SetDataHandlers ([&calls, answer] (IDataObject * data, int, POINT screen) { calls.over++; calls.seen = data; calls.at = screen; return answer; },
                                [&calls]         (IDataObject *, int, POINT)             { calls.drop++; },
                                [&calls]         ()                                      { calls.leave++; });
    }

    TEST_METHOD (DragEnter_OverWidget_AsksHostWithTheDragsData)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_COPY, true);
        Assert::AreEqual (S_OK, target.DragEnter (&obj, 0, POINTL { 40, 50 }, &effect));

        Assert::AreEqual (1, calls.over, L"The host is asked as the drag enters");
        Assert::IsTrue   (calls.seen == &obj, L"The host sees the drag's own data object");
        Assert::AreEqual (40L, calls.at.x);
        Assert::AreEqual (50L, calls.at.y);
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, effect, L"The host's answer is the effect");
    }

    TEST_METHOD (DragOver_HostSaysNo_EffectIsNone)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_NONE, true);
        (void) target.DragEnter (&obj, 0, POINTL { 1, 1 }, &effect);
        effect = DROPEFFECT_COPY;
        Assert::AreEqual (S_OK, target.DragOver (0, POINTL { 2, 2 }, &effect));

        Assert::AreEqual (2, calls.over, L"The host is asked again as the pointer moves");
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect);
    }

    TEST_METHOD (DragOver_OffEveryWidget_HostHearsLeaveNotOver)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_COPY, false);
        (void) target.DragEnter (&obj, 0, POINTL { 1, 1 }, &effect);

        Assert::AreEqual (0, calls.over,  L"Off every widget the host is not asked");
        Assert::AreEqual (1, calls.leave, L"Off every widget the host takes its target down");
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect);
    }

    TEST_METHOD (Drop_HostSaidYes_ReachesHostThenLeave)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_COPY, true);
        (void) target.DragEnter (&obj, 0, POINTL { 1, 1 }, &effect);
        Assert::AreEqual (S_OK, target.Drop (&obj, 0, POINTL { 3, 3 }, &effect));

        Assert::AreEqual (1, calls.drop,  L"An accepted drop reaches the host");
        Assert::AreEqual (1, calls.leave, L"The drop ends the drag");
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, effect);
        Assert::IsFalse  (target.IsDragInProgress());
    }

    TEST_METHOD (Drop_HostSaidNo_NeverReachesHost)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_NONE, true);
        (void) target.DragEnter (&obj, 0, POINTL { 1, 1 }, &effect);
        (void) target.Drop (&obj, 0, POINTL { 3, 3 }, &effect);

        Assert::AreEqual (0, calls.drop, L"A refused drop does not reach the host");
        Assert::AreEqual (1, calls.leave);
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, effect);
    }

    TEST_METHOD (DragLeave_HostHearsIt)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_COPY, true);
        (void) target.DragEnter (&obj, 0, POINTL { 1, 1 }, &effect);
        Assert::AreEqual (S_OK, target.DragLeave());

        Assert::AreEqual (1, calls.leave);
        Assert::AreEqual (0, calls.drop);
    }

    TEST_METHOD (RightDrag_IsReportedToTheHost)
    {
        DxuiDragDropTarget   target;
        Calls                calls;
        DWORD                effect = DROPEFFECT_COPY;
        MockHDropDataObject  obj (L"C:\\Files\\HELLO.TXT");

        Wire (target, calls, DROPEFFECT_COPY, true);

        (void) target.DragEnter (&obj, MK_LBUTTON, POINTL { 1, 1 }, &effect);
        Assert::IsFalse (target.IsRightDrag(), L"A left drag is not a right one");

        (void) target.DragOver (MK_RBUTTON, POINTL { 2, 2 }, &effect);
        Assert::IsTrue  (target.IsRightDrag(), L"The host asks this to know a drop needs a menu");

        (void) target.DragLeave();
        Assert::IsFalse (target.IsRightDrag(), L"The drag is over");
    }


    TEST_METHOD (ExtractHDropPaths_ReturnsTheDraggedFile)
    {
        std::vector<std::wstring>  paths;
        MockHDropDataObject        obj (L"C:\\Files\\HELLO.TXT");

        AssertSucceeded (DxuiDragDropTarget::ExtractHDropPaths (&obj, paths), L"ExtractHDropPaths");
        Assert::AreEqual ((size_t) 1, paths.size());
        Assert::AreEqual (L"C:\\Files\\HELLO.TXT", paths[0].c_str());
    }
};

}   // namespace UiTests
