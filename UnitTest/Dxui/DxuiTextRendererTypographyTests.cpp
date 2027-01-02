#include "Pch.h"

#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextRendererTypographyTests
//
//  A window's typography is found from the window or the nearest window that
//  owns it, so a popup or a floating window draws in the typography of the
//  window that owns it, and every other window in the process default.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiTextRendererTypographyTests)
{
public:

    //  A hidden window, for its handle and its owner.
    static HWND  CreateHiddenWindow (HWND owner)
    {
        return CreateWindowExW (0, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, GetModuleHandleW (nullptr), nullptr);
    }



    TEST_METHOD (AWindowAndTheWindowsItOwnsUseItsTypography)
    {
        DxuiTextRenderer::Typography  typography;
        HWND                          owner    = nullptr;
        HWND                          owned    = nullptr;
        HWND                          stranger = nullptr;



        DxuiResetUiThreadIdForTest();

        owner    = CreateHiddenWindow (nullptr);
        owned    = CreateHiddenWindow (owner);
        stranger = CreateHiddenWindow (nullptr);

        Assert::IsNotNull (owner);
        Assert::IsNotNull (owned);
        Assert::IsNotNull (stranger);

        DxuiTextRenderer::SetTextGlow      (typography, 0x20, 0.1f);
        DxuiTextRenderer::AttachTypography (owner, &typography);

        Assert::IsTrue (&DxuiTextRenderer::FindTypography (owner)    == &typography,                              L"the window's");
        Assert::IsTrue (&DxuiTextRenderer::FindTypography (owned)    == &typography,                              L"a window it owns finds its owner's");
        Assert::IsTrue (&DxuiTextRenderer::FindTypography (stranger) == &DxuiTextRenderer::GetDefaultTypography(), L"any other window, the process default");
        Assert::IsTrue (&DxuiTextRenderer::FindTypography (nullptr)  == &DxuiTextRenderer::GetDefaultTypography(), L"no window, the process default");

        DxuiTextRenderer::AttachTypography (owner, nullptr);

        Assert::IsTrue (&DxuiTextRenderer::FindTypography (owned) == &DxuiTextRenderer::GetDefaultTypography(), L"detached, the process default again");

        DestroyWindow (owned);
        DestroyWindow (owner);
        DestroyWindow (stranger);
    }



    //  A host given a theme takes the theme's glow and glyph color, and a
    //  following theme in the system face clears them. No window is created:
    //  a host without one keeps the typography to attach when it has one.
    TEST_METHOD (AHostTakesItsThemesTypography)
    {
        constexpr uint8_t  kGlowAlpha    = 0x20;
        constexpr float    kGlowRadiusEm = 0.1f;
        RECT               bounds        = { 0, 0, 640, 480 };
        DxuiHwndSource     host (bounds, 6.0f, std::make_unique<DxuiPanel>());
        MockDxuiTheme      glowing;
        MockDxuiTheme      plain;



        DxuiResetUiThreadIdForTest();

        glowing.typography.glowAlpha        = kGlowAlpha;
        glowing.typography.glowRadiusEm     = kGlowRadiusEm;
        glowing.typography.monochromeGlyphs = true;

        host.SetTheme (&glowing);

        Assert::AreEqual (kGlowAlpha,    host.GetTypography().glowAlpha,    L"the theme's glow");
        Assert::AreEqual (kGlowRadiusEm, host.GetTypography().glowRadiusEm, L"and its radius");
        Assert::IsTrue   (host.GetTypography().monochromeGlyphs,            L"and its monochrome glyphs");
        Assert::IsNull   (host.GetTypography().bodyFaceFonts.Get(),         L"no font bytes, so the system face");
        Assert::AreEqual (kGlowAlpha,    DxuiTextRenderer::GetDefaultTypography().glowAlpha, L"the static measures, which have no window, use it too");

        host.SetTheme (&plain);

        Assert::AreEqual ((uint8_t) 0, host.GetTypography().glowAlpha,    L"the system face's theme has no glow");
        Assert::AreEqual (0.0f,        host.GetTypography().glowRadiusEm);
        Assert::IsFalse  (host.GetTypography().monochromeGlyphs,          L"nor monochrome glyphs");
        Assert::AreEqual ((uint8_t) 0, DxuiTextRenderer::GetDefaultTypography().glowAlpha);
    }
};
