#pragma once

#include "Pch.h"
#include "IDxuiTheme.h"
#include "DiskInspectorColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTheme
//
//  Concrete IDxuiTheme: a plain bag of packed-ARGB tokens for every
//  Dxui-rendered surface (panels, buttons, caption / system buttons, menu
//  strip, dropdowns, links) plus typography and metrics, with the
//  IDxuiTheme accessors mapping straight onto those tokens. A host extends
//  this with its own derived theme (e.g. CassoTheme adds drive / LED
//  tokens) and supplies presets; widgets depend only on IDxuiTheme.
//
//  Tokens are public so a host widget can read a specific named color
//  (link, navHover, …) directly while generic Dxui widgets stay on
//  the interface accessors. Dark() / Light() give a neutral starting set
//  any host can tweak.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiTheme : public IDxuiTheme
{
    uint32_t  titleBarTop              = 0;
    uint32_t  titleBarBottom           = 0;
    uint32_t  titleText                = 0;
    uint32_t  bodyText                 = 0;
    uint32_t  sysButtonIdle            = 0;
    uint32_t  sysButtonHover           = 0;
    uint32_t  sysButtonPressed         = 0;
    uint32_t  sysButtonCloseHover      = 0;
    uint32_t  sysButtonCloseHoverGlyph = 0;
    uint32_t  sysButtonClosePressed    = 0;
    uint32_t  navStrip                 = 0;
    uint32_t  navHover                 = 0;
    uint32_t  navItemText              = 0;
    uint32_t  navStripHover            = 0;
    uint32_t  navHoverText             = 0;
    uint32_t  dropdownBg               = 0;
    uint32_t  dropdownItemText         = 0;
    uint32_t  dropdownAccel            = 0;
    uint32_t  dropdownHover            = 0;
    uint32_t  dropdownHoverText        = 0;
    uint32_t  dropdownHoverAccel       = 0;
    uint32_t  dropdownBorder           = 0;
    uint32_t  dropdownDivider          = 0;
    uint32_t  link                     = 0;
    uint32_t  linkHover                = 0;
    uint32_t  panelBg                  = 0;
    uint32_t  panelEdge                = 0;

    //  The background of row surfaces (a list's body, a tree's pane) and of the
    //  status bar. In Explorer each has its own fill, distinct from the panel
    //  color and from each other. A zero value falls back to the panel color.
    uint32_t  contentBg                = 0;
    uint32_t  statusBg                 = 0;

    //  A control set into a bar, such as an address box. A zero value falls
    //  back to the dropdown surface.
    uint32_t  controlBg                = 0;

    //  A text or code view's background. A zero value falls back to the
    //  content color.
    uint32_t  textViewBg               = 0;

    //  List column title text, and lines within a content surface (a header's
    //  underline, the separators between columns). Both are much lower contrast
    //  than the panel edge: Explorer's are a few levels off its list
    //  background.
    uint32_t  headingText              = 0;
    uint32_t  contentEdge              = 0;
    uint32_t  splitterHighlight        = 0;
    uint32_t  contentHover             = 0;
    uint32_t  contentSelection         = 0;

    //  The outline around a selected row while its list has focus. A zero value
    //  draws none.
    uint32_t  contentSelectionEdge     = 0;
    uint32_t  contentSelectionInactive = 0;
    uint32_t  contentSelectionMulti    = 0;

    //  The outline on a selected row in a pane without focus, the lines
    //  between a list header's columns, and the line under a tab strip. Zero
    //  draws no outline and no strip line; a zero divider takes contentEdge.
    uint32_t  contentSelectionInactiveEdge = 0;
    uint32_t  contentHeaderDivider         = 0;
    uint32_t  menuSeparator                = 0;
    uint32_t  tabStripEdge                 = 0;
    uint32_t  buttonIdle                   = 0;
    uint32_t  buttonHover                  = 0;
    uint32_t  buttonPressed                = 0;
    uint32_t  buttonBorder                 = 0;

    //  The tooltip's fill, border and text, each returned as it is set.
    uint32_t  tooltipBg                    = 0;
    uint32_t  tooltipBorder                = 0;
    uint32_t  tooltipText                  = 0;
    uint32_t  errorText                    = 0;

    //  What an operand leaves, shown after it in a code listing. A zero value
    //  falls back to a cyan for the surface's darkness.
    uint32_t  resultText               = 0;

    //  A value that changed since the last stop. A zero value falls back to a
    //  red for the surface's darkness.
    uint32_t  changedText              = 0;

    //  A memory view's ROM bytes and I/O bytes. A zero value falls back to a
    //  blue, and a gray, for the surface's darkness.
    uint32_t  romText                  = 0;
    uint32_t  ioText                   = 0;

    //  A memory map's sources: main and aux RAM, the language card's two
    //  banks, ROM, slot ROM and I/O. A zero value falls back to a mid-tone
    //  that reads on a light and a dark background alike.
    uint32_t  mapMainRam               = 0;
    uint32_t  mapAuxRam                = 0;
    uint32_t  mapLcBank1               = 0;
    uint32_t  mapLcBank2               = 0;
    uint32_t  mapRom                   = 0;
    uint32_t  mapSlotRom               = 0;
    uint32_t  mapIo                    = 0;

    //  The gap between docked panes, the band behind a pane's tabs, the drop
    //  targets a dragged pane shows, and the shade over where it would go.
    //  Zero takes the derived color.
    uint32_t  dockGap                  = 0;
    uint32_t  paneBand                 = 0;
    uint32_t  dockGuideBorder          = 0;
    uint32_t  dockGuideFill            = 0;
    uint32_t  dockGuideButtonBorder    = 0;
    uint32_t  dockGuideButtonFill      = 0;
    uint32_t  dockGuideGlyph           = 0;
    uint32_t  dockGuideArrow           = 0;
    uint32_t  dockPreview              = 0;

    //  What marks the pane the user is working in. A zero value takes the
    //  accent, or its complement where the panel shares its hue.
    uint32_t  focusAccent              = 0;

    //  The disk inspector's colors; zero ones fall back by surface.
    DiskInspectorColors  diskInspector;

    // IDxuiTheme overrides map the named tokens onto the generic contract
    // so any Dxui widget paints against this theme through the interface.
    uint32_t  Background                   () const override { return panelBg;            }
    uint32_t  BackgroundElevated           () const override { return dropdownBg;         }
    uint32_t  ContentBackground            () const override { return (contentBg != 0) ? contentBg : panelBg; }
    uint32_t  ContentEdge                  () const override { return (contentEdge != 0) ? contentEdge : panelEdge; }
    uint32_t  SplitterHighlight            () const override { return (splitterHighlight != 0) ? splitterHighlight : panelEdge; }
    uint32_t  ContentHover                 () const override { return (contentHover != 0) ? contentHover : navHover; }
    uint32_t  ContentSelection             () const override { return (contentSelection != 0) ? contentSelection : navHover; }
    uint32_t  ContentSelectionEdge         () const override { return contentSelectionEdge; }
    uint32_t  ContentSelectionInactive     () const override { return (contentSelectionInactive != 0) ? contentSelectionInactive : ContentSelection(); }
    uint32_t  ContentSelectionMulti        () const override { return (contentSelectionMulti    != 0) ? contentSelectionMulti    : ContentSelection(); }
    uint32_t  ContentSelectionInactiveEdge () const override { return contentSelectionInactiveEdge; }
    uint32_t  ContentHeaderDivider         () const override { return (contentHeaderDivider != 0) ? contentHeaderDivider : ContentEdge(); }
    uint32_t  MenuSeparator                () const override { return (menuSeparator != 0) ? menuSeparator : Divider(); }
    uint32_t  TabStripEdge                 () const override { return tabStripEdge; }
    uint32_t  StatusBackground             () const override { return (statusBg  != 0) ? statusBg  : panelBg; }
    uint32_t  ControlBackground            () const override { return (controlBg != 0) ? controlBg : dropdownBg; }
    uint32_t  TextViewBackground           () const override { return (textViewBg != 0) ? textViewBg : ContentBackground(); }
    uint32_t  HoverBackground              () const override { return navHover;           }
    uint32_t  MenuHover                    () const override { return (dropdownHover != 0) ? dropdownHover : navHover; }
    uint32_t  MenuHoverForeground          () const override { return (dropdownHover != 0 && dropdownHoverText  != 0) ? dropdownHoverText  : Foreground();      }
    uint32_t  MenuHoverForegroundMuted     () const override { return (dropdownHover != 0 && dropdownHoverAccel != 0) ? dropdownHoverAccel : ForegroundMuted(); }
    uint32_t  PressedBackground            () const override { return buttonPressed;      }
    uint32_t  SelectionBackground          () const override { return navHover;           }

    uint32_t  Foreground          () const override { return bodyText;           }
    uint32_t  ForegroundMuted     () const override { return dropdownAccel;      }
    uint32_t  ForegroundDisabled  () const override
    {
        // Half-alpha primary foreground -- no dedicated disabled-text knob;
        // keeps visual parity with the prior in-widget disable mask.
        return (bodyText & 0x00FFFFFFu) | 0x80000000u;
    }

    uint32_t  HeadingForeground   () const override { return (headingText != 0) ? headingText : titleText; }
    uint32_t  ErrorForeground     () const override { return errorText;          }

    const DiskInspectorColors * GetDiskInspectorColors () const override { return &diskInspector; }

    uint32_t  Accent              () const override { return link;               }
    uint32_t  FocusRing           () const override { return link;               }
    uint32_t  FocusAccent         () const override { return (focusAccent != 0) ? focusAccent : IDxuiTheme::FocusAccent(); }
    uint32_t  Border              () const override { return panelEdge;          }
    uint32_t  Divider             () const override { return buttonBorder;       }

    uint32_t  DockGap               () const override { return (dockGap != 0) ? dockGap : IDxuiTheme::DockGap(); }
    uint32_t  PaneBand              () const override { return (paneBand != 0) ? paneBand : IDxuiTheme::PaneBand(); }
    uint32_t  DockGuideBorder       () const override { return (dockGuideBorder != 0) ? dockGuideBorder : IDxuiTheme::DockGuideBorder(); }
    uint32_t  DockGuideFill         () const override { return (dockGuideFill != 0) ? dockGuideFill : IDxuiTheme::DockGuideFill(); }
    uint32_t  DockGuideButtonBorder () const override { return (dockGuideButtonBorder != 0) ? dockGuideButtonBorder : IDxuiTheme::DockGuideButtonBorder(); }
    uint32_t  DockGuideButtonFill   () const override { return (dockGuideButtonFill != 0) ? dockGuideButtonFill : IDxuiTheme::DockGuideButtonFill(); }
    uint32_t  DockGuideGlyph        () const override { return (dockGuideGlyph != 0) ? dockGuideGlyph : IDxuiTheme::DockGuideGlyph(); }
    uint32_t  DockGuideArrow        () const override { return (dockGuideArrow != 0) ? dockGuideArrow : IDxuiTheme::DockGuideArrow(); }
    uint32_t  DockPreview           () const override { return (dockPreview != 0) ? dockPreview : IDxuiTheme::DockPreview(); }

    uint32_t  ButtonIdle          () const override { return buttonIdle;         }
    uint32_t  ButtonHover         () const override { return buttonHover;        }
    uint32_t  ButtonPressed       () const override { return buttonPressed;      }
    uint32_t  ButtonBorder        () const override { return buttonBorder;       }
    uint32_t  ButtonText          () const override { return navItemText;        }

    uint32_t  CaptionBackground   () const override { return titleBarTop;        }
    uint32_t  CaptionForeground   () const override { return titleText;          }
    uint32_t  TitleBarTop         () const override { return titleBarTop;        }
    uint32_t  TitleBarBottom      () const override { return titleBarBottom;     }
    uint32_t  SystemButtonHover   () const override { return sysButtonHover;     }
    uint32_t  SystemButtonPressed () const override { return sysButtonPressed;   }
    uint32_t  SystemCloseHover    () const override { return sysButtonCloseHover; }
    uint32_t  SystemClosePressed  () const override { return sysButtonClosePressed; }

    uint32_t  TooltipBackground   () const override { return tooltipBg;          }
    uint32_t  TooltipBorder       () const override { return tooltipBorder;      }
    uint32_t  TooltipForeground   () const override { return tooltipText;        }

    // Typography. Faces and sizes are centralized here so widgets read
    // theme fonts instead of repeating literals. Icon-glyph faces (Segoe
    // MDL2 Assets / Symbol) stay at the use site -- they are not text.
    //  kBodyFace is Segoe UI, which File Explorer's list and tree still use;
    //  the rest of a modern window's text is in GetUiFace's face.
    static constexpr wchar_t       kBodyFace    [] = L"Segoe UI";
    static constexpr wchar_t       kVariableFace[] = L"Segoe UI Variable Text";

    //  Segoe UI Variable where Windows has it, as its own apps are set;
    //  Segoe UI where it does not.
    static const wchar_t *         GetUiFace ();

    //  White or black, whichever reads on `fill`: the check in a checked box
    //  and the dot in a selected radio button, on the accent color.
    static uint32_t                GetContrastingText (uint32_t fill);

    static constexpr wchar_t       kMonoFace    [] = L"Cascadia Mono";

    //  The system body face, drawn whatever face a theme puts in place of
    //  kBodyFace, and without a theme's text glow. For chrome that depicts
    //  hardware, such as a case's silk-screen. The renderer compares it by
    //  address, not by its text, so pass this constant itself rather than a
    //  copy of the string.
    static constexpr wchar_t       kSystemFace  [] = L"Segoe UI";

    static constexpr float         kBodySizeDip    = 13.0f;
    static constexpr float         kCaptionSizeDip = 12.0f;
    static constexpr float         kHeadingSizeDip = 14.0f;

    //  The corner radius for controls and interaction states: buttons, fields,
    //  hover and selection cards, focus rings. A static so a widget with no
    //  theme in reach reads the same number as one that has one, the way
    //  kBodyFace is read.
    static constexpr float         kCornerRadiusDip = 4.0f;

    //  The corner radius for surfaces that float over the window: menus,
    //  flyouts and tooltips. Twice the control radius, as WinUI's
    //  OverlayCornerRadius is, which makes a control-radius card inset by the
    //  difference sit exactly concentric inside one.
    static constexpr float         kOverlayCornerRadiusDip = 8.0f;

    DxuiFontHandle  BodyFont      () const override { return { GetUiFace(), kBodySizeDip,    DxuiFontWeight::Normal   }; }
    DxuiFontHandle  BodyBoldFont  () const override { return { GetUiFace(), kBodySizeDip,    DxuiFontWeight::SemiBold }; }
    DxuiFontHandle  CaptionFont   () const override { return { GetUiFace(), kCaptionSizeDip, DxuiFontWeight::Normal   }; }
    DxuiFontHandle  HeadingFont   () const override { return { GetUiFace(), kHeadingSizeDip, DxuiFontWeight::Normal   }; }
    DxuiFontHandle  MonospaceFont () const override { return { kMonoFace, kBodySizeDip,    DxuiFontWeight::Normal   }; }

    float  BodyLineHeightDip () const override { return 18.0f; }
    float  CornerRadiusDip   () const override { return kCornerRadiusDip; }
    float  FocusRingWidthDip () const override { return 2.0f;  }

    static DxuiTheme Dark()
    {
        DxuiTheme  theme = {};



        theme.titleBarTop               = 0xFF202225;
        theme.titleBarBottom            = 0xFF17181B;
        theme.titleText                 = 0xFFF0F0F0;
        theme.bodyText                  = 0xFFF0F0F0;
        theme.sysButtonIdle             = 0x00000000;
        theme.sysButtonHover            = 0x0FFFFFFF;
        theme.sysButtonPressed          = 0x0AFFFFFF;
        theme.sysButtonCloseHover       = 0xFFC42B1C;
        theme.sysButtonCloseHoverGlyph  = 0xFFFFFFFF;
        theme.sysButtonClosePressed     = 0xFFC42B1C;
        theme.navStrip                  = 0xFF2A2D32;
        theme.navHover                  = 0xFF3D6FB5;
        theme.navItemText               = 0xFFF0F0F0;
        theme.navStripHover             = 0xFF3D6FB5;
        theme.navHoverText              = 0xFFF0F0F0;
        theme.dropdownBg                = 0xFF26282C;
        theme.dropdownItemText          = 0xFFF0F0F0;
        theme.dropdownAccel             = 0xFFB8C0CA;
        theme.dropdownHover             = 0xFF3D6FB5;
        theme.dropdownHoverText         = 0xFFF0F0F0;
        theme.dropdownHoverAccel        = 0xFFB8C0CA;
        theme.dropdownBorder            = 0xFF3A3D42;
        theme.dropdownDivider           = 0xFF3A3D42;
        theme.link                      = 0xFF6FB8FF;
        theme.linkHover                 = 0xFFA8D2FF;
        theme.panelBg                   = 0xFF1E2024;
        theme.panelEdge                 = 0xFF3A3D42;
        theme.buttonIdle                = 0xFF323539;
        theme.buttonHover               = 0xFF45494F;
        theme.buttonPressed             = 0xFF23252A;
        theme.buttonBorder              = 0xFF55595F;
        theme.tooltipBg                 = 0xFF26282C;
        theme.tooltipBorder             = 0xFF131416;
        theme.tooltipText               = 0xFFF0F0F0;
        theme.errorText                     = 0xFFFF6666;
        theme.resultText                = 0xFF4EC9E0;
        theme.diskInspector                 = DiskInspectorColors::MakeDark();
        return theme;
    }


    static DxuiTheme Light()
    {
        DxuiTheme  theme = {};



        theme.titleBarTop               = 0xFFF3F3F3;
        theme.titleBarBottom            = 0xFFE6E6E6;
        theme.titleText                 = 0xFF1A1A1A;
        theme.bodyText                  = 0xFF1A1A1A;
        theme.sysButtonIdle             = 0x00000000;
        theme.sysButtonHover            = 0x14000000;
        theme.sysButtonPressed          = 0x0A000000;
        theme.sysButtonCloseHover       = 0xFFC42B1C;
        theme.sysButtonCloseHoverGlyph  = 0xFFFFFFFF;
        theme.sysButtonClosePressed     = 0xFFC42B1C;
        theme.navStrip                  = 0xFFEAEAEA;
        theme.navHover                  = 0xFFCFE2FF;
        theme.navItemText               = 0xFF1A1A1A;
        theme.navStripHover             = 0xFFCFE2FF;
        theme.navHoverText              = 0xFF1A1A1A;
        theme.dropdownBg                = 0xFFFBFBFB;
        theme.dropdownItemText          = 0xFF1A1A1A;
        theme.dropdownAccel             = 0xFF606060;
        theme.dropdownHover             = 0xFFCFE2FF;
        theme.dropdownHoverText         = 0xFF1A1A1A;
        theme.dropdownHoverAccel        = 0xFF606060;
        theme.dropdownBorder            = 0xFFC8C8C8;
        theme.dropdownDivider           = 0xFFE0E0E0;
        theme.link                      = 0xFF1A6FD0;
        theme.linkHover                 = 0xFF0A4FA0;
        theme.panelBg                   = 0xFFF6F6F6;
        theme.panelEdge                 = 0xFFC8C8C8;
        theme.buttonIdle                = 0xFFE0E0E0;
        theme.buttonHover               = 0xFFD0D0D0;
        theme.buttonPressed             = 0xFFC0C0C0;
        theme.buttonBorder              = 0xFFB0B0B0;
        theme.tooltipBg                 = 0xFFEEEEEE;
        theme.tooltipBorder             = 0xFF777777;
        theme.tooltipText               = 0xFF1A1A1A;
        theme.errorText                     = 0xFFC02020;
        theme.resultText                = 0xFF00727D;
        theme.diskInspector                 = DiskInspectorColors::MakeLight();
        return theme;
    }
};
