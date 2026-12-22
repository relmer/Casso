#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  UnicodeSymbols
//
//  Named wide-char constants for non-ASCII codepoints used in
//  user-facing strings (window titles, message-box bodies, menu
//  text, etc.). Add a new entry here whenever you need a glyph
//  outside the basic ASCII range — never inline `\xNNNN` /
//  `\uNNNN` escapes at the call site.
//
//  The ellipsis, check mark, the four triangles, and the Segoe MDL2 glyphs
//  Dxui's widgets draw (Add, More, Cancel, ChevronDown, ChromeClose and
//  WarningSolid) are Dxui's and come from Dxui/Core/DxuiUnicodeSymbols.h
//  through Dxui.h.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr wchar_t s_kchBullet         = L'\x2022';       // U+2022 BULLET (•)
static constexpr wchar_t s_kchWhiteCircle    = L'\x25CB';       // U+25CB WHITE CIRCLE
static constexpr wchar_t s_kchEmDash         = L'\x2014';       // U+2014 EM DASH (—)
static constexpr wchar_t s_kchEnDash         = L'\x2013';       // U+2013 EN DASH, for rangesstatic constexpr wchar_t s_kchAlmostEqual    = L'\x2248';       // U+2248 ALMOST EQUAL TO (≈)
static constexpr wchar_t s_kchDegree         = L'\x00B0';       // U+00B0 DEGREE SIGN (°)
static constexpr LPCWSTR s_kpszDegree        = L"\x00B0";       // U+00B0 DEGREE SIGN (°)
static constexpr LPCWSTR s_kpszHeatBlock     = L"\x25A0";       // U+25A0 BLACK SQUARE, a heat column's byte
static constexpr LPCWSTR s_kpszEnDash        = L"\x2013";       // U+2013 EN DASH, for ranges
static constexpr LPCWSTR s_kpszBullet        = L"\x2022";       // U+2022 BULLET, the mark of a chosen radio row
static constexpr LPCWSTR s_kpszChevronRight  = L"\x203A";       // U+203A SINGLE RIGHT-POINTING ANGLE QUOTATION MARK
static constexpr LPCWSTR s_kpszSmallTriangleRight = L"\x25B8";   // U+25B8 BLACK RIGHT-POINTING SMALL TRIANGLE, a closed row
static constexpr LPCWSTR s_kpszSmallTriangleDown  = L"\x25BE";   // U+25BE BLACK DOWN-POINTING SMALL TRIANGLE, an open row
static constexpr LPCWSTR s_kpszIdenticalTo   = L"\x2261";       // U+2261 IDENTICAL TO (three bars), find in selection
static constexpr LPCWSTR s_kpszMicro         = L"\x00B5";       // U+00B5 MICRO SIGN (µ)
static constexpr LPCWSTR s_kpszBallotX       = L"\x2717";       // U+2717 BALLOT X (✗)
static constexpr LPCWSTR s_kpszEmptySet      = L"\x2205";       // U+2205 EMPTY SET (∅)
static constexpr LPCWSTR s_kpszBlackCircle   = L"\x25CF";       // U+25CF BLACK CIRCLE (●)
static constexpr LPCWSTR s_kpszBlackDiamond  = L"\x25C6";       // U+25C6 BLACK DIAMOND (◆)
static constexpr LPCWSTR s_kpszMinus        = L"\x2212";       // U+2212 MINUS SIGN
static constexpr LPCWSTR s_kpszEmDash       = L"\x2014";       // U+2014 EM DASH
static constexpr LPCWSTR s_kpszMiddleDot    = L"\x00B7";       // U+00B7 MIDDLE DOT
static constexpr LPCWSTR s_kpszPlusMinus    = L"\x00B1";       // U+00B1 PLUS-MINUS SIGN
static constexpr LPCWSTR s_kpszRightArrow    = L"\x2192";       // U+2192 RIGHTWARDS ARROW
static constexpr LPCWSTR s_kpszUpArrow       = L"\x2191";       // U+2191 UPWARDS ARROW
static constexpr LPCWSTR s_kpszDownArrow     = L"\x2193";       // U+2193 DOWNWARDS ARROW
static constexpr LPCWSTR s_kpszSwapArrows    = L"\x2194";       // U+2194 LEFT RIGHT ARROW
static constexpr LPCWSTR s_kpszMultiplyX     = L"\x00D7";       // U+00D7 MULTIPLICATION SIGN (×), window-close glyph
static constexpr LPCWSTR s_kpszRocket        = L"\U0001F680";   // U+1F680 ROCKET (🚀)
static constexpr LPCWSTR s_kpszPartyPopper   = L"\U0001F389";   // U+1F389 PARTY POPPER
static constexpr LPCWSTR s_kpszStar          = L"\x2B50";       // U+2B50 WHITE MEDIUM STAR (gold via color-emoji font)
static constexpr LPCWSTR s_kpszLock          = L"\U0001F512";   // U+1F512 LOCK (brass via color-emoji font)
static constexpr LPCWSTR s_kpszFloppyDisk    = L"\U0001F4BE";   // U+1F4BE FLOPPY DISK, a floppy load at Maximum speed
static constexpr LPCWSTR s_kpszCassette      = L"\U0001F4FC";   // U+1F4FC VIDEOCASSETTE, a tape load at Maximum speed
static constexpr wchar_t s_kchThinSpace      = L'\x2009';       // U+2009 THIN SPACE
static constexpr wchar_t s_kchNoBreakSpace   = L'\x00A0';       // U+00A0 NO-BREAK SPACE
static constexpr wchar_t s_kchWordJoiner     = L'\x2060';       // U+2060 WORD JOINER (no line break on either side)
static constexpr LPCWSTR s_kpszGreenCheck    = L"\x2705";       // U+2705 WHITE HEAVY CHECK MARK (✅, green via color-emoji font)
static constexpr LPCWSTR s_kpszRedCross      = L"\x274C";       // U+274C CROSS MARK (❌, red via color-emoji font)
static constexpr LPCWSTR s_kpszGrayQuestion  = L"\x2754";       // U+2754 WHITE QUESTION MARK ORNAMENT (❔, gray via color-emoji font)
static constexpr LPCWSTR s_kpszSkull         = L"\x2620";       // U+2620 SKULL AND CROSSBONES, a cursed Wizardry item
static constexpr LPCWSTR s_kpszSwatchSquare  = L"\x25A0";       // U+25A0 BLACK SQUARE, a color sample in a document
static constexpr LPCWSTR s_kpszHeavyLine     = L"\x2501";       // U+2501 BOX DRAWINGS HEAVY HORIZONTAL, a score bar
static constexpr LPCWSTR s_kpszHatchedSquare = L"\x25A9";       // U+25A9 SQUARE WITH DIAGONAL CROSSHATCH FILL, a sample of what couldn't be read

