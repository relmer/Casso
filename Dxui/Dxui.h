#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Dxui — public umbrella header.
//
//  This is the single public chokepoint for Dxui's system-header surface.
//  Consumers include this header (typically from their own Pch.h) and no other
//  Dxui header; scripts/CheckStyle.ps1 rejects a direct include from outside
//  Dxui/. It brings the DirectX / Direct2D / DirectWrite / DCOMP / WIC headers
//  the public headers use, so consumers need not include those either.
//
//  THREADING: Dxui is UI-thread-only. All public Dxui APIs must be called on
//  the host window message-pump thread. The DXUI_ASSERT_UI_THREAD() macro
//  below is intended for use at the top of public Dxui entry points to catch
//  cross-thread misuse in debug builds.
//
////////////////////////////////////////////////////////////////////////////////

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <d3d11_4.h>
#include <d2d1_3.h>
#include <d2d1helper.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <wincodec.h>
#include <dwmapi.h>
#include <ole2.h>
#include <oleidl.h>

#include <wrl/client.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>





#if defined(_DEBUG)
    #ifndef DXUI_ASSERT_UI_THREAD
        #define DXUI_ASSERT_UI_THREAD() DxuiAssertUiThread()
    #endif
#else
    #ifndef DXUI_ASSERT_UI_THREAD
        #define DXUI_ASSERT_UI_THREAD() ((void) 0)
    #endif
#endif





////////////////////////////////////////////////////////////////////////////////
//
//  Public Dxui headers (umbrella re-exports).
//
//  Listed alphabetically by subfolder. Consumers get the entire public
//  Dxui surface just by including this umbrella (typically via their
//  own Pch.h).
//
////////////////////////////////////////////////////////////////////////////////

#include "Core/DxuiAnimation.h"
#include "Core/DxuiCommand.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/DxuiPaneMetrics.h"
#include "Core/DxuiEvents.h"
#include "Core/DxuiHitTester.h"
#include "Core/DxuiInput.h"
#include "Core/DxuiInputState.h"
#include "Core/DxuiDisplay.h"
#include "Core/DxuiThread.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiTip.h"
#include "Core/IDxuiLayout.h"
#include "Core/IDxuiViewportInputSink.h"
#include "Core/DxuiAbsoluteLayout.h"
#include "Core/DxuiDockLayout.h"
#include "Core/DxuiLayoutBand.h"
#include "Core/DxuiFormLayout.h"
#include "Core/DxuiGridLayout.h"
#include "Core/DxuiStackLayout.h"
#include "Core/DxuiPanel.h"
#include "Core/DxuiMagnifiedRow.h"
#include "Core/DxuiPanZoom.h"
#include "Core/DxuiViewport.h"
#include "Core/DxuiFocusManager.h"
#include "Core/DxuiKeyMap.h"
#include "Core/DxuiFocusRing.h"
#include "Core/DxuiRovingFocus.h"
#include "Core/DxuiPointerPath.h"
#include "Core/DxuiWindowSizeMath.h"
#include "Core/DxuiUnicodeSymbols.h"
#include "Core/DxuiFrameRate.h"
#include "Core/DxuiSystemSettings.h"
#include "Core/DxuiTextElide.h"
#include "Core/DxuiRectMorph.h"
#include "Core/DxuiWrapCache.h"
#include "Core/DxuiSlide.h"
#include "Core/DxuiClipboard.h"
#include "Core/DxuiDockDropZones.h"
#include "Core/DxuiDockGuide.h"
#include "Core/DxuiIconImage.h"
#include "Core/DxuiPaneLayout.h"
#include "Core/DxuiStandardCommand.h"
#include "Core/DxuiWindowFrame.h"
#include "Core/WindowTrace.h"

// ComPtr alias needed by Render/* headers below. Defined in the
// umbrella so any consumer including Dxui.h (typically via their
// own Pch.h) gets the alias before the Render headers are parsed,
// regardless of whether the consumer's Pch also defines one later.
#ifndef DXUI_COMPTR_ALIAS_DEFINED
#define DXUI_COMPTR_ALIAS_DEFINED
template <typename T>
using ComPtr = Microsoft::WRL::ComPtr<T>;
#endif

