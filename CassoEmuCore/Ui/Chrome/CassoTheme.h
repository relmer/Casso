#pragma once

#include "Pch.h"





struct ChromeVisualState
{
    UINT     dpi        = 96;
    int64_t  nowMs      = 0;
    int      frameIndex = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoTheme
//
//  Casso's theme: the generic Dxui-rendered tokens come from DxuiTheme;
//  CassoTheme adds the app-specific bits Dxui has no concept of -- the
//  drive widgets and their LEDs -- plus the preset
//  palettes (Skeuomorphic / DarkModern / RetroTerminal / Phosphor). WCAG color math
//  lives in Dxui/Theme/DxuiColor.h; widgets derive accessible tints there.
//
//  Each preset's tooltip is no brighter than the window it shows over: its
//  fill is the panel color, and its border that fill at half the
//  brightness, each channel halved.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoTheme : public DxuiTheme
{
    // The face drawn for text that specifies DxuiTheme::kBodyFace.
    enum class BodyFace
    {
        System,
        Vt323,
    };

    // Whether the drives are the flat 2D widgets. False means the theme shows
    // them only as 3D objects in the desk scene, so it cannot be shown without
    // the scene (see MakeByName's fallback). The drive-bar thickness contracts
    // with this flag via EmulatorShell's theme listener so the emulator pixel
    // grid is preserved across theme swaps.
    bool      compactDrives  = false;

    uint32_t  driveLabel = 0;
    uint32_t  ledIdle    = 0;
    uint32_t  ledPresent = 0;
    uint32_t  ledActive  = 0;
    uint32_t  ledHalo    = 0;

    // The green monitor's color at full brightness, so the emulated screen
    // matches the theme's green; 0 is pure green.
    uint32_t  greenMonitor = 0;

    // Typography. A replacement face is drawn at bodyFaceScale times the
    // requested size, so a face with a small x-height reads at the size the
    // layout was built for. A nonzero textGlowAlpha draws a halo of each
    // string's color around it, textGlowRadiusEm of the font size wide.
    // monochromeGlyphs draws color-font glyphs, such as emoji, in the text
    // color.
    BodyFace  bodyFace         = BodyFace::System;
    float     bodyFaceScale    = 1.0f;
    uint8_t   textGlowAlpha    = 0;
    float     textGlowRadiusEm = 0.0f;
    bool      monochromeGlyphs = false;

    DxuiTypographySpec  GetTypography () const override;

    static CassoTheme MakeSkeuomorphic()
    {
        CassoTheme  theme = {};



        theme.titleBarTop         = 0xFF102A44;
        theme.titleBarBottom      = 0xFF071827;
        theme.titleText           = 0xFFE8EEF4;
        theme.bodyText            = 0xFFF3EAD7;
        // Caption-button overlays match the authoritative Fluent
        // dark-mode spec from microsoft/microsoft-ui-xaml
        // (Common_themeresources_any.xaml -> SubtleFillColor*) and
        // microsoft/terminal (MinMaxCloseControl.xaml -> CloseButtonColor):
        //   * idle is fully transparent so the title-bar gradient
        //     reads through
        //   * hover uses SubtleFillColorSecondary (0x0FFFFFFF) and
        //     pressed uses SubtleFillColorTertiary (0x0AFFFFFF) for
        //     min and max
        //   * close hover and close pressed both use the documented
        //     Windows red (0xFFC42B1C) -- Microsoft's WinUI close
        //     button does NOT darken on press, the same red is
        //     reused; the glyph flips to opaque white in both states
        //     so the X reads against the red fill
        theme.sysButtonIdle          = 0x00000000;
        theme.sysButtonHover         = 0x0FFFFFFF;
        theme.sysButtonPressed       = 0x0AFFFFFF;
        theme.sysButtonCloseHover       = 0xFFC42B1C;
        theme.sysButtonCloseHoverGlyph  = 0xFFFFFFFF;
        theme.sysButtonClosePressed     = 0xFFC42B1C;
        theme.navStrip            = 0xFF182536;
        theme.navHover            = 0xFF2D4058;
        theme.navItemText         = 0xFFE8EEF4;
        theme.navStripHover       = 0xFF2D4058;
        theme.navHoverText        = 0xFFE8EEF4;
        theme.dropdownBg          = 0xFF202A35;
        theme.dropdownItemText    = 0xFFF3EAD7;
        theme.dropdownAccel       = 0xFFB8C0CA;
        theme.dropdownHover       = 0xFF34475F;
        theme.dropdownHoverText   = 0xFFF3EAD7;
        theme.dropdownHoverAccel  = 0xFFB8C0CA;
        theme.dropdownBorder      = 0xFF334050;
        theme.dropdownDivider     = 0xFF334050;
        theme.driveLabel          = 0xFFE6E2D8;
        // The 2D activity rails in a periwinkle between the link blue and the
        // slate buttons. The 3D drives' lamps are red in the models.
        theme.ledIdle             = 0xFF0B0E22;
        theme.ledPresent          = 0xFF0B0E22;
        theme.ledActive           = 0xFF8F95FF;
        theme.ledHalo             = 0x608F95FF;
        theme.link                = 0xFF6FB8FF;
        theme.linkHover           = 0xFFB7DFFF;
        theme.panelBg             = 0xFF1A2230;
        theme.statusBg            = 0xFF1D2533;   // a step above the panels, as Explorer's
        theme.panelEdge           = 0xFF334050;
        theme.buttonIdle          = 0xFF2D3F58;
        theme.buttonHover         = 0xFF3D547A;
        theme.buttonPressed       = 0xFF1F2C40;
        theme.buttonBorder        = 0xFF4A5F80;
        theme.tooltipBg           = 0xFF222A38;
        theme.tooltipBorder       = 0xFF11151C;
        theme.tooltipText         = 0xFFE8EEF4;
        theme.errorText           = 0xFFFF6B6B;
        theme.resultText          = 0xFF4EC9E0;
        theme.changedText         = 0xFFFF4545;
        theme.romText             = 0xFF7FB2E5;
        theme.ioText              = 0xFF808080;
        theme.diskInspector       = DiskInspectorColors::MakeDark();
        return theme;
    }


    static CassoTheme MakeDarkModern()
    {
        CassoTheme  theme = {};



        // Win11-style flat dark: graphite gradient, near-pure-white
        // labels, cool blue accent for hover/highlight, blue LEDs.
        theme.compactDrives                 = true;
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
        theme.driveLabel                = 0xFFE6E2D8;
        theme.ledIdle                   = 0xFF06121A;
        theme.ledPresent                = 0xFF06121A;
        theme.ledActive                 = 0xFF3DA1FF;
        theme.ledHalo                   = 0x603DA1FF;
        theme.link                      = 0xFF6FB8FF;
        theme.linkHover                 = 0xFFA8D2FF;
        theme.panelBg                   = 0xFF1E2024;
        theme.statusBg                  = 0xFF212327;   // a step above the panels, as Explorer's
        theme.panelEdge                 = 0xFF3A3D42;
        theme.buttonIdle                = 0xFF323539;
        theme.buttonHover               = 0xFF45494F;
        theme.buttonPressed             = 0xFF23252A;
        theme.buttonBorder              = 0xFF55595F;
        theme.tooltipBg                 = 0xFF26282C;
        theme.tooltipBorder             = 0xFF131416;
        theme.tooltipText               = 0xFFF0F0F0;
        theme.errorText                 = 0xFFFF6B6B;
        theme.resultText                = 0xFF4EC9E0;
        theme.changedText               = 0xFFFF9F9D;
        theme.romText                   = 0xFF7FB2E5;
        theme.ioText                    = 0xFF909090;
        theme.diskInspector             = DiskInspectorColors::MakeDark();
        return theme;
    }


    static CassoTheme MakeRetroTerminal()
    {
        CassoTheme  theme = {};



        // P1 phosphor on near-black: deep green-black panels with
        // bright phosphor-green labels and LEDs to evoke a CRT cabinet.
        theme.compactDrives                 = true;
        theme.titleBarTop               = 0xFF16381E;
        theme.titleBarBottom            = 0xFF0A1F0E;
        theme.titleText                 = 0xFFB7FCB9;
        theme.bodyText                  = 0xFFB7FCB9;
        theme.sysButtonIdle             = 0x00000000;
        theme.sysButtonHover            = 0x14B7FCB9;
        theme.sysButtonPressed          = 0x0AB7FCB9;
        theme.sysButtonCloseHover       = 0xFFC42B1C;
        theme.sysButtonCloseHoverGlyph  = 0xFFFFFFFF;
        theme.sysButtonClosePressed     = 0xFFC42B1C;
        theme.navStrip                  = 0xFF102714;
        theme.navHover                  = 0xFF1F4A28;
        theme.navItemText               = 0xFFB7FCB9;
        theme.navStripHover             = 0xFF1F4A28;
        theme.navHoverText              = 0xFFB7FCB9;
        theme.dropdownBg                = 0xFF12301A;
        theme.dropdownItemText          = 0xFFB7FCB9;
        theme.dropdownAccel             = 0xFF6DA875;
        theme.dropdownHover             = 0xFF1F4A28;
        theme.dropdownHoverText         = 0xFFB7FCB9;
        theme.dropdownHoverAccel        = 0xFF6DA875;
        theme.dropdownBorder            = 0xFF2A5C30;
        theme.dropdownDivider           = 0xFF2A5C30;
        theme.driveLabel                = 0xFFB7FCB9;
        theme.ledIdle                   = 0xFF071907;
        theme.ledPresent                = 0xFF071907;
        theme.ledActive                 = 0xFF2BFF6A;
        theme.ledHalo                   = 0x602BFF6A;
        theme.link                      = 0xFF8AFF8A;
        theme.linkHover                 = 0xFFB7FCB9;
        theme.panelBg                   = 0xFF0E2612;
        theme.statusBg                  = 0xFF112915;   // a step above the panels, as Explorer's
        theme.panelEdge                 = 0xFF2A5C30;
        theme.buttonIdle                = 0xFF1A3F22;
        theme.buttonHover               = 0xFF286036;
        theme.buttonPressed             = 0xFF0F2814;
        theme.buttonBorder              = 0xFF3A7548;
        theme.tooltipBg                 = 0xFF162E1A;
        theme.tooltipBorder             = 0xFF0B170D;
        theme.tooltipText               = 0xFFB7FCB9;
        theme.errorText                 = 0xFFFF6B6B;
        theme.resultText                = 0xFFFFC857;
        theme.changedText               = 0xFFFF9F9D;
        theme.romText                   = 0xFF7FD8E5;
        theme.ioText                    = 0xFF6DA875;
        theme.diskInspector                 = DiskInspectorColors::MakeDark();
        theme.diskInspector.sync            = 0xFF24503A;
        theme.diskInspector.nothingRecorded = 0xFF0A1C0E;
        theme.diskInspector.mapFree         = 0xFF16301C;
        theme.diskInspector.timingNominal   = 0xFF2E5038;
        theme.diskInspector.pendingPattern  = 0xFF1E4028;
        return theme;
    }


    static CassoTheme MakePhosphor()
    {
        CassoTheme  theme = {};



        // A P1 monochrome terminal: black glass, and green only where the
        // beam lights something. The palette is three intensities: dim,
        // normal and bright. A highlight is inverse video rather than a
        // darker shade of green.
        constexpr uint32_t  kGlass  = 0xFF050605;
        constexpr uint32_t  kRule   = 0xFF1A3A22;
        constexpr uint32_t  kDim    = 0xFF2E7A44;
        constexpr uint32_t  kNormal = 0xFF5CE07A;
        constexpr uint32_t  kBright = 0xFFB8FFC8;
        constexpr uint32_t  kWash   = 0xFF12301C;

        theme.compactDrives             = true;
        theme.bodyFace                  = BodyFace::Vt323;
        theme.bodyFaceScale             = 1.35f;
        theme.textGlowAlpha             = 0x10;
        theme.textGlowRadiusEm          = 0.08f;
        theme.monochromeGlyphs          = true;
        theme.titleBarTop               = kGlass;
        theme.titleBarBottom            = kGlass;
        theme.titleText                 = kBright;
        theme.bodyText                  = kNormal;
        theme.sysButtonIdle             = 0x00000000;
        theme.sysButtonHover            = kWash;
        theme.sysButtonPressed          = kRule;
        theme.sysButtonCloseHover       = kNormal;
        theme.sysButtonCloseHoverGlyph  = kGlass;
        theme.sysButtonClosePressed     = kDim;
        theme.navStrip                  = kGlass;
        theme.navHover                  = kWash;
        theme.navItemText               = kNormal;
        theme.navStripHover             = kNormal;
        theme.navHoverText              = kGlass;
        theme.dropdownBg                = kGlass;
        theme.dropdownItemText          = kNormal;
        theme.dropdownAccel             = kDim;
        theme.dropdownHover             = kNormal;
        theme.dropdownHoverText         = kGlass;
        theme.dropdownHoverAccel        = kGlass;
        theme.dropdownBorder            = kDim;
        theme.dropdownDivider           = kRule;
        theme.driveLabel                = kBright;
        theme.ledIdle                   = 0xFF061006;
        theme.ledPresent                = 0xFF061006;
        theme.ledActive                 = 0xFF33FF66;
        theme.ledHalo                   = 0x6033FF66;
        theme.link                      = 0xFF8CFFA6;
        theme.linkHover                 = kBright;
        theme.panelBg                   = kGlass;
        theme.panelEdge                 = kRule;
        theme.buttonIdle                = 0xFF0B140D;
        theme.buttonHover               = kWash;
        theme.buttonPressed             = kGlass;
        theme.buttonBorder              = kDim;
        theme.tooltipBg                 = kGlass;
        theme.tooltipBorder             = kDim;
        theme.tooltipText               = kNormal;
        theme.errorText                 = 0xFFFF6B6B;

        // The focused pane is outlined in the bright green, not the lavender
        // a green accent on green-black would otherwise get: a monochrome
        // terminal has no other hue to show it in.
        theme.focusAccent               = kBright;
        theme.greenMonitor              = kNormal;
        theme.diskInspector = MakePhosphorInspector (kRule, kDim, kNormal, kBright, kWash);
        return theme;
    }


    //  The disk inspector on the monochrome terminal: the kinds are greens,
    //  plus olive and teal so that every pair of kinds differs visibly. Only
    //  an error is red, as the theme's error text is.
    static DiskInspectorColors MakePhosphorInspector (uint32_t rule, uint32_t dim, uint32_t normal, uint32_t bright, uint32_t wash)
    {
        constexpr uint32_t  kFaint  = 0xFF0F2A17;
        constexpr uint32_t  kMid    = 0xFF3FA85C;
        constexpr uint32_t  kHigh   = 0xFF8CF0A0;
        constexpr uint32_t  kError  = 0xFFFF6B6B;

        DiskInspectorColors  c;



        c.sync             = 0xFF285412;
        c.addressMark      = 0xFF68DF68;
        c.addressField     = 0xFF3A7E78;
        c.dataMark         = 0xFF33C1AA;
        c.dataField        = 0xFF209748;
        c.failedChecksum   = kError;
        c.other            = 0xFF87871D;
        c.noise            = 0xFFD4D435;
        c.randomBits       = 0xFFC7E5E3;
        c.nothingRecorded  = 0xFF0A140C;

        c.sectorGood       = normal;
        c.sectorBad        = kError;
        c.sectorNotChecked = kMid;
        c.sectorNoData     = kHigh;
        c.sectorUnverified = 0xFFD4D435;

        c.mapFree          = wash;
        c.mapBoot          = 0xFF46D8CC;
        c.mapVolumeHeader  = 0xFFF1F1BC;
        c.mapDirectory     = 0xFF89E689;
        c.mapUnusedCatalog = 0xFF4D4D19;
        c.mapBitmap        = 0xFFB9B927;
        c.mapSubdirectory  = 0xFF20978E;
        c.mapIndex         = 0xFFCAE2E0;
        c.mapFileData      = 0xFF1E7140;
        c.mapBadBlocks     = 0xFF7A2A2A;
        c.mapUnowned       = 0xFF7B7B28;
        c.mapOwnedFree     = 0xFFE0A030;
        c.mapCrossLinked   = kError;

        c.timingFast       = bright;
        c.timingNominal    = 0xFF2E5038;
        c.timingSlow       = kFaint;

        c.pendingEdit      = bright;
        c.difference       = kHigh;
        c.damaged          = 0xFF3A1414;
        c.damageHatch      = kError;
        c.pendingPattern   = rule;
        c.headIdle         = dim;
        c.headReading      = normal;
        c.headWriting      = kError;
        c.headScanning     = bright;
        c.selection        = bright;
        c.findHit          = kHigh;

        return c;
    }


    static CassoTheme MakeByName (const std::string & name)
    {
        if (name == "DarkModern")
        {
            return MakeDarkModern();
        }

        if (name == "RetroTerminal")
        {
            return MakeRetroTerminal();
        }

        if (name == "Phosphor")
        {
            return MakePhosphor();
        }

        return MakeSkeuomorphic();
    }


    // The theme to show when the 3D desk scene may be unavailable. A theme
    // whose drives exist only in the scene would show no drives at all without
    // it, so Dark Modern stands in. The user's chosen theme is not changed,
    // so a launch where the scene loads shows it again.
    static CassoTheme MakeByName (const std::string & name, bool isDeskSceneAvailable)
    {
        CassoTheme  theme = MakeByName (name);



        if (!theme.compactDrives && !isDeskSceneAvailable)
        {
            theme = MakeDarkModern();
        }

        return theme;
    }
};