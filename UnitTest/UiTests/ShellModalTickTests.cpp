#include "Pch.h"

#include "Shell/Components/ShellRenderer.h"
#include "Shell/EmulatorShell.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellModalTickTests
//
//  Frames drawn while a modal dialog runs its message loop. A message queued
//  before the window exists opens its dialog before the renderer and the
//  machine do.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShellModalTickTests)
{
public:

    TEST_METHOD (ModalLoopTick_BeforeSetup_DrawsNothing)
    {
        constexpr float                 kMarker  = 1234.0f;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        IDxuiHostClient               & client   = *shell;
        D3DRenderer                   & renderer = shell->GetRenderer().GetD3D();
        CrtParams                       params   = renderer.GetCrtParams();
        float                           outputW  = 0.0f;



        //  Each frame replaces the renderer's CRT parameters.
        params.outputW = kMarker;
        renderer.SetCrtParams (params);

        client.OnModalLoopTick();

        outputW = renderer.GetCrtParams().outputW;
        Assert::AreEqual (kMarker, outputW);
    }


    //  Nothing is drawn in a minimized window, so a redraw that is due stays
    //  due. The message loop waits only after a pass that presents nothing.
    TEST_METHOD (AMinimizedWindow_PresentsNothingUntilItIsBack)
    {
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        ShellRenderer                 & renderer = shell->GetRenderer();



        renderer.GetD3D().MarkRedrawNeeded();
        Assert::IsTrue  (renderer.IsPresentDue (false, false), L"a redraw is due");
        Assert::IsFalse (renderer.IsPresentDue (true,  false));
        Assert::IsFalse (renderer.IsPresentDue (true,  true));

        renderer.GetUiFramebuffer().assign (1, 0);
        renderer.PublishFramebuffer();

        Assert::IsFalse (renderer.TakePublishedFrame (true));
        Assert::IsTrue  (renderer.TakePublishedFrame (false), L"the frame is drawn when the window is back");
        Assert::IsFalse (renderer.TakePublishedFrame (false));
    }
};