#include "Render/DxuiStroke.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Render/DxuiCoverageRaster.h"
#include "Render/DxuiPainter.h"
#include "Render/DxuiTextRenderer.h"
#include "Render/DxuiRoundedOutline.h"
#include "Render/Dxui3DRenderer.h"
#include "Render/DxuiShadow.h"
#include "Render/DxuiSvgPath.h"
#include "Render/DxuiVectorIcon.h"
#include "Theme/DxuiDwm.h"
#include "Theme/DxuiWindowsThemeColors.h"
#include "Theme/IDxuiTheme.h"
#include "Theme/DxuiColor.h"
#include "Theme/DxuiTheme.h"
#include "Theme/DxuiLightTheme.h"
#include "Theme/DxuiDarkTheme.h"
#include "Theme/DxuiRowLook.h"
#include "Widgets/DxuiAccessKeys.h"
#include "Widgets/DxuiButton.h"
#include "Widgets/DxuiCheckbox.h"
#include "Widgets/DxuiCalendar.h"
#include "Widgets/DxuiComboBox.h"
#include "Widgets/DxuiContextMenu.h"
#include "Widgets/DxuiDivider.h"
#include "Widgets/DxuiLabel.h"
#include "Widgets/DxuiListView.h"
#include "Widgets/DxuiEditableGrid.h"
#include "Widgets/DxuiMenuBar.h"
#include "Widgets/DxuiModalScrim.h"
#include "Widgets/DxuiPopupMenu.h"
#include "Widgets/DxuiRadio.h"
#include "Widgets/DxuiSearchBox.h"
#include "Widgets/DxuiShimmer.h"
#include "Widgets/DxuiSlider.h"
#include "Widgets/DxuiTabDragModel.h"
#include "Widgets/DxuiReorderStack.h"
#include "Widgets/DxuiTabDragVisual.h"
#include "Widgets/DxuiZoomControl.h"
#include "Widgets/DxuiZoomPopup.h"
#include "Widgets/DxuiSegmentedControl.h"
#include "Widgets/DxuiTabStrip.h"
#include "Widgets/DxuiTextInput.h"
#include "Widgets/DxuiIpv4Input.h"
#include "Widgets/DxuiToggle.h"
#include "Widgets/DxuiToolbarLabelPlan.h"
#include "Widgets/DxuiToolbar.h"
#include "Widgets/DxuiTooltip.h"
#include "Widgets/DxuiTipService.h"
#include "Widgets/DxuiTreeView.h"
#include "Widgets/DxuiSplitter.h"
#include "Widgets/DxuiStatusBar.h"
#include "Widgets/DxuiFramebufferView.h"
#include "Widgets/DxuiAddressBar.h"
#include "Widgets/DxuiFieldError.h"
#include "Widgets/DxuiHexView.h"
#include "Widgets/HexView/DxuiHexViewLink.h"
#include "Widgets/DxuiInPlaceTip.h"
#include "Widgets/DxuiSelectableText.h"
#include "Widgets/DxuiSuggestionList.h"
#include "Widgets/DxuiTextLayout.h"
#include "Widgets/DxuiPictureMap.h"
#include "Widgets/IDxuiTextPictureHost.h"
#include "Widgets/DxuiTextPictures.h"
#include "Widgets/DxuiTextView.h"
#include "Widgets/DxuiToolbarEditBox.h"
#include "Widgets/DxuiScrollbar.h"
#include "Widgets/DxuiScrollPanel.h"
#include "Widgets/DxuiCustomVisual.h"
#include "Widgets/DxuiSurface.h"
#include "Widgets/DxuiShadowedText.h"
#include "Widgets/DxuiInfoTip.h"
#include "Widgets/DxuiIconButton.h"
#include "Widgets/DxuiColorFade.h"
#include "Widgets/DxuiGlow.h"
#include "Widgets/DxuiStatusDot.h"
#include "Widgets/DxuiWarningBadge.h"
#include "Widgets/DxuiSeverityBadge.h"
#include "Widgets/DxuiInfoBar.h"
#include "Widgets/DxuiTimedInfoBar.h"
#include "Widgets/DxuiNoticeStack.h"
#include "Widgets/DxuiHudNotice.h"
#include "Widgets/DxuiOrbitControl.h"
#include "Widgets/DxuiDockPanes.h"
#include "Widgets/DxuiDockSite.h"
#include "Widgets/DxuiMarquee.h"
#include "Widgets/DxuiPaneFrame.h"
#include "Widgets/DxuiTabGroup.h"
#include "Widgets/IDxuiFindTarget.h"
#include "Widgets/DxuiTextFind.h"
#include "Widgets/IDxuiImageStripSource.h"
#include "Widgets/DxuiImageStrip.h"
#include "Widgets/DxuiProgressBar.h"
#include "Widgets/DxuiStripChart.h"
#include "Widgets/DxuiHeatMap.h"
#include "Widgets/DxuiWalkthrough.h"
#include "Window/DxuiDragDropTarget.h"
#include "Window/DxuiDragOverlay.h"
#include "Window/DxuiDragDropSource.h"
#include "Window/DxuiDragRegion.h"
#include "Window/DxuiFramePacer.h"
#include "Window/DxuiCaptionBar.h"
#include "Window/DxuiSystemButton.h"
#include "Window/IDxuiHostClient.h"
#include "Window/DxuiHwndSource.h"
#include "Window/DxuiPopupHost.h"
#include "Window/IDxuiDialogHost.h"
#include "Window/DxuiDialogController.h"
#include "Window/DxuiWindow.h"
#include "Window/DxuiDialogWindow.h"
#include "Window/DxuiPropertyPage.h"
#include "Window/DxuiPropertySheet.h"
#include "Window/DxuiWizardPage.h"
#include "Window/DxuiWizard.h"
#include "Window/DxuiRenderTarget.h"
#include "Window/DxuiButtonRow.h"
#include "Window/DxuiMessageBox.h"
#include "Window/DxuiCaptionDragTracker.h"
#include "Window/DxuiDockedWindow.h"
#include "Window/DxuiToolbarWindow.h"
#include "Widgets/DxuiToolbarDock.h"
#include "Widgets/DxuiToolbarBands.h"
#include "Widgets/DxuiToolbarDropPreview.h"
#include "Window/DxuiToolbarDockGroup.h"
#include "Window/IDxuiToolbarDragSite.h"
#include "Window/DxuiToolbarDragSession.h"
#include "Window/DxuiToolbarHost.h"
