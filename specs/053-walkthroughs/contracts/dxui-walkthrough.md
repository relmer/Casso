# Contract: DxuiWalkthrough

The Dxui widget's public interface. The identifiers are final unless review
changes them; parameter lists may gain alignment padding.

```cpp
struct DxuiWalkthroughStep
{
    int           area = kNoArea;
    std::wstring  title;
    std::wstring  body;

    static constexpr int  kNoArea = -1;
};


enum class DxuiWalkthroughButton { None, Back, Next, Close };


class DxuiWalkthrough
{
public:
    using AreaFn   = std::function<RECT (int area)>;     // pixels, window-relative
    using ClosedFn = std::function<void (bool atLastStep)>;

    static constexpr float  kCardWidthDip = 420.0f;

    DxuiWalkthrough();

    void  SetAreaSource (AreaFn areaFn);
    void  SetOnClosed   (ClosedFn onClosed);

    void  Open   (std::vector<DxuiWalkthroughStep> steps);
    void  Close  ();
    void  Back   ();
    void  Next   ();

    bool  IsOpen     () const;
    int   GetStep    () const;
    int   GetCount   () const;
    bool  IsLastStep () const;

    //  Close, Back and Next, from the last Paint.
    RECT  GetButtonRect (DxuiWalkthroughButton button) const;

    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme,
                   const DxuiDpiScaler & scaler, const RECT & windowPx);
    bool  OnMouse (const DxuiMouseEvent & ev);
    bool  OnKey   (const DxuiKeyEvent & ev);

    static RECT  PlaceCard (const RECT & windowPx, const RECT & areaPx, int widthPx, int heightPx, int gapPx);
};
```

## Behavior

- `Open` with an empty list does nothing. `Open` while open replaces the
  steps and returns to the first step; `onClosed` is not called for the
  replaced walkthrough.
- `Close`, Escape, the Close button, and Next or Enter on the last step close
  the walkthrough and call `onClosed`, with `atLastStep` true only for the
  last two.
- `OnMouse` and `OnKey` return true for every event while open, and false
  while closed.
- `Paint` does nothing while closed. Otherwise it calls the area function for
  the current step, dims around the rectangle (or the whole window when it is
  empty), outlines it in `theme.Accent()`, draws the card at `PlaceCard`'s
  rectangle, flushes the painter's layer, then paints the buttons. Next reads
  "Done" on the last step; Back is disabled on the first.
