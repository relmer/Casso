# Contract: DxuiPagedWindow, DxuiWizard, DxuiWizardPage, DxuiProgressBar

All in the Dxui library (`Dxui/Window/`, `Dxui/Widgets/`). Members listed
here are the public and protected surface; private helpers are the
implementer's choice.

## DxuiPagedWindow : DxuiWindow

Moved from `DxuiPropertySheet` without changes to behavior (research R1).

```text
public:
    int   GetActiveIndex () const;
    void  SetActivePage  (int index);            // virtual hook below fires
    int   GetPageCount   () const;

    void  SetDesignHeightDip (int);  void SetDesignWidthDip (int);
    bool  IsPageScrollable () const;  int GetPageScrollPos () const;
    RECT  GetPageViewportPx () const; void SetPageScrollPos (int);
    static int   ClampScrollPos       (int posPx, int contentPx, int viewportPx);
    static int   GetScrollPosToReveal (int posPx, const RECT &, const RECT &);
    SIZE  GetMaxClientSizePx () const;
    static void  LayoutButtonRow (const RECT &, const DxuiDpiScaler &, std::span<const int>, std::span<RECT>);

protected:
    template <class T, class... Args> T * CreatePage (std::wstring title, Args &&...);
    virtual void  OnBuildPages ();
    int                 IndexOfPage (const DxuiPropertyPage *) const;
    DxuiPropertyPage *  GetPage     (int index) const;

    //  Lays out the pages in pageAreaPx. A subclass's Layout lays out its
    //  chrome, then calls this with what is left.
    void  LayoutPages (const RECT & pageAreaPx, const DxuiDpiScaler &);

    //  Room the subclass's chrome takes around the page area at a scale,
    //  for the size limits: the sheet's tab strip and button row, the
    //  wizard's step list and button row.
    virtual SIZE  GetChromeSizePx (const DxuiDpiScaler &) const = 0;

    //  The page changed; the subclass updates its chrome. Returns the
    //  control focus falls back to after the focus order is rebuilt.
    virtual IDxuiControl *  OnActivePageChanged (int index);

    virtual void  OnPageRegistered (DxuiPropertyPage *);

    // Paint, OnMouse, GetCursorForPoint, ShowScrollbarMenu, OnDialogKeyHandled,
    // TryGetMaxClientSizePx, TryGetMinClientSizePx, TryGetMaxTrackSizePx:
    // overrides moved here from DxuiPropertySheet.
```

Every member of `DxuiPropertySheet : DxuiPagedWindow` that this list
doesn't move stays in it, with the same signature. Existing callers and tests
compile without edits.

## DxuiWizardPage : DxuiPropertyPage

```text
    void  SetNextEnabled (bool);     bool IsNextEnabled () const;
    void  SetStep (int);             int  GetStep () const;

    virtual void  OnEnter ();                 // became the current page
    virtual bool  OnNext ();                  // false stays on the page
    virtual void  OnBack ();
    virtual int   GetNextPage () const;       // -1: the next page in order;
                                              // kFinishPage: this is the last page
    static constexpr int  kFinishPage = -2;
```

## DxuiWizard : DxuiPagedWindow

```text
public:
    void  SetSteps     (std::vector<std::wstring> labels);   // relabels live
    void  GoNext       ();      // as the Next button
    void  GoBack       ();
    bool  CanGoBack    () const;
    bool  IsLastPage   () const;
    const std::vector<int> & GetHistory () const;

    static constexpr int  kStepListWidthDip = 180;

protected:
    virtual void  OnFinish ();   // after the last page's OnNext returns true
    virtual void  OnCancel ();   // Cancel, Escape, or the close box
```

Buttons: `< Back`, `Next >` (`Finish` on the last page), `Cancel` (hidden on
the last page). Next is IDOK for Enter. Back is disabled on the first page.
Next follows the current page's `IsNextEnabled`.

## DxuiProgressBar : DxuiControl

```text
    enum class State { Idle, Indeterminate, Running, Done, Failed };
    void   SetState    (State);       State GetState () const;
    void   SetProgress (float zeroToOne);
    float  GetProgress () const;
```

Idle draws nothing. Indeterminate animates a block across the track while
the window ticks. Running and Done fill to the value in the accent color;
Failed fills in the theme's error color. It doesn't take input or focus.