// Segoe MDL2 Assets icon-font glyphs (private use area; render only with
// the "Segoe MDL2 Assets" family).
static constexpr LPCWSTR s_kpszMdl2Play      = L"\xE768";       // U+E768 Segoe MDL2 Play
static constexpr LPCWSTR s_kpszMdl2Copy      = L"\xE8C8";       // U+E8C8 Segoe MDL2 Copy
static constexpr LPCWSTR s_kpszMdl2Cut       = L"\xE8C6";       // U+E8C6 Segoe MDL2 Cut (scissors)
static constexpr LPCWSTR s_kpszMdl2Paste     = L"\xE77F";       // U+E77F Segoe MDL2 Paste (clipboard)
static constexpr LPCWSTR s_kpszMdl2Rename    = L"\xE8AC";       // U+E8AC Segoe MDL2 Rename (A in a text box)
static constexpr LPCWSTR s_kpszMdl2Delete    = L"\xE74D";       // U+E74D Segoe MDL2 Delete (trash can)
static constexpr LPCWSTR s_kpszMdl2Share     = L"\xE72D";       // U+E72D Segoe MDL2 Share (box with arrow)
static constexpr LPCWSTR s_kpszMdl2ThisPc    = L"\xE7F4";       // U+E7F4 Segoe MDL2 TVMonitor (Explorer's This PC in the address bar)
static constexpr LPCWSTR s_kpszMdl2Sort      = L"\xE8CB";       // U+E8CB Segoe MDL2 Sort (up and down arrows)
static constexpr LPCWSTR s_kpszMdl2List      = L"\xE8FD";       // U+E8FD Segoe MDL2 BulletedList (Explorer's View)
static constexpr LPCWSTR s_kpszMdl2Palette   = L"\xE790";       // U+E790 Segoe MDL2 Color (palette)
static constexpr LPCWSTR s_kpszMdl2Monitor   = L"\xE7F4";       // U+E7F4 Segoe MDL2 TVMonitor (a monitor and its base)
static constexpr LPCWSTR s_kpszMdl2Info      = L"\xE946";       // U+E946 Segoe MDL2 Info ("i" in a ring)
static constexpr LPCWSTR s_kpszMdl2Warning   = L"\xE7BA";       // U+E7BA Segoe MDL2 Warning (outlined triangle)
static constexpr LPCWSTR s_kpszMdl2Download  = L"\xE896";       // U+E896 Segoe MDL2 Download (arrow down onto a line)
static constexpr LPCWSTR s_kpszMdl2Back      = L"\xE72B";       // U+E72B Segoe MDL2 Back
static constexpr LPCWSTR s_kpszMdl2Forward   = L"\xE72A";       // U+E72A Segoe MDL2 Forward
static constexpr LPCWSTR s_kpszMdl2Up        = L"\xE74A";       // U+E74A Segoe MDL2 Up
static constexpr LPCWSTR s_kpszMdl2Down      = L"\xE74B";       // U+E74B Segoe MDL2 Down
static constexpr LPCWSTR s_kpszMdl2AlignLeft = L"\xE8E4";       // U+E8E4 Segoe MDL2 AlignLeft (lines, find in selection)
static constexpr LPCWSTR s_kpszMdl2Refresh   = L"\xE72C";       // U+E72C Segoe MDL2 Refresh
static constexpr LPCWSTR s_kpszMdl2Restore   = L"\xE777";       // U+E777 Segoe MDL2 UpdateRestore (arrow turning back)
static constexpr LPCWSTR s_kpszMdl2OpenFile        = L"\xE8E5";       // U+E8E5 OpenFile, Explorer's Open
static constexpr LPCWSTR s_kpszMdl2OpenWith        = L"\xE7AC";       // U+E7AC OpenWith
static constexpr LPCWSTR s_kpszMdl2CopyPath        = L"\xE62F";       // U+E62F, Explorer's Copy as path
static constexpr LPCWSTR s_kpszMdl2Repair          = L"\xE90F";       // U+E90F Repair (wrench), Explorer's Properties
static constexpr LPCWSTR s_kpszMdl2Lock            = L"\xE72E";       // U+E72E Lock (closed padlock)
static constexpr LPCWSTR s_kpszMdl2Unlock          = L"\xE785";       // U+E785 Unlock (open padlock)
static constexpr LPCWSTR s_kpszMdl2OpenInNewWindow = L"\xE8A7";       // U+E8A7 OpenInNewWindow
static constexpr LPCWSTR s_kpszMdl2Save            = L"\xE74E";       // U+E74E Save (a floppy disk)
static constexpr LPCWSTR s_kpszMdl2HardDrive       = L"\xEDA2";       // U+EDA2 HardDrive
static constexpr LPCWSTR s_kpszMdl2BackToWindow    = L"\xE73F";       // U+E73F BackToWindow (arrows pointing in), Krunch
static constexpr LPCWSTR s_kpszMdl2FullScreen      = L"\xE740";       // U+E740 FullScreen (arrows pointing out)
static constexpr LPCWSTR s_kpszMdl2Setting         = L"\xE713";       // U+E713 Setting (gear)
static constexpr LPCWSTR s_kpszMdl2Edit            = L"\xE70F";       // U+E70F Edit (pencil)
static constexpr LPCWSTR s_kpszMdl2SaveAs          = L"\xE792";       // U+E792 SaveAs (a floppy disk and a pencil)
static constexpr LPCWSTR s_kpszMdl2Code            = L"\xE943";       // U+E943 Code (braces)
static constexpr LPCWSTR s_kpszMdl2Tag             = L"\xE8EC";       // U+E8EC Tag (a label tag)
static constexpr LPCWSTR s_kpszMdl2Contrast        = L"\xE7A1";       // U+E7A1 Contrast (a half-filled circle)
static constexpr LPCWSTR s_kpszMdl2Preview   = L"\xE8A1";       // U+E8A1 Segoe MDL2 PreviewLink
static constexpr LPCWSTR s_kpszMdl2Print     = L"\xE749";       // U+E749 Segoe MDL2 Print (a printer)
static constexpr LPCWSTR s_kpszMdl2Page      = L"\xE7C3";       // U+E7C3 Segoe MDL2 Page (a sheet of paper)
static constexpr LPCWSTR s_kpszMdl2Search = L"\xE721";       // U+E721 Segoe MDL2 Search (magnifying glass)

// Xbox controller inputs, as Segoe MDL2 Assets draws them.
static constexpr LPCWSTR s_kpszMdl2ButtonA       = L"\xF093";   // U+F093 Segoe MDL2 ButtonA (circled A)
static constexpr LPCWSTR s_kpszMdl2ButtonB       = L"\xF094";   // U+F094 Segoe MDL2 ButtonB (circled B)
static constexpr LPCWSTR s_kpszMdl2ButtonY       = L"\xF095";   // U+F095 Segoe MDL2 ButtonY (circled Y)
static constexpr LPCWSTR s_kpszMdl2ButtonX       = L"\xF096";   // U+F096 Segoe MDL2 ButtonX (circled X)
static constexpr LPCWSTR s_kpszMdl2LeftStick     = L"\xF108";   // U+F108 Segoe MDL2 LeftStick
static constexpr LPCWSTR s_kpszMdl2RightStick    = L"\xF109";   // U+F109 Segoe MDL2 RightStick
static constexpr LPCWSTR s_kpszMdl2TriggerLeft   = L"\xF10A";   // U+F10A Segoe MDL2 TriggerLeft (LT)
static constexpr LPCWSTR s_kpszMdl2TriggerRight  = L"\xF10B";   // U+F10B Segoe MDL2 TriggerRight (RT)
static constexpr LPCWSTR s_kpszMdl2BumperLeft    = L"\xF10C";   // U+F10C Segoe MDL2 BumperLeft (LB)
static constexpr LPCWSTR s_kpszMdl2BumperRight   = L"\xF10D";   // U+F10D Segoe MDL2 BumperRight (RB)
static constexpr LPCWSTR s_kpszMdl2Dpad          = L"\xF10E";   // U+F10E Segoe MDL2 Dpad (plus shape)
static constexpr LPCWSTR s_kpszMdl2ButtonMenu    = L"\xEDE3";   // U+EDE3 Segoe MDL2 ButtonMenu (lines in a circle)
static constexpr LPCWSTR s_kpszMdl2ButtonView    = L"\xEECA";   // U+EECA Segoe MDL2 ButtonView (squares in a circle)
static constexpr LPCWSTR s_kpszMdl2Clear       = L"\xE894";   // U+E894 Segoe MDL2 Clear (a cross)
static constexpr LPCWSTR s_kpszMdl2Broom       = L"\xEA99";   // U+EA99 Segoe MDL2 Broom
static constexpr LPCWSTR s_kpszMdl2CheckboxComposite = L"\xE73A";  // U+E73A Segoe MDL2 CheckboxComposite (a checked box)
static constexpr LPCWSTR s_kpszMdl2Checkbox    = L"\xE739";   // U+E739 Segoe MDL2 Checkbox (an empty box)
static constexpr LPCWSTR s_kpszMdl2Undo        = L"\xE7A7";   // U+E7A7 Segoe MDL2 Undo
static constexpr LPCWSTR s_kpszMdl2Redo        = L"\xE7A6";   // U+E7A6 Segoe MDL2 Redo
static constexpr LPCWSTR s_kpszMdl2ViewAll     = L"\xE80A";   // U+E80A Segoe MDL2 ViewAll (a grid)
static constexpr LPCWSTR s_kpszMdl2Export      = L"\xEDE1";   // U+EDE1 Segoe MDL2 Export (arrow out of a bar)
static constexpr LPCWSTR s_kpszMdl2Import      = L"\xE8B5";   // U+E8B5 Segoe MDL2 Import (arrow into a bar)
static constexpr LPCWSTR s_kpszMdl2ZoomIn      = L"\xE8A3";   // U+E8A3 Segoe MDL2 ZoomIn (magnifier with a plus)
static constexpr LPCWSTR s_kpszMdl2ZoomOut     = L"\xE71F";   // U+E71F Segoe MDL2 ZoomOut (magnifier with a minus)
static constexpr LPCWSTR s_kpszMdl2Power       = L"\xE7E8";   // U+E7E8 Segoe MDL2 PowerButton
static constexpr LPCWSTR s_kpszMdl2Remove      = L"\xE738";   // U+E738 Segoe MDL2 Remove (a minus)
static constexpr LPCWSTR s_kpszMdl2Shuffle     = L"\xE8B1";   // U+E8B1 Segoe MDL2 Shuffle (crossed arrows)

// Casso's own symbol font (Resources/Fonts/CassoSymbols.ttf, embedded and
// registered by AssetBootstrap::RegisterSymbolFont). These need no family at
// the call site: the renderer maps the range below onto that font through
// DirectWrite fallback, so they read as ordinary characters in any string.
//
// The two Apple keys of a //e or //c keyboard. Both keycaps carry the same
// apple and only the fill tells them apart, which is why no shipping font
// has the pair.
static constexpr LPCWSTR s_kpszOpenApple     = L"\xE000";       // U+E000 open Apple (outline)
static constexpr LPCWSTR s_kpszClosedApple   = L"\xE001";       // U+E001 closed Apple (filled)

// The range registered for that font. Keep it tight: the private use area is
// shared with Segoe MDL2 above, and a mapping that reached those codepoints
// would steal them.
static constexpr uint32_t s_kSymbolFontFirst = 0xE000;
static constexpr uint32_t s_kSymbolFontLast  = 0xE001;



//  MouseText's 32 characters, $40 to $5F in the alternate set, as Unicode:
//  the Symbols for Legacy Computing block where Unicode 13 added them, and
//  the nearest earlier character elsewhere. The two apples are U+1F34E and
//  U+1F34F, since the block doesn't have them.
static constexpr const wchar_t *  s_kpszMouseText[] =
{
    L"\xD83C\xDF4E",
    L"\xD83C\xDF4F",
    L"\xD83E\xDFB0",
    L"\x231B",
    L"\x2713",
    L"\xD83E\xDFB1",
    L"\xD83E\xDFB4",
    L"\xD83E\xDF81",
    L"\x2190",
    L"\x2026",
    L"\x2193",
    L"\x2191",
    L"\x2594",
    L"\x21B2",
    L"\x2589",
    L"\xD83E\xDFB5",
    L"\xD83E\xDFB6",
    L"\xD83E\xDFB7",
    L"\xD83E\xDFB8",
    L"\x2500",
    L"\xD83E\xDF7C",
    L"\x2192",
    L"\x2592",
    L"\xD83E\xDF90",
    L"\xD83E\xDFB9",
    L"\xD83E\xDFBA",
    L"\x2595",
    L"\x25C6",
    L"\xD83E\xDF80",
    L"\xD83E\xDFBB",
    L"\xD83E\xDFBC",
    L"\x258F",
};
