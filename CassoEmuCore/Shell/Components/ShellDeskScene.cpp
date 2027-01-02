#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Layout/DriveLabel.h"
#include "Shell/TextInterlaceSwitch.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Shell/EmulatorShell.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellWindow.h"
#include "Capture/ScreenshotMetadata.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Layout/DriveLabel.h"
#include "Config/UserConfigStore.h"
#include "Ui/Settings/SettingsJson.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/ThemeManager.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/EmulatorShellInternal.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/PrinterPanel.h"
#include "Core/PathResolver.h"
#include "Version.h"
#include "BuildInfo.h"
#include "resource.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/FramePacing.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Layout/DriveLamp.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Render/SceneCamera.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Core/Prng.h"
#include "Config/DiskSettings.h"
#include "Core/UnicodeSymbols.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Video/PixelFormat.h"
#include "Video/MonochromeTint.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/DriveWidgetController.h"
#include "Shell/DiskMru.h"
#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/MessageDialog.h"
#include "Ui/Dialogs/SalvageDialogContent.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsSheet.h"   // TEMP (T162 3a dev trigger)
#include "Seams/Win32IntentChannel.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Ui/ThemeManager.h"
#include "Shell/DiskManager.h"
#include "Capture/ScreenshotMetadata.h"
#include "Core/TextEncoding.h"
#include "Ui/InkWriter.h"
#include "Ui/TextRendererInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene
//
////////////////////////////////////////////////////////////////////////////////

ShellDeskScene::ShellDeskScene (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellDeskScene
//
////////////////////////////////////////////////////////////////////////////////

ShellDeskScene::~ShellDeskScene() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ApplySavedBezelTilt
//
//  Restores the tilt this MONITOR was left at. Keyed by the monitor rather
//  than by the machine, because the tilt is a property of the thing standing
//  on the desk: put the same tube in front of another machine and it is still
//  angled the way it was left.
//
//  A monitor nobody has touched has no entry, which reads as square-on -- and
//  the setter clamps whatever it finds, so a file carrying a tilt from a
//  bezel with more travel cannot push this one through its frame.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ApplySavedBezelTilt()
{
    const MonitorSpec &  monitor = m_shell.m_renderer->ResolveMonitorForCurrentMachine();
    auto                 found   = m_shell.m_settings->GetPrefs().monitorTilt.find (std::string (monitor.configName));
    float                radians = (found != m_shell.m_settings->GetPrefs().monitorTilt.end()) ? found->second : 0.0f;



    m_deskScene.SetBezelTilt (radians);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PersistBezelTilt
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PersistBezelTilt()
{
    const MonitorSpec &  monitor = m_shell.m_renderer->ResolveMonitorForCurrentMachine();
    float                radians = m_deskScene.BezelTiltRad();



    // A SQUARE-ON MONITOR IS THE ABSENCE OF AN ENTRY, not an entry reading
    // zero. The file is meant to carry only the monitors the user has
    // actually moved, and a reset that wrote a zero would leave the entry
    // there forever, saying the user had posed this tube when they had put
    // it back.
    if (radians == 0.0f)
    {
        m_shell.m_settings->GetPrefs().monitorTilt.erase (std::string (monitor.configName));
    }
    else
    {
        m_shell.m_settings->GetPrefs().monitorTilt[std::string (monitor.configName)] = radians;
    }

    if (m_shell.m_settings->GetConfigStore() != nullptr)
    {
        HRESULT  hr = m_shell.m_settings->GetConfigStore()->SaveAll (m_shell.m_settings->GetPrefs(), m_shell.m_settings->GetFileSystem());

        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadDeskSceneModelsForMachine
//
//  The desk wears what the machine wore. The //c gets its platinum Monitor //c
//  over the matching 5.25 drives; everything else gets the beige Monitor II
//  over Disk IIs. Pairing across the families is what reads wrong -- a //c
//  monitor standing on Disk IIs is two eras of Apple industrial design in one
//  stack, in two different shades of case plastic.
//
//  Called again on a machine switch, so the stack changes with the machine.
//  Reloading rebuilds every cached mesh (glow discs, contact shadows, badge
//  stamps), which is why the scene's own state is re-pushed afterward.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::LoadDeskSceneModelsForMachine()
{
    // WHICH MONITOR IS A PROPERTY OF THE MACHINE'S CONFIG, not a question
    // asked about its name. The drives still follow the machine, because a
    // //c's drives are part of the machine rather than of what it is plugged
    // into.
    HRESULT                    hr           = S_OK;
    DeskDriveModel             floppy       = m_shell.m_disks->GetFloppyModel();
    bool                       isC          = floppy == DeskDriveModel::Disk2c;
    const MonitorSpec &        monitor      = m_shell.m_renderer->ResolveMonitorForCurrentMachine();
    std::span<const uint8_t>   monitorMesh  = PrinterPanel::LoadBinaryResource (monitor.meshResourceId);
    std::span<const uint8_t>   driveMesh;
    DeskDeviceKind             driveKind    = DeskDeviceKind::DiskII;
    std::span<const uint8_t>   recorderMesh;
    bool                       haveMeshes   = false;
    bool                       haveTape     = false;



    switch (floppy)
    {
        case DeskDriveModel::Disk2c:
            driveKind = DeskDeviceKind::Disk2c;
            driveMesh = PrinterPanel::LoadBinaryResource (IDR_MODEL_DISK2C_MESH);
            break;

        case DeskDriveModel::Disk3:
            driveKind = DeskDeviceKind::Disk3;
            driveMesh = PrinterPanel::LoadBinaryResource (IDR_MODEL_DISK3_MESH);
            break;

        default:
            driveMesh = PrinterPanel::LoadBinaryResource (IDR_MODEL_DISKII_MESH);
            break;
    }

    haveMeshes = !monitorMesh.empty() && !driveMesh.empty();
    CBRA (haveMeshes);

    // The cassette recorder sits beside the stack only on a machine with
    // cassette jacks to plug it into.
    if (m_shell.m_tapeDeck->MachineHasCassettePort())
    {
        recorderMesh = PrinterPanel::LoadBinaryResource (IDR_MODEL_CASSETTE_RECORDER_MESH);
        haveTape     = !recorderMesh.empty();
        CBRA (haveTape);
    }

    hr = m_deskScene.LoadModels (monitor.sceneKind, monitorMesh, driveKind, driveMesh, recorderMesh);
    CHRA (hr);

    m_deskSceneMachineIsC = isC;
    m_deskSceneFloppy     = floppy;

    // The plan is made from the monitor's width, so after the models load.
    PlanDrives();

    // The monitor that just loaded brings its own tilt with it.
    ApplySavedBezelTilt();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnDeviceLost
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::OnDeviceLost()
{
    ClearSceneDiskLabels();

    m_sceneCalibTex.Reset();
    m_sceneCalibSrv.Reset();
    m_deskScene.ReleaseDevice();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnDeviceRestored
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::OnDeviceRestored()
{
    HRESULT  hr = S_OK;



    hr = m_deskScene.Initialize (m_shell.m_host->GetDevice(), m_shell.m_host->GetContext());
    CHRA (hr);

    ApplySceneAntiAliasing();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::InitializeDeskScene
//
//  Loads the model pair the ACTIVE MACHINE wore and stands the scene renderer
//  up on the host device. Missing or unparseable model text is a build defect
//  (the resources are compiled into the exe), so the guards assert; the caller
//  then leaves m_deskSceneReady false and runs FallBackFromDeskScene.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::InitializeDeskScene()
{
    HRESULT   hr = S_OK;



    hr = m_deskScene.Initialize (m_shell.m_host->GetDevice(), m_shell.m_host->GetContext());
    CHRA (hr);

    // Whether the recorder is attached controls whether its model loads, and
    // the scene is built before the rest of the saved preferences are read --
    // so that one setting is read here, ahead of them.
    {
        JsonValue          doc;
        const JsonValue  * uiPrefs = nullptr;
        HRESULT            hrOpt   = S_OK;

        m_shell.m_settings->LoadMachineUiPrefs (doc, uiPrefs);

        if (uiPrefs != nullptr)
        {
            m_shell.m_tapeDeck->LoadRecorderConnected (*uiPrefs);
        }
    }

    hr = LoadDeskSceneModelsForMachine();
    CHRA (hr);

    m_deskScene.SetRecorderShown (m_shell.m_tapeDeck->IsRecorderOnDesk());

    // A powered monitor's lamp is lit for as long as the machine exists;
    // drive activity arrives per frame from the drive state sync.
    m_deskScene.SetPowerLampOn (true);

    ApplySceneAntiAliasing();

    {
        wchar_t   debugValue[8] = {};

        if (GetEnvironmentVariableW (L"CASSO_SCENE_DEBUG", debugValue, ARRAYSIZE (debugValue)) > 0)
        {
            m_deskSceneDebug = _wtoi (debugValue);
        }
    }

    // THE POSE READOUT, READ BACK IN. The readout on the picture exists so a
    // screenshot says where it was taken from; this is the other half, so that
    // pose can be flown to exactly instead of hunted for with the wheel. A
    // fault that only shows past sixty degrees of yaw is not reachable by
    // guesswork, and "I could not reproduce it" is the wrong answer when the
    // reporter told you the angle.
    //
    // Same five numbers the readout prints, same order, comma separated:
    //
    //     CASSO_SCENE_POSE=yaw,pitch,zoom,panX,panY[,bezelTilt]
    //
    // Degrees in, radians stored, because degrees are what the readout shows.
    // Absent or unparseable leaves the composed pose alone. The bezel's lean
    // is optional and last: it is not part of the orbit, but a fault that
    // only shows while the bezel is tilted needs it reproducible too.
    {
        wchar_t   poseValue[128] = {};

        if (GetEnvironmentVariableW (L"CASSO_SCENE_POSE", poseValue, ARRAYSIZE (poseValue)) > 0)
        {
            float  yawDeg   = 0.0f;
            float  pitchDeg = 0.0f;
            float  zoom     = 1.0f;
            float  panX     = 0.0f;
            float  panY     = 0.0f;
            float  tiltDeg  = 0.0f;
            int    got      = swscanf_s (poseValue, L"%f,%f,%f,%f,%f,%f",
                                         &yawDeg, &pitchDeg, &zoom, &panX, &panY,
                                         &tiltDeg);

            if (got >= 2)
            {
                m_sceneView.orbitYawRad   = yawDeg * 3.14159265f / 180.0f;
                m_sceneView.orbitPitchRad = pitchDeg * 3.14159265f / 180.0f;
                m_sceneView.zoom          = (got >= 3 && zoom > 0.0f) ? zoom : 1.0f;
                m_sceneView.panX          = (got >= 4) ? panX : 0.0f;
                m_sceneView.panY          = (got >= 5) ? panY : 0.0f;

                // The bezel leans independently of the orbit, and a fault
                // that only shows while it is leaning needs it reproducible
                // too. Optional, so a five-value pose still reads.
                if (got >= 6)
                {
                    m_deskScene.SetBezelTilt (tiltDeg * 3.14159265f / 180.0f);
                }

                InvalidateSceneComposition();
            }
        }
    }

    m_deskSceneReady = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::FallBackFromDeskScene
//
//  A skeuomorphic theme draws its drives only as 3D objects in the desk
//  scene, so with the scene unavailable it would show no drives at all. The
//  failure is recorded and the active theme applied again, which swaps in a
//  compact theme; every later theme change goes through the same check.
//
//  The user's chosen theme stays as it was, in the theme manager and in the
//  saved preferences, so a launch where the scene loads shows it again.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::FallBackFromDeskScene()
{
    std::string  themeName = m_shell.m_settings->GetPrefs().activeTheme;



    m_deskSceneFailed = true;

    if (m_shell.m_settings->GetThemeManager() != nullptr)
    {
        themeName = m_shell.m_settings->GetThemeManager()->GetActiveThemeName();
    }

    ApplyChromeThemeByName (themeName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ApplyChromeThemeByName
//
//  Builds the chrome theme for a theme name and applies it, standing in a
//  compact theme when the named one needs the desk scene and the scene has
//  failed. The notice says why the window does not look the way the user set
//  it; without it the swap would pass for a theme setting that was lost.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ApplyChromeThemeByName (const std::string & themeName)
{
    bool  needsDeskScene = !CassoTheme::MakeByName (themeName).compactDrives;



    m_shell.m_chrome->GetTheme() = CassoTheme::MakeByName (themeName, !m_deskSceneFailed);

    // A compact theme plans the drives for its drive band, so the plan
    // follows the theme, before the chrome is laid out for it.
    if (m_deskSceneReady)
    {
        PlanDrives();
    }

    m_shell.m_chrome->ApplyThemeToChrome (m_shell.m_chrome->GetTheme());

    if (needsDeskScene && m_deskSceneFailed)
    {
        m_shell.m_chrome->ShowNotice (kpszDeskSceneFallbackNotice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::EnsureSceneCalibration
//
//  Builds the CASSO_SCENE_DEBUG=2 stripe texture: back-buffer sized, with a
//  pattern in the fitted picture region expressed in FRAMEBUFFER columns --
//  red at emulated column 0, green at the last column, white every 8th, blue
//  rows top and bottom. What survives to the screen tells exactly how the
//  glass maps texels.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::EnsureSceneCalibration (const RECT & fittedRect)
{
    HRESULT                  hr     = S_OK;
    int                      bbW    = m_shell.m_renderer->GetD3D().GetBackBufferWidth();
    int                      bbH    = m_shell.m_renderer->GetD3D().GetBackBufferHeight();
    D3D11_TEXTURE2D_DESC     desc   = {};
    D3D11_SUBRESOURCE_DATA   init   = {};
    std::vector<uint32_t>    pixels;



    BAIL_OUT_IF (bbW <= 0 || bbH <= 0, S_OK);
    BAIL_OUT_IF (m_sceneCalibTex != nullptr && EqualRect (&m_sceneCalibRect, &fittedRect), S_OK);

    pixels.assign ((size_t) bbW * bbH, 0xFF000000);

    for (LONG y = fittedRect.top; y < fittedRect.bottom && y < bbH; y++)
    {
        for (LONG x = fittedRect.left; x < fittedRect.right && x < bbW; x++)
        {
            int        fbx   = MulDiv ((int) (x - fittedRect.left), kFramebufferWidth,
                                       (int) (fittedRect.right - fittedRect.left));
            int        fby   = MulDiv ((int) (y - fittedRect.top), kFramebufferHeight,
                                       (int) (fittedRect.bottom - fittedRect.top));
            uint32_t   color = 0xFF000000;

            if (fbx == 0)                              { color = 0xFFFF0000; }
            else if (fbx == kFramebufferWidth - 1)     { color = 0xFF00FF00; }
            else if (fby <= 1 || fby >= kFramebufferHeight - 2) { color = 0xFF4080FF; }
            else if ((fbx % 8) == 0)                   { color = 0xFFFFFFFF; }

            pixels[(size_t) y * bbW + x] = color;
        }
    }

    m_sceneCalibTex.Reset();
    m_sceneCalibSrv.Reset();

    desc.Width            = (UINT) bbW;
    desc.Height           = (UINT) bbH;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    init.pSysMem     = pixels.data();
    init.SysMemPitch = (UINT) bbW * 4;

    hr = m_shell.m_host->GetDevice()->CreateTexture2D (&desc, &init, m_sceneCalibTex.GetAddressOf());
    CHR (hr);

    hr = m_shell.m_host->GetDevice()->CreateShaderResourceView (m_sceneCalibTex.Get(), nullptr,
                                                                m_sceneCalibSrv.GetAddressOf());
    CHR (hr);

    m_sceneCalibRect = fittedRect;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::DeskSceneHit
//
//  One frame of truth: resolves against the composition the scene last
//  rendered with, so hover, clicks, and pixels can never disagree with what
//  is on screen. With the monitor opted out the composition holds drives
//  alone, so the glass is excluded -- the flat picture is hit-tested by its
//  viewport rect on the classic paths, as it was before the scene existed.
//
////////////////////////////////////////////////////////////////////////////////

SceneHitResult ShellDeskScene::DeskSceneHit (int xPx, int yPx) const
{
    float          tiltWorld[16]               = {};
    float          monLo[3]                    = {};
    float          monHi[3]                    = {};
    float          drvLo[3]                    = {};
    float          drvHi[3]                    = {};
    float          recLo[3]                    = {};
    float          recHi[3]                    = {};
    DeskRegionBox  doorBoxes[s_kSceneDriveMax] = {};



    m_deskScene.BuildTiltedMonitorWorld (m_deskScene.Composition(), tiltWorld);
    m_deskScene.MonitorModel().BoundsMin (monLo);
    m_deskScene.MonitorModel().BoundsMax (monHi);
    m_deskScene.DriveModel().BoundsMin (drvLo);
    m_deskScene.DriveModel().BoundsMax (drvHi);
    m_deskScene.RecorderModel().BoundsMin (recLo);
    m_deskScene.RecorderModel().BoundsMax (recHi);
    BuildDriveDoorBoxes (doorBoxes);

    return DeskSceneHitTester::Classify (m_deskScene.Composition(),
                                         m_deskScene.MonitorModel().Surface(),
                                         m_deskScene.DriveModel().RegionBoxes(),
                                         (float) xPx,
                                         (float) yPx,
                                         kFramebufferWidth,
                                         kFramebufferHeight,
                                         m_shell.CrtMonitorActive(),
                                         &m_deskScene.MonitorModel().TiltGrips(),
                                         tiltWorld,
                                         monLo, monHi, drvLo, drvHi,
                                         doorBoxes,
                                         m_deskScene.HasRecorder() ? recLo : nullptr,
                                         m_deskScene.HasRecorder() ? recHi : nullptr,
                                         m_deskScene.HasRecorder() ? m_deskScene.RecorderModel().KeyBoxes() : nullptr,
                                         DeskSceneModel::kRecorderKeyCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetPointedComposition
//
////////////////////////////////////////////////////////////////////////////////

const DeskSceneComposition & ShellDeskScene::GetPointedComposition() const
{
    return m_shell.AreDrivesOnStrip() ? m_stripComp : m_deskScene.Composition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::HasDriveRow
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::HasDriveRow() const
{
    return DeskSceneDriveCount() > 0 || m_deskScene.GetExtraCount() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetExtraAt
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::GetExtraAt (int xPx, int yPx, float & outDistance) const
{
    const DeskSceneComposition  & comp      = GetPointedComposition();
    POINT                         pt        = { xPx, yPx };
    int                           front     = -1;
    bool                          isReached = !m_shell.AreDrivesOnStrip() || PtInRect (&m_stripRectPx, pt);



    outDistance = FLT_MAX;

    for (int i = 0; isReached && i < comp.extraCount && i < m_deskScene.GetExtraCount(); i++)
    {
        float  boundsMin[3] = {};
        float  boundsMax[3] = {};
        float  distance     = 0.0f;

        if (comp.IsExtraShown (i) && m_deskScene.GetExtraModelBounds (i, boundsMin, boundsMax) &&
            DeskSceneHitTester::TryGetRayEntry (comp, comp.extraWorld[i], boundsMin, boundsMax, (float) xPx, (float) yPx, distance) &&
            distance < outDistance)
        {
            outDistance = distance;
            front       = i;
        }
    }

    return front;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsOverExtraDrive
//
//  Whether a point on extra drive `index` is on a drive: always, except on the
//  Apple ///, where only the built-in drive's front is.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsOverExtraDrive (int index, int xPx, int yPx) const
{
    const DeskSceneComposition  & comp = GetPointedComposition();



    return m_deskScene.GetExtraDrive (index).model != DeskDriveModel::Apple3Body ||
           DeskSceneHitTester::IsOverApple3Drive (comp, comp.extraWorld[index], (float) xPx, (float) yPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetExtraUnder
//
//  The Disk II hit test covers only the Disk IIs and the monitor, and its
//  door target extends past the case, so a click on a drive stacked on top
//  went to the drive below. The drive whose body is nearer along the ray is
//  returned; a ray that misses the Disk II's body and enters only its padded
//  door target is given to any extra drive it enters.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::GetExtraUnder (const SceneHitResult & hit, int xPx, int yPx) const
{
    const DeskSceneComposition  & comp        = GetPointedComposition();
    float                         driveMin[3] = {};
    float                         driveMax[3] = {};
    float                         extraT      = FLT_MAX;
    float                         driveT      = FLT_MAX;
    int                           extra       = GetExtraAt (xPx, yPx, extraT);



    if (extra >= 0 && hit.target == SceneHitResult::Target::Drive && hit.driveIndex >= 0 && hit.driveIndex < comp.driveCount)
    {
        m_deskScene.DriveModel().BoundsMin (driveMin);
        m_deskScene.DriveModel().BoundsMax (driveMax);

        if (DeskSceneHitTester::TryGetRayEntry (comp, comp.driveWorld[hit.driveIndex], driveMin, driveMax, (float) xPx, (float) yPx, driveT) &&
            driveT < extraT)
        {
            extra = -1;
        }
    }

    return extra;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsOverApple3Case
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsOverApple3Case (int xPx, int yPx) const
{
    int  extra = m_shell.DeskSceneActive() ? GetExtraUnder (StorageHit (xPx, yPx), xPx, yPx) : -1;



    return extra >= 0 && m_deskScene.GetExtraDrive (extra).model == DeskDriveModel::Apple3Body && !IsOverExtraDrive (extra, xPx, yPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsOverCaseSwitch
//
//  The switch is outside the machine's box, so a ray that enters the machine
//  or another drive first has passed something in front of the switch.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsOverCaseSwitch (int xPx, int yPx, RECT * outRectPx) const
{
    const DeskSceneComposition  & comp      = GetPointedComposition();
    float                         boxMin[3] = {};
    float                         boxMax[3] = {};
    float                         switchT   = FLT_MAX;
    float                         extraT    = FLT_MAX;
    int                           machine   = -1;
    bool                          isOver    = false;



    isOver = m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() &&
             m_deskScene.TryGetCaseSwitch (machine, boxMin, boxMax) &&
             DeskSceneHitTester::TryGetRayEntry (comp, comp.extraWorld[machine], boxMin, boxMax, (float) xPx, (float) yPx, switchT) &&
             StorageHit (xPx, yPx).target == SceneHitResult::Target::None;

    if (isOver)
    {
        (void) GetExtraAt (xPx, yPx, extraT);
        isOver = switchT < extraT;
    }

    if (isOver && outRectPx != nullptr)
    {
        DeskSceneLayout::ProjectModelBox (comp.extraWorld[machine], boxMin, boxMax, comp.viewProj, comp.viewportPx, *outRectPx);
    }

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::BuildDriveDoorBoxes
//
//  THE DOOR IS THE ONE PART OF A DRIVE THAT MOVES, so its click target is
//  built per frame from where the door actually is rather than read off the
//  model's fixed region list. The //c's latch travels up clear of the lid
//  when it opens, which put the very part a user is reaching for outside
//  every box the case owns -- and the target was small to begin with, since
//  the slot band alone is about seven millimeters tall.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::BuildDriveDoorBoxes (DeskRegionBox (& out)[s_kSceneDriveMax]) const
{
    for (int drive = 0; drive < s_kSceneDriveMax; drive++)
    {
        float  lo[3] = {};
        float  hi[3] = {};

        out[drive]        = DeskRegionBox {};
        out[drive].region = DriveWidgetRegion::Eject;

        if (!m_deskScene.DoorHitBox (drive, lo, hi))
        {
            continue;
        }

        memcpy (out[drive].boxMin, lo, sizeof (lo));
        memcpy (out[drive].boxMax, hi, sizeof (hi));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::StripHit
//
////////////////////////////////////////////////////////////////////////////////

SceneHitResult ShellDeskScene::StripHit (int xPx, int yPx) const
{
    float          drvLo[3]                     = {};
    float          drvHi[3]                     = {};
    float          recLo[3]                     = {};
    float          recHi[3]                     = {};
    DeskRegionBox  doorBoxes[s_kSceneDriveMax]  = {};



    m_deskScene.DriveModel().BoundsMin (drvLo);
    m_deskScene.DriveModel().BoundsMax (drvHi);
    m_deskScene.RecorderModel().BoundsMin (recLo);
    m_deskScene.RecorderModel().BoundsMax (recHi);
    BuildDriveDoorBoxes (doorBoxes);

    return DeskSceneHitTester::Classify (m_stripComp,
                                         m_deskScene.MonitorModel().Surface(),
                                         m_deskScene.DriveModel().RegionBoxes(),
                                         (float) xPx,
                                         (float) yPx,
                                         kFramebufferWidth,
                                         kFramebufferHeight,
                                         false,
                                         nullptr, nullptr, nullptr, nullptr,
                                         drvLo, drvHi,
                                         doorBoxes,
                                         m_deskScene.HasRecorder() ? recLo : nullptr,
                                         m_deskScene.HasRecorder() ? recHi : nullptr,
                                         m_deskScene.HasRecorder() ? m_deskScene.RecorderModel().KeyBoxes() : nullptr,
                                         DeskSceneModel::kRecorderKeyCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RecorderHit
//
//  In fullscreen, and with auto-hide on, the recorder exists only on the
//  strip, and only while the strip is up; the desk composition doesn't
//  include it.
//
////////////////////////////////////////////////////////////////////////////////

SceneHitResult ShellDeskScene::RecorderHit (int xPx, int yPx) const
{
    POINT  pt = { xPx, yPx };



    if (!m_shell.AreDrivesOnStrip())
    {
        return DeskSceneHit (xPx, yPx);
    }

    if (m_stripRectPx.bottom > m_stripRectPx.top && PtInRect (&m_stripRectPx, pt))
    {
        return StripHit (xPx, yPx);
    }

    return SceneHitResult {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetVolumeWheelRect
//
//  The volume wheel's box through the recorder's placement to the screen,
//  grown a little so a wheel only a few pixels tall is still easy to take
//  hold of.
//
////////////////////////////////////////////////////////////////////////////////

RECT ShellDeskScene::GetVolumeWheelRect (float * widthPx) const
{
    bool                          stripOn = m_shell.AreDrivesOnStrip();
    bool                          onStrip = stripOn && m_stripRectPx.bottom > m_stripRectPx.top;
    const DeskSceneComposition &  comp    = onStrip ? m_stripComp : m_deskScene.Composition();
    const float *                 box     = m_deskScene.RecorderModel().VolumeWheelBox();
    float                         lo[2]   = { FLT_MAX, FLT_MAX };
    float                         hi[2]   = { -FLT_MAX, -FLT_MAX };
    int                           grow    = m_shell.m_scaler.ToPx (s_kVolumeWheelSlopDp);
    bool                          isShown = m_shell.DeskSceneActive() && (!stripOn || onStrip) && comp.hasRecorder != 0 &&
                                            m_deskScene.HasRecorder() && box[3] > box[0];
    RECT                          rect    = {};



    for (int corner = 0; isShown && corner < 8; corner++)
    {
        float  pt[3]    = { box[(corner & 1) ? 3 : 0], box[(corner & 2) ? 4 : 1], box[(corner & 4) ? 5 : 2] };
        float  world[3] = {};
        float  px[2]    = {};

        isShown = SceneCamera::TransformPoint (comp.recorderWorld, pt, world) &&
                  SceneCamera::ProjectToScreen (comp.viewProj, world, comp.viewportPx, px);

        lo[0] = std::min (lo[0], px[0]);  hi[0] = std::max (hi[0], px[0]);
        lo[1] = std::min (lo[1], px[1]);  hi[1] = std::max (hi[1], px[1]);
    }

    // Never smaller than a fingertip's worth of screen: away from a close
    // zoom the wheel is a sliver a few pixels tall.
    if (widthPx != nullptr)
    {
        *widthPx = isShown ? hi[0] - lo[0] : 0.0f;
    }

    if (isShown)
    {
        float  half = (float) m_shell.m_scaler.ToPx (s_kVolumeWheelMinDp) * 0.5f;
        float  cx   = (lo[0] + hi[0]) * 0.5f;
        float  cy   = (lo[1] + hi[1]) * 0.5f;

        rect = { (LONG) std::min (lo[0] - (float) grow, cx - half), (LONG) std::min (lo[1] - (float) grow, cy - half),
                 (LONG) std::max (hi[0] + (float) grow, cx + half), (LONG) std::max (hi[1] + (float) grow, cy + half) };
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::DragVolumeWheel
//
//  The volume follows the pointer's travel since the press, across the
//  whole range in one drag, and its tooltip follows the volume.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::DragVolumeWheel (int x, int64_t nowMs)
{
    float  span = std::max (m_volumeDragSpanPx, 1.0f);
    float  gain = std::clamp (m_volumeDragStartGain + (float) (x - m_volumeDragStartX) / span, 0.0f, 1.0f);



    UNREFERENCED_PARAMETER (nowMs);

    m_shell.m_audio->SetTapeVolume (gain);
    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::FormatTapeVolumeTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDeskScene::FormatTapeVolumeTip (float gain)
{
    return std::format (L"Volume: {}%", (int) std::lround (gain * 100.0f));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PersistTapeVolume
//
//  The wheel's setting is the Settings slider's, saved under the same key, so
//  either one shows what the other set. Best-effort, like the other
//  machine preferences.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PersistTapeVolume()
{
    HRESULT                                         hr = S_OK;
    std::vector<std::pair<std::string, JsonValue>>  entries;



    if (m_shell.m_settings->GetConfigStore() == nullptr || m_shell.m_machine.GetCurrentMachineName().empty())
    {
        return;
    }

    entries.emplace_back ("tapeVolume", JsonValue ((double) m_shell.m_audio->GetTapeSource().GetVolume()));

    hr = DiskSettings::WriteSavedUiPrefs (*m_shell.m_settings->GetConfigStore(), m_shell.m_settings->GetFileSystem(), m_shell.m_machine.GetCurrentMachineName(), entries);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::InvalidateSceneComposition
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::InvalidateSceneComposition()
{
    RECT  client = {};



    if (m_shell.m_hwnd == nullptr || !GetClientRect (m_shell.m_hwnd, &client))
    {
        return;
    }

    m_shell.m_chrome->UpdateViewportLayout (client.right - client.left, client.bottom - client.top);
    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ClampSceneView
//
//  Keeps the framing somewhere a user can get back from.
//
//  Pan is bounded by how much slack the zoom actually created: at 2x the
//  scene is twice the viewport, so one viewport-width of offset is exactly
//  enough to reach any edge and no more. At 1x there is no slack, so the pan
//  is dropped outright -- the fitted composition already fits, and an offset
//  there can only move it somewhere worse.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ClampSceneView()
{
    float  slack = 0.0f;



    m_sceneView.zoom = std::clamp (m_sceneView.zoom, s_kSceneZoomMin, s_kSceneZoomMax);

    // Some room even at the fitted zoom: a turn can swing part of the desk out
    // of frame, and panning is how it comes back. Half the viewport either way,
    // plus whatever zooming in adds.
    slack = s_kScenePanFloorNdc + std::max (0.0f, m_sceneView.zoom - 1.0f);

    m_sceneView.panX = std::clamp (m_sceneView.panX, -slack, slack);

    // DOWNWARD, THE DRIVE IS NOT THE BOTTOM OF THE SCENE. The mounted
    // image's name hangs below the drive, outside the composed bounds the
    // slack is measured from, so at the pan limit the drive is at the edge
    // and its name is past it -- unreachable, however far you drag.
    //
    // Clamping the name into the viewport instead was the wrong cure: it
    // detaches the label from the thing it names. Give the pan the strip's
    // own height as extra room and the name stays where it belongs.
    {
        RECT   vp    = m_deskScene.Composition().viewportPx;
        int    vh    = vp.bottom - vp.top;
        float  extra = 0.0f;

        if (vh > 0)
        {
            extra = 2.0f * (float) m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp +
                                                          s_kSceneDriveLabelGapDp) / (float) vh;
        }

        m_sceneView.panY = std::clamp (m_sceneView.panY, -slack - extra, slack + extra);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ZoomSceneAt
//
//  Zooms about a client point rather than about the viewport center, so what
//  is under the cursor stays under it. Center-anchored zoom would push the
//  part being inspected toward an edge exactly as it grew big enough to see.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ZoomSceneAt (POINT clientPt, float factor)
{
    // The box the composition was SOLVED into -- not the client rect and not
    // the glass rect. NDC is defined against this one, so anchoring the zoom
    // to anything else would drift the cursor off its target the further the
    // chrome pushed the scene around.
    RECT   box    = m_deskScene.Composition().viewportPx;
    float  width  = (float) (box.right - box.left);
    float  height = (float) (box.bottom - box.top);
    float  cx     = 0.0f;
    float  cy     = 0.0f;



    if (width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    // Client point -> NDC. Y flips: client grows downward, NDC upward.
    cx = ((float) (clientPt.x - box.left) / width)  * 2.0f - 1.0f;
    cy = 1.0f - ((float) (clientPt.y - box.top) / height) * 2.0f;

    // The REALIZED zoom, not the requested one -- at a clamp the two differ,
    // and anchoring on the request would slide the scene under a cursor that
    // is no longer zooming.
    DeskSceneLayout::ZoomViewAt (m_sceneView, std::clamp (m_sceneView.zoom * factor, s_kSceneZoomMin, s_kSceneZoomMax), cx, cy);

    ClampSceneView();
    InvalidateSceneComposition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ResetSceneView
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ResetSceneView()
{
    // THE BEZEL LEANS TOO, and it is part of how the scene is posed even
    // though it does not live in DeskSceneView -- it is a property of the
    // MODEL rather than of the camera. Reset has to put back everything the
    // user can move, or the one control that says "start over" leaves the
    // monitor still tipped and has to be followed by hand.
    bool  tilted = m_deskScene.BezelTiltRad() != 0.0f;



    if (m_sceneView.IsIdentity() && !tilted)
    {
        return;
    }

    m_sceneView = DeskSceneView {};

    m_deskScene.SetBezelTilt (0.0f);

    // AND THE RESET IS PERSISTED, because the tilt it undoes was. Every other
    // thing this function puts back lives only for the run, so reset had no
    // reason to touch a file -- but the bezel was saved the moment the user
    // let go of it, and leaving that entry behind made "start over" last until
    // the next launch and no further.
    if (tilted)
    {
        PersistBezelTilt();
    }

    InvalidateSceneComposition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::DeskSceneDriveCount
//
//  How many drives the scene draws, from the layout's copy of the machine.
//  The rule is MachineChromeFacts::GetDeskSceneDriveCount, which the 2D widgets
//  share.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::CountDiskIiDrives() const
{
    return m_shell.GetChromeFacts().GetDeskSceneDriveCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::DeskSceneDriveCount
//
//  The Disk II drives the scene draws as its pair: none while the floppies
//  are on the drive bar. The Apple ///'s drives 3 and 4 are extra drives.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::DeskSceneDriveCount() const
{
    bool  onBar = false;



    for (const DeskDrivePlacement & placed : m_drivePlan)
    {
        if (DeskDrivePlan::IsMainDiskII (placed.drive) && placed.spot == DeskDriveSpot::DriveBar)
        {
            onBar = true;
        }
    }

    return onBar ? 0 : std::min (CountDiskIiDrives(), s_kDeskDiskIiMax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDeskCompositionDriveCount
//
//  The windowed layout and the Ctrl+0 inverse both call this, so the size
//  Ctrl+0 picks matches the desk the layout then composes.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::GetDeskCompositionDriveCount() const
{
    return m_shell.AreDrivesAutoHidden() ? 0 : DeskSceneDriveCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::HasDockedExtra
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::HasDockedExtra() const
{
    DeskSceneMetrics  metrics = m_deskScene.Metrics();



    return std::any_of (metrics.extras, metrics.extras + metrics.extraCount, DeskSceneLayout::IsDockedExtra);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDeskCompositionMetrics
//
////////////////////////////////////////////////////////////////////////////////

DeskSceneMetrics ShellDeskScene::GetDeskCompositionMetrics() const
{
    DeskSceneMetrics  metrics = m_deskScene.Metrics();
    int               kept    = 0;



    // Auto-hidden, the docked devices slide up in front of the monitor and
    // take no part in the framing. The hard disks stay on the desk.
    if (m_shell.AreDrivesAutoHidden())
    {
        metrics.hasRecorder = false;

        for (int i = 0; i < metrics.extraCount; i++)
        {
            if (!DeskSceneLayout::IsDockedExtra (metrics.extras[i]))
            {
                metrics.extras[kept++] = metrics.extras[i];
            }
        }

        metrics.extraCount = kept;
    }

    return metrics;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncStripExtraLabels
//
//  The disk names under the drives of a strip or band whose drives are all in
//  one row. A stack has no room for them, and the desk's names are drawn in
//  the scene.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncStripExtraLabels (const DeskSceneComposition & comp, bool onStrip, bool isChromeText)
{
    IDxuiTextRenderer  * text     = (m_shell.m_host != nullptr) ? m_shell.m_host->GetTextRenderer() : nullptr;
    float                fontPx   = s_kSceneDriveLabelFontDip * (float) m_shell.m_scaler.GetDpi() / (float) s_kBaseDpi;
    int                  halfW    = GetSceneLabelHalfWidthPx (comp);
    int                  stripH   = m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
    int                  gapPx    = m_shell.m_scaler.ToPx (s_kSceneDriveLabelGapDp);
    int                  maxHalfW = m_shell.m_scaler.ToPx (s_kSceneDriveLabelWidthDp) / 2;



    for (int i = 0; i < (int) m_stripExtraLabel.size(); i++)
    {
        DxuiShadowedText  & label     = m_stripExtraLabel[(size_t) i];
        int                 cell      = s_kSceneExtraNameCell + i;
        std::wstring        name;
        float               anchor[3] = {};
        float               screen[2] = {};
        RECT                rc        = {};



        if (isChromeText && comp.extrasInRow != 0 && i < comp.extraCount && i < m_deskScene.GetExtraCount() &&
            GetExtraLabelAnchor (comp, i, anchor) && SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
        {
            const DeskDrive  & drive = m_deskScene.GetExtraDrive (i);
            int                bodyW = std::min ((int) (comp.extraRectPx[i].right - comp.extraRectPx[i].left) / 2, maxHalfW);



            // A hard disk is wider than the floppy drives, so its name has
            // more room.
            name      = fs::path (GetDriveImagePath (drive)).filename().wstring();
            rc.left   = (LONG) screen[0] - std::max (halfW, bodyW);
            rc.right  = (LONG) screen[0] + std::max (halfW, bodyW);
            rc.top    = (LONG) screen[1] + gapPx;
            rc.bottom = rc.top + stripH;

            if (!name.empty() && IsDriveWriteProtected (drive))
            {
                name = std::wstring (s_kpszLock) + L" " + name;
            }

            if (cell != m_sceneLabelHover && text != nullptr)
            {
                name = DxuiTextElide::ToWidth (*text, name, fontPx, DxuiTheme::kBodyFace,
                                               (float) (rc.right - rc.left) - 2.0f * DxuiShadowedText::kGlowReachPx,
                                               DxuiElide::Tail);
            }

            SetStripLabelMarquee (label, cell, name, rc);
        }

        label.SetText        (name);
        label.SetFontSizeDip (s_kSceneDriveLabelFontDip);
        label.SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        label.Layout         (rc, m_shell.m_scaler);
        label.SetVisible     (!name.empty() && !IsBelowStripArea (rc, onStrip));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsBelowStripArea
//
//  The labels are chrome text, drawn in a pass after every fill, so the
//  switch strip can't cover them the way it covers the drives. A label is
//  hidden until the slide has brought it fully into the area.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsBelowStripArea (const RECT & labelPx, bool onStrip) const
{
    return onStrip && labelPx.bottom > m_shell.m_chrome->GetDriveStripAreaPx().bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsDriveRowInBand
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsDriveRowInBand() const
{
    return m_shell.DeskSceneActive() && !m_shell.CrtMonitorActive() && !m_shell.AreDrivesOnStrip() &&
           (m_deskScene.Composition().driveCount > 0 || m_deskScene.Composition().extraCount > 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncSceneViewReadout
//
//  The scene pose -- orbit, zoom and pan -- written across the middle of the
//  picture.
//
//  IT EXISTS TO MAKE A SCREENSHOT SELF-DESCRIBING. A render fault in the desk
//  scene is usually only visible through a narrow window of angles, and an
//  image does not carry the pose it was taken from -- so reproducing one means
//  guessing, and a wrong guess reads as "I cannot see the problem" when the
//  truth is "I am not looking from where you were". With the five numbers that
//  fully determine the view printed on the picture, any screenshot can be
//  restored exactly.
//
//  DEGREES, not the radians the view actually stores: these are for a person
//  to read off an image and say back. One decimal is 0.0017 rad, far finer
//  than any angle a fault survives.
//
//  ON THE MONITOR'S PROJECTED BOUNDS, whose center lands on the glass, and NOT
//  on glassRectPx despite that being the rect named for the job. Measured at
//  the composed pose, glassRectPx came back 854,875..1821,1489 -- a rect whose
//  bottom half is the monitor's base and the tops of both drives. Whatever it
//  is tracking, it is not the CRT, so anchoring here would put the pose on the
//  desk. monitorRectPx is the one chrome already lays out against and it lands
//  where the monitor does.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncSceneViewReadout()
{
    const DeskSceneComposition &  comp      = m_deskScene.Composition();
    RECT                          rc        = {};
    wchar_t                       text[128] = {};
    bool                          posed     = comp.monitorRectPx.right > comp.monitorRectPx.left &&
                                              comp.monitorRectPx.bottom > comp.monitorRectPx.top;



    if (!m_shell.m_settings->GetPrefs().showSceneView || m_shell.m_host == nullptr || !posed || !m_shell.DeskSceneActive())
    {
        m_sceneViewReadout.SetVisible (false);
        return;
    }

    {
        LONG  cx = (comp.monitorRectPx.left + comp.monitorRectPx.right) / 2;
        LONG  cy = (comp.monitorRectPx.top + comp.monitorRectPx.bottom) / 2;
        LONG  hw = m_shell.m_scaler.ToPx (s_kScenePoseWidthDp) / 2;
        LONG  hh = m_shell.m_scaler.ToPx (s_kScenePoseHeightDp) / 2;

        rc.left   = cx - hw;
        rc.right  = cx + hw;
        rc.top    = cy - hh;
        rc.bottom = cy + hh;
    }

    //  ONE FORMATTER, shared with the screenshot metadata entry. A pose read
    //  out of a file and one read off the picture have to be the same text or
    //  they do not restore the same view, and two format strings in two files
    //  is how they stop being.
    {
        string   pose = ScreenshotMetadata::FormatScenePose (m_sceneView.orbitYawRad,
                                                             m_sceneView.orbitPitchRad,
                                                             m_sceneView.zoom,
                                                             m_sceneView.panX,
                                                             m_sceneView.panY);

        m_sceneViewReadout.SetText (TextEncoding::NarrowToWide (pose).c_str());
    }


    m_sceneViewReadout.SetFontSizeDip (DxuiShadowedText::kFontDip);
    m_sceneViewReadout.SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    m_sceneViewReadout.Layout         (rc, m_shell.m_scaler);
    m_sceneViewReadout.SetVisible     (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::LayoutSceneCompass
//
//  The compass sits in the scene viewport's BOTTOM-RIGHT corner, inset far
//  enough that it reads as furniture of the window rather than part of the
//  machines, with room under it for its hint. Hidden wherever the scene is
//  not the thing on screen -- fullscreen shows the picture, the 2D paths
//  have no scene to turn, and with the monitor frame hidden the drives are a
//  fixed row in the band.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::LayoutSceneCompass()
{
    RECT   vp       = m_deskScene.Composition().viewportPx;
    LONG   sidePx   = m_shell.m_scaler.ToPx (72);
    LONG   marginPx = m_shell.m_scaler.ToPx (10);
    LONG   hintH    = m_shell.m_scaler.ToPx (s_kCompassHintHeightDp);
    LONG   hintW    = m_shell.m_scaler.ToPx (s_kCompassHintWidthDp);
    bool   show     = m_shell.CrtMonitorActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() &&
                      (vp.right - vp.left) > sidePx * 3;
    RECT   rc       = {};
    RECT   hint     = {};



    if (!show)
    {
        m_sceneCompass.SetVisible (false);
        m_compassHint.SetVisible  (false);
        return;
    }

    rc.right  = vp.right  - marginPx;
    rc.bottom = vp.bottom - marginPx - hintH;
    rc.left   = rc.right  - sidePx;
    rc.top    = rc.bottom - sidePx;

    m_sceneCompass.Layout (m_sceneCompass.GetBounds(), m_shell.m_scaler);
    m_sceneCompass.SetRect    (rc);
    m_sceneCompass.SetVisible (true);

    // Centered under the compass, but kept inside the viewport: the line is
    // wider than the compass, and the compass sits against the right edge.
    hint.right  = (std::min) ((rc.left + rc.right) / 2 + hintW / 2, vp.right);
    hint.left   = hint.right - hintW;
    hint.top    = rc.bottom;
    hint.bottom = rc.bottom + hintH;

    m_compassHint.SetText        (L"Hold Ctrl to pan");
    m_compassHint.SetFontSizeDip (DxuiShadowedText::kFontDip);
    m_compassHint.SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    m_compassHint.Layout (m_compassHint.GetBounds(), m_shell.m_scaler);
    m_compassHint.SetOpacity     (m_compassHintOpacity);
    m_compassHint.Layout         (hint, m_shell.m_scaler);
    m_compassHint.SetVisible     (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::StepCompassHint
//
//  Fades the compass's hint toward shown while the pointer is over the
//  compass and toward hidden once it leaves. Returns whether it is still
//  fading, so the caller keeps frames coming until it settles.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::StepCompassHint (int64_t nowMs)
{
    float  target  = (m_sceneCompass.IsVisible() && m_sceneCompass.IsHovered()) ? 1.0f : 0.0f;
    float  elapsed = (m_compassHintStepMs == 0) ? 0.0f : std::clamp ((float) (nowMs - m_compassHintStepMs), 0.0f, 100.0f);
    float  step    = elapsed / s_kCompassHintFadeMs;



    m_compassHintStepMs = nowMs;

    if (m_compassHintOpacity == target)
    {
        return false;
    }

    m_compassHintOpacity = (target > m_compassHintOpacity) ? (std::min) (target, m_compassHintOpacity + step)
                                                           : (std::max) (target, m_compassHintOpacity - step);
    m_compassHint.SetOpacity (m_compassHintOpacity);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PointOnCompass
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::PointOnCompass (int x, int y) const
{
    RECT   rc = m_sceneCompass.GetBounds();
    POINT  pt = { x, y };



    return m_sceneCompass.IsVisible() && PtInRect (&rc, pt) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PanSceneByCompass
//
//  A Ctrl+compass gesture moved into the scene's pan, in the pan's own units
//  (-1..1 across the viewport), with down positive as the pointer's is. The
//  scene goes the way the arrow points, as it follows a Ctrl+drag. Framed to
//  fit, there is nowhere to pan to, and the clamp leaves it where it is.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PanSceneByCompass (float dx, float dy)
{
    m_sceneView.panX += dx;
    m_sceneView.panY -= dy;

    ClampSceneView();
    InvalidateSceneComposition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncSceneDriveChrome
//
//  The scene owns the drives: the 2D widgets hide (still syncing state for
//  the //c switch strip and the door FSM), the drag-drop hit registry is
//  rebuilt from the composition's projected drive bounds so dropping a disk
//  image on a 3D drive keeps mounting into that drive, and each drive's
//  basename label is re-hung under those same bounds.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncSceneDriveChrome()
{
    const DeskSceneComposition &  comp = m_deskScene.Composition();



    SyncSceneDriveLabels();
    LayoutSceneCompass();

    // INVISIBLE, not merely collapsed. Hide() only empties the bounds, and a
    // visible panel with empty bounds is one stray Layout away from painting:
    // a resize arranges the docked bands before this runs, so the retired 2D
    // widgets flashed along the bottom edge for a frame under the 3D drives.
    //
    // With the floppies on the drive bar, the 2D widgets on the bar are the
    // drives, and their bodies are the drop targets.
    m_shell.m_uiShell.GetHitTester().Clear();
    m_shell.RegisterScreenDropTarget();

    if (AreDrivesOnBar())
    {
        for (int i = 0; i < (int) m_shell.m_disks->GetDriveChrome().size(); i++)
        {
            const DriveWidget  & widget = m_shell.m_disks->GetDriveChrome()[(size_t) i];
            RECT                 body   = widget.GetBodyRect();



            if (widget.IsVisible() && !IsRectEmpty (&body))
            {
                m_shell.m_uiShell.GetHitTester().Register (DxuiHitRect { body, DxuiHitSlot::Custom, i });
            }
        }
    }
    else
    {
        m_shell.m_disks->HideDriveWidgets();
    }

    for (int i = 0; i < comp.driveCount; i++)
    {
        if (comp.driveRectPx[i].right > comp.driveRectPx[i].left)
        {
            m_shell.m_uiShell.GetHitTester().Register (DxuiHitRect { comp.driveRectPx[i], DxuiHitSlot::Custom, i });
        }
    }

    for (int i = 0; i < comp.extraCount && i < m_deskScene.GetExtraCount(); i++)
    {
        if (TakesImage (m_deskScene.GetExtraDrive (i)) && !IsRectEmpty (&comp.extraRectPx[i]))
        {
            m_shell.m_uiShell.GetHitTester().Register (DxuiHitRect { comp.extraRectPx[i], DxuiHitSlot::Custom, kExtraDropTagBase + i });
        }
    }

    // The drive bar's 3.5-inch drives and hard disks that are showing.
    if (m_shell.m_chrome->GetDriveBarFan().IsVisible())
    {
        const DriveBarFan  & fan = m_shell.m_chrome->GetDriveBarFan().GetFan();



        for (int c = 0; c < fan.GetClassCount(); c++)
        {
            for (int i = 0; i < fan.GetEntryCount (c); i++)
            {
                if (fan.IsSlotShown (c, i) && TakesImage (fan.GetDrive (c, i)) && !DeskDrivePlan::IsMainDiskII (fan.GetDrive (c, i)))
                {
                    m_shell.m_uiShell.GetHitTester().Register (DxuiHitRect { fan.GetSlotRect (c, i), DxuiHitSlot::Custom,
                                                                             kBarDropTagBase + c * kBarDropClassStride + i });
                }
            }
        }
    }

    m_shell.m_tapeDeck->RegisterTapeDropTarget();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncSceneDriveLabels
//
//  Hangs the mounted image's basename in a strip under each 3D drive, where
//  the 2D widget's label sat -- the name belongs on screen, not buried in a
//  hover tooltip. The strip spans the drive's projected width, so the layout
//  reserves its height above (both scene branches shrink the rect they
//  compose into by exactly that much) and the drives never sit on it.
//
//  A long name ends in an ellipsis, fitted against the text renderer's
//  measurement, and scrolls whole while the pointer is on it.
//
//  Fullscreen shows no labels: the picture owns the client and the drives are
//  only briefly on screen in the overlay strip, which has its own tooltip.
//
//  A theme with no 3D drives shows none either, and that has to be asked
//  rather than inferred from the composition. The composition is not cleared
//  when the theme changes, so its drive rects stay valid and the labels went
//  on hanging under drives that were no longer drawn, beside the flat
//  widgets' own labels.
//
//  Windowed, the labels ride the ORBIT: they re-hang under each drive's
//  projected bounds on every composition pass, so they stay legible from
//  whatever angle the inspection orbit is showing rather than vanishing the
//  moment the camera moves.
//
//  ON THE DESK THE NAME IS SCENE GEOMETRY, in the strip it stays chrome, and
//  what decides is whether anything can get in front of the drive. Orbit the
//  desk and the monitor comes between the camera and a drive, so the name
//  has to be something the depth buffer can cut. The overlay strip is a bare
//  row with nothing in front of it, so a chrome label there is occluded by
//  nothing and costs no texture.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncSceneDriveLabels()
{
    // FULLSCREEN AND AUTO-HIDE LABEL THE STRIP'S DRIVES, not the desk's: the
    // overlay is the only place drives appear there, and a drive worth
    // revealing is worth labeling. Its composition is the strip's, and the
    // labels come and go with the slide.
    bool                          stripOn = m_shell.AreDrivesOnStrip();
    bool                          onStrip = stripOn && m_stripRectPx.bottom > m_stripRectPx.top &&
                                            (m_stripComp.driveCount > 0 || m_stripComp.extraCount > 0);
    const DeskSceneComposition &  comp    = onStrip ? m_stripComp : m_deskScene.Composition();
    bool                          visible = m_shell.DeskSceneActive() && (!stripOn || onStrip);
    float                         fontDip = s_kSceneDriveLabelFontDip;
    // Nothing is in front of the drives on the strip or in the band, so their
    // disk labels are chrome text. On the desk they are drawn in the scene.
    bool                                          inBand    = IsDriveRowInBand();
    bool                                          inScene   = visible && !onStrip && !inBand;
    std::array<std::wstring, 2>                   names;
    std::array<std::wstring, s_kSceneLabelCount>  fullNames;
    int                                           halfW     = GetSceneLabelHalfWidthPx (comp);
    int                                           stripH    = m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
    int                                           gapPx     = m_shell.m_scaler.ToPx (s_kSceneDriveLabelGapDp);
    SIZE                                          cellPx    = { halfW * 2, stripH };
    IDxuiTextRenderer                           * text      = (m_shell.m_host != nullptr) ? m_shell.m_host->GetTextRenderer() : nullptr;
    float                                         fontPx    = fontDip * (float) m_shell.m_scaler.GetDpi() / (float) s_kBaseDpi;
    bool                                          hoverOnly = !onStrip && !inBand && !m_shell.IsDeskSlideActive();



    for (int i = 0; i < (int) m_sceneDriveLabel.size(); i++)
    {
        std::wstring &  name     = names[i];
        RECT            rc       = {};
        RECT            nameRc   = {};
        RECT            iconRc   = {};
        RECT            iconHit  = {};
        bool            showIcon = false;

        if (visible && i < comp.driveCount && comp.driveRectPx[i].right > comp.driveRectPx[i].left)
        {
            name = std::filesystem::path (m_shell.GetShownDriveStatus().GetBay (6, i).path).filename().wstring();

            // THE PADLOCK RIDES THE NAME, not the drive. It had been a brass
            // badge stamped on the faceplate -- on a case whose whole job is
            // to look like 1983 hardware, and no Disk II ever wore one. Here
            // it is what it actually is: a fact about the MOUNTED IMAGE,
            // sitting beside that image's name.
            //
            // Ahead of the truncation on purpose. Truncation eats the TAIL,
            // so a badge at the head survives however long the name is, and
            // nothing downstream has to keep it out of the ellipsis by hand.
            if (!name.empty() && m_shell.m_disks->GetDriveWidgetState()[i].writeProtect.Any())
            {
                name = std::wstring (s_kpszLock) + L" " + name;
            }
        }

        // A FIXED TYPE SIZE, NOT SCENE GEOMETRY. Standing the name on the
        // desk let it foreshorten and scale with the pose, which reads well
        // until the desk is small -- and then the one thing on screen whose
        // whole job is to be READ is the thing too small to read. Worse,
        // zoomed in it left the viewport entirely and could not be panned
        // back, because it hung off the drive rather than off the window.
        //
        // So it is chrome again: the same size wherever the scene is posed,
        // hung off the drive's projected anchor -- one model point rather
        // than the drive's swelling bounds, so it rides the orbit rigidly.
        //
        if (!name.empty())
        {
            rc.left   = comp.driveLabelPx[i].x - halfW;
            rc.right  = comp.driveLabelPx[i].x + halfW;
            rc.top    = comp.driveLabelPx[i].y + gapPx;
            rc.bottom = rc.top + stripH;
        }

        // THE INFO ICON TRAILS THE NAME, so unlike the padlock it is not part
        // of the string, which would scroll it away with a long name. It takes
        // its own share of the strip and, on the desk, its own baked cell and
        // quad.
        nameRc   = rc;
        showIcon = !name.empty() && m_shell.m_disks->GetDriveWidgetState()[i].wozConflict && text != nullptr;

        if (showIcon)
        {
            PlaceSceneNameAndIcon (*text, name, fontPx, rc, nameRc, iconRc, iconHit);
            showIcon = !IsRectEmpty (&iconRc);
        }

        m_sceneLabelSpan[i]                      = SceneLabelSpan();
        m_sceneLabelSpan[kSceneInfoIconCell + i] = SceneLabelSpan();
        fullNames[kSceneInfoIconCell + i].clear();

        if (showIcon)
        {
            m_sceneLabelSpan[i]                      = { (nameRc.left + nameRc.right) / 2 - comp.driveLabelPx[i].x, nameRc.right - nameRc.left };
            m_sceneLabelSpan[kSceneInfoIconCell + i] = { (iconRc.left + iconRc.right) / 2 - comp.driveLabelPx[i].x, iconRc.right - iconRc.left };
            fullNames[kSceneInfoIconCell + i]        = s_kpszMdl2Info;
        }

        // A name too long for its strip ends in an ellipsis, except while the
        // pointer is on it, when the whole name scrolls. The fit test is the
        // marquee's: the strip's width less the glow on each side.
        if (i != m_sceneLabelHover && text != nullptr)
        {
            name = DxuiTextElide::ToWidth (*text, name, fontPx, DxuiTheme::kBodyFace,
                                           (float) (nameRc.right - nameRc.left) - 2.0f * DxuiShadowedText::kGlowReachPx,
                                           DxuiElide::Tail);
        }

        fullNames[i] = name;

        // On the strip a long name scrolls under the pointer, as on the desk,
        // whose baked names keep their own periods.
        if (onStrip || inBand)
        {
            SetStripLabelMarquee (m_sceneDriveLabel[i], i, name, nameRc);
        }

        m_sceneDriveLabel[i].SetText        (name);
        m_sceneDriveLabel[i].SetFontSizeDip (fontDip);
        m_sceneDriveLabel[i].SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        m_sceneDriveLabel[i].Layout         (nameRc, m_shell.m_scaler);
        m_sceneDriveLabel[i].SetVisible     (!name.empty() && !inScene && !IsBelowStripArea (rc, onStrip) && (!hoverOnly || m_sceneLabelHover == i));

        m_sceneDriveInfoIcon[i].SetText        (s_kpszMdl2Info);
        m_sceneDriveInfoIcon[i].SetFontFace    (DriveWidget::kInfoIconFamily);
        m_sceneDriveInfoIcon[i].SetFontSizeDip (fontDip);
        m_sceneDriveInfoIcon[i].SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        m_sceneDriveInfoIcon[i].Layout         (iconRc, m_shell.m_scaler);
        m_sceneDriveInfoIcon[i].SetVisible     (showIcon && !inScene && !IsBelowStripArea (rc, onStrip) && (!hoverOnly || m_sceneLabelHover == i));

        // The icon's own tooltip target, ahead of the name's.
        m_sceneInfoIconRect[i] = showIcon ? iconHit : RECT{};

        // THE RECT STAYS HONEST EITHER WAY. It anchors the write-protect
        // tooltip and spans the strip the name was given: the name's quad,
        // and the info icon's when it shows. The icon's own target is tested
        // first, so the pointer on the icon gets the icon's tooltip.
        m_sceneDriveLabelRect[i] = name.empty() ? RECT{} : rc;
    }

    // The recorder's labels work like the drives' labels: the same bake, the
    // same halo, quads and scroll under the pointer -- its tape name,
    // the counter under it, and the name of the key under the pointer.
    if (visible && comp.hasRecorder != 0 && m_deskScene.HasRecorder() && m_shell.m_tapeDeck->IsRecorderOnDesk())
    {
        TapeDeckView  view = m_shell.m_tapeDeck->GetTapeView();

        fullNames[s_kSceneTapeNameCell] = TapeDeckWidget::GetDisplayName (view);

        // The title written on the cassette is the tape's file name, without
        // its extension, as someone would have written it on the label.
        if (view.transport != TapeTransport::Empty)
        {
            fullNames[s_kSceneCounterCell]  = TapeDeckWidget::FormatTime (view.positionSeconds) + L" / " +
                                              TapeDeckWidget::FormatTime (view.lengthSeconds);
            fullNames[s_kSceneCassetteCell] = std::filesystem::path (view.path).stem().wstring();
        }

        if (m_recorderHoverKey >= 0 && m_recorderHoverKey < (int) DeskSceneModel::kRecorderKeyCount)
        {
            fullNames[s_kSceneKeyCell] = TapeDeckWidget::GetControlLabel ((size_t) m_recorderHoverKey);
        }
        else if (m_recorderHoverKey == s_kVolumeWheelLabelKey)
        {
            fullNames[s_kSceneKeyCell] = FormatTapeVolumeTip (m_shell.m_audio->GetTapeSource().GetVolume());
        }
    }

    // Each drive's caption, and an extra drive's disk name, on the desk.
    if (inScene)
    {
        SetSceneCaptionNames (comp, fullNames);
    }

    // On the desk, a drive's names show only while the pointer is on it.
    // In the dock they show all the time.
    for (int i = 0; hoverOnly && i < (int) m_sceneDriveLabel.size(); i++)
    {
        if (m_sceneLabelHover != i)
        {
            fullNames[(size_t) i].clear();
            fullNames[(size_t) (kSceneInfoIconCell + i)].clear();
            fullNames[(size_t) (s_kSceneCaptionCell + i)].clear();
        }
    }

    // The labels of an extra drive left on the desk, outside the dock, are
    // drawn only under the pointer, even while the dock is up.
    for (int i = 0; !onStrip && i < kMaxDeskExtras; i++)
    {
        bool  isDocked = !hoverOnly && i < comp.extraCount && comp.extraDocked[i] != 0;

        if (!isDocked && m_sceneLabelHover != s_kSceneExtraNameCell + i)
        {
            fullNames[(size_t) (s_kSceneExtraNameCell + i)].clear();
            fullNames[(size_t) (s_kSceneExtraCaptionCell + i)].clear();
        }
    }

    SyncStripTapeLabels  (comp, onStrip, fullNames);
    SyncStripExtraLabels (comp, onStrip, visible && (onStrip || inBand));
    SyncFocusOutline();

    if (inScene)
    {
        SyncSceneDiskLabelQuads (fullNames, cellPx, gapPx);
    }
    else
    {
        ClearSceneDiskLabels();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncStripTapeLabels
//
//  The recorder's names on the fullscreen strip, where they are chrome as
//  the drives' are: the tape name under the recorder's front edge with the
//  counter under it, and the name of the key under the pointer under that
//  key. Hidden everywhere else, where the desk bakes them instead.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncStripTapeLabels (const DeskSceneComposition                       & comp,
                                          bool                                               onStrip,
                                          const std::array<std::wstring, s_kSceneLabelCount> & names)
{
    static constexpr int  kCells[3] = { s_kSceneTapeNameCell, s_kSceneCounterCell, s_kSceneKeyCell };
    int                   halfW     = GetSceneLabelHalfWidthPx (comp);
    int                   stripH    = m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
    int                   gapPx     = m_shell.m_scaler.ToPx (s_kSceneDriveLabelGapDp);



    for (size_t i = 0; i < m_stripTapeLabel.size(); i++)
    {
        int           cell      = kCells[i];
        int           key       = (cell == s_kSceneKeyCell) ? m_recorderHoverKey : -1;
        std::wstring  name      = onStrip ? names[(size_t) cell] : std::wstring();
        float         anchor[3] = {};
        float         screen[2] = {};
        RECT          rc        = {};

        if (!name.empty() && GetRecorderLabelAnchor (comp, key, anchor) &&
            SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
        {
            rc.left   = (LONG) screen[0] - halfW;
            rc.right  = (LONG) screen[0] + halfW;
            rc.top    = (LONG) screen[1] + gapPx + ((cell == s_kSceneCounterCell) ? stripH : 0);
            rc.bottom = rc.top + stripH;
        }
        else
        {
            name.clear();
        }

        if (onStrip)
        {
            SetStripLabelMarquee (m_stripTapeLabel[i], cell, name, rc);
        }

        m_stripTapeLabel[i].SetText        (name);
        m_stripTapeLabel[i].SetFontSizeDip (s_kSceneDriveLabelFontDip);
        m_stripTapeLabel[i].SetAlign       (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        m_stripTapeLabel[i].Layout         (rc, m_shell.m_scaler);
        m_stripTapeLabel[i].SetVisible     (!name.empty() && !IsBelowStripArea (rc, onStrip));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncFocusOutline
//
//  The scene draws the recorder, so no control paints a focus mark on it. A
//  docked device is a flat widget, which paints its focus mark itself. The
//  scene's drives don't take focus.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncFocusOutline()
{
    bool                          stripOn = m_shell.AreDrivesOnStrip();
    bool                          onStrip = stripOn && m_stripRectPx.bottom > m_stripRectPx.top;
    const DeskSceneComposition &  comp    = onStrip ? m_stripComp : m_deskScene.Composition();
    ChromeFocusOrder              order   = m_shell.GetChromeFocusOrder();
    int                           stop    = m_shell.m_chromeFocusIndex;
    RECT                          rc      = {};



    if (m_shell.DeskSceneActive() && (!stripOn || onStrip) &&
        order.IsTape (stop) && comp.hasRecorder != 0 && m_shell.m_tapeDeck->IsRecorderOnDesk())
    {
        rc = comp.recorderRectPx;
    }

    m_focusOutline.Layout     (rc, m_shell.m_scaler);
    m_focusOutline.SetVisible (!IsRectEmpty (&rc));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SetStripLabelMarquee
//
//  A strip label whose name is too long for its rect is shown whole and
//  scrolled while the pointer is on it, by the same clock and the same
//  measure the desk's baked names use, so the two read alike. One that fits
//  is the ordinary centered line.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SetStripLabelMarquee (DxuiShadowedText & label, int cell, const std::wstring & name, const RECT & rc)
{
    HRESULT              hr     = E_FAIL;
    IDxuiTextRenderer *  text   = (m_shell.m_host != nullptr) ? m_shell.m_host->GetTextRenderer() : nullptr;
    float                fontPx = s_kSceneDriveLabelFontDip * (float) m_shell.m_scaler.GetDpi() / (float) s_kBaseDpi;
    float                textW  = 0.0f;
    float                textH  = 0.0f;
    float                period = 0.0f;
    int64_t              nowMs  = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                      std::chrono::steady_clock::now().time_since_epoch()).count();



    if (text != nullptr && !name.empty())
    {
        hr = text->MeasureString (name.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);
    }

    if (SUCCEEDED (hr) && textW > (float) (rc.right - rc.left) - 2.0f * DxuiShadowedText::kGlowReachPx)
    {
        period = ceilf (textW + (float) m_shell.m_scaler.ToPx (s_kSceneLabelScrollGapDp));
    }

    m_sceneDiskLabelPeriod[(size_t) cell] = period;

    label.SetMarquee (period, (period > 0.0f) ? GetSceneLabelScrollPx (cell, nowMs) : 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryGetExtraFront
//
//  The box whose lowest-y side is the front of extra drive `index`, and its
//  place in the scene. For the Apple /// that is the built-in drive's front,
//  not the front of the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryGetExtraFront (const DeskSceneComposition & comp, int index, float outMin[3], float outMax[3], float outWorld[16]) const
{
    bool  isFound = index >= 0 && index < comp.extraCount && index < kMaxDeskExtras &&
                    m_deskScene.GetExtraModelBounds (index, outMin, outMax);



    if (isFound && m_deskScene.GetExtraDrive (index).model == DeskDriveModel::Apple3Body)
    {
        DeskSceneHitTester::GetApple3DriveFront (comp.extraWorld[index], outWorld, outMin, outMax);
    }
    else if (isFound)
    {
        memcpy (outWorld, comp.extraWorld[index], sizeof (float) * 16);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsOverDriveFront
//
//  Model space is X right, Y back from the front, Z up, so the front face
//  is the rectangle at the model's lowest y.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsOverDriveFront (const DeskSceneComposition & comp, bool isExtra, int index, int xPx, int yPx) const
{
    static constexpr float    kFront[3]    = { 0.0f, -1.0f, 0.0f };
    float                     boundsMin[3] = {};
    float                     boundsMax[3] = {};
    float                     extra[16]    = {};
    const float             * world        = nullptr;
    float                     center[3]    = {};
    float                     normal[3]    = {};
    float                     screen[4][2] = {};
    bool                      isMade       = false;
    bool                      isInside     = true;
    float                     side         = 0.0f;



    if (isExtra)
    {
        isMade = TryGetExtraFront (comp, index, boundsMin, boundsMax, extra);
        world  = extra;
    }
    else if (index >= 0 && index < comp.driveCount && index < 2)
    {
        m_deskScene.DriveModel().BoundsMin (boundsMin);
        m_deskScene.DriveModel().BoundsMax (boundsMax);
        world  = comp.driveWorld[index];
        isMade = true;
    }

    // Corners in order around the face: bottom-left, bottom-right,
    // top-right, top-left.
    for (int corner = 0; isMade && corner < 4; corner++)
    {
        float  model[3] = { (corner == 1 || corner == 2) ? boundsMax[0] : boundsMin[0],
                            boundsMin[1],
                            (corner >= 2) ? boundsMax[2] : boundsMin[2] };
        float  worldPt[3] = {};
        float  px[2]      = {};

        isMade = SceneCamera::TransformPoint (world, model, worldPt) &&
                 SceneCamera::ProjectToScreen (comp.viewProj, worldPt, comp.viewportPx, px);

        for (int axis = 0; isMade && axis < 3; axis++)
        {
            center[axis] += worldPt[axis] * 0.25f;
        }

        screen[corner][0] = px[0];
        screen[corner][1] = px[1];
    }

    if (!isMade)
    {
        return false;
    }

    SceneCamera::TransformVector (world, kFront, normal);

    if (DeskSceneLayout::GetFacing (comp.viewProj, center, normal) <= 0.0f)
    {
        return false;
    }

    // Inside a convex quad: the point is on the same side of all four edges.
    for (int edge = 0; isInside && edge < 4; edge++)
    {
        const float  * a     = screen[edge];
        const float  * b     = screen[(edge + 1) % 4];
        float          cross = (b[0] - a[0]) * ((float) yPx - a[1]) - (b[1] - a[1]) * ((float) xPx - a[0]);

        if (side == 0.0f)
        {
            side = cross;
        }
        else if (cross * side < 0.0f)
        {
            isInside = false;
        }
    }

    return isInside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::UpdateSceneLabelHover
//
//  Which desk drive the pointer is on, by its face or its name, so that
//  drive's name can scroll. Returns whether that changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::UpdateSceneLabelHover (int x, int y, int64_t nowMs)
{
    // In fullscreen and with auto-hide on, the disk labels are under the
    // strip's drives, while the strip is up.
    bool                          stripOn = m_shell.AreDrivesOnStrip();
    bool                          onStrip = stripOn && m_stripRectPx.bottom > m_stripRectPx.top;
    const DeskSceneComposition &  comp    = onStrip ? m_stripComp : m_deskScene.Composition();
    POINT                         pt      = { x, y };
    int                           hovered = -1;
    bool                          changed = false;



    // On the desk, the ray test picks the drive, as a click does. The projected
    // rectangles overlap in a stack: the //c's covers every drive on it.
    if (m_shell.DeskSceneActive() && !stripOn && !IsDriveRowInBand())
    {
        float           extraT = 0.0f;
        int             extra  = GetExtraAt (x, y, extraT);
        SceneHitResult  hit    = DeskSceneHit (x, y);

        // A drive's name is drawn only while the pointer is on the drive's
        // front, so it is hidden whenever the front is turned away.
        if (extra >= 0 && extra < kMaxDeskExtras && GetExtraUnder (hit, x, y) == extra)
        {
            if (IsOverDriveFront (comp, true, extra, x, y))
            {
                hovered = s_kSceneExtraNameCell + extra;
            }
        }
        else if (hit.target == SceneHitResult::Target::Drive && hit.driveIndex >= 0 && hit.driveIndex < comp.driveCount &&
                 IsOverDriveFront (comp, false, hit.driveIndex, x, y))
        {
            hovered = hit.driveIndex;
        }

        if (hovered < 0 && (PtInRect (&comp.recorderRectPx, pt) || PtInRect (&m_sceneTapeNameRect, pt)))
        {
            hovered = s_kSceneTapeNameCell;
        }
    }
    else if (m_shell.DeskSceneActive() && (onStrip || IsDriveRowInBand()))
    {
        for (int i = 0; i < comp.driveCount && i < (int) m_sceneDriveLabelRect.size(); i++)
        {
            if (PtInRect (&comp.driveRectPx[i], pt) || PtInRect (&m_sceneDriveLabelRect[i], pt))
            {
                hovered = i;
                break;
            }
        }

        for (int i = 0; hovered < 0 && i < comp.extraCount && i < kMaxDeskExtras; i++)
        {
            if (PtInRect (&comp.extraRectPx[i], pt))
            {
                hovered = s_kSceneExtraNameCell + i;
            }
        }

        if (hovered < 0 && (PtInRect (&comp.recorderRectPx, pt) || PtInRect (&m_sceneTapeNameRect, pt)))
        {
            hovered = s_kSceneTapeNameCell;
        }
    }

    changed = hovered != m_sceneLabelHover;

    if (changed)
    {
        m_sceneLabelHover   = hovered;
        m_sceneLabelHoverMs = nowMs;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetSceneLabelScrollPx
//
//  How far along its double bake a desk name's window has slid: zero for a
//  name that fits or a drive the pointer is not on.
//
////////////////////////////////////////////////////////////////////////////////

float ShellDeskScene::GetSceneLabelScrollPx (int drive, int64_t nowMs)
{
    // The hover label is on the drive under the pointer, so it scrolls from
    // when the pointer moved onto that drive.
    float      period   = m_sceneDiskLabelPeriod[(size_t) drive];
    float      speed    = (float) m_shell.m_scaler.ToPx (1) * s_kSceneLabelScrollDipPerSec;
    int64_t    scrollMs = 0;
    bool       isHover  = drive == s_kSceneHoverCell;
    int64_t  & startMs  = isHover ? m_hoverLabelMs : m_sceneLabelHoverMs;



    if ((!isHover && drive != m_sceneLabelHover) || period <= 0.0f || speed <= 0.0f)
    {
        return 0.0f;
    }

    // Finished and still under the pointer: go again after the hold.
    scrollMs = (int64_t) (period / speed * 1000.0f);

    if (nowMs - (startMs + scrollMs) >= s_kSceneLabelScrollHoldMs)
    {
        startMs = nowMs;
    }

    return TapeDeckWidget::GetMarqueeOffset (nowMs, startMs, period, speed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncRecorderKeys
//
//  Positions the desk recorder's keys as they are latched (LatchRecorderKeys):
//  Record, Rewind, Fast-forward and Play stay down from the press until Stop,
//  Eject or a reset, whatever the tape does meanwhile. Stop and Eject dip for
//  a moment when clicked. Returns whether a key is still moving.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::SyncRecorderKeys (int64_t nowMs)
{
    constexpr float                                       kTravelMm = 6.0f;   // how far a key goes down
    constexpr int64_t                                     kDipMs    = 160;   // held down long enough to reach the bottom
    constexpr size_t                                      kRecord   = 0, kRewind = 1, kForward = 2, kPlay = 3;
    TapeDeckView                                          view      = m_shell.m_tapeDeck->GetTapeView();
    TapeTransport                                         transport = view.transport;
    std::array<float, DeskSceneModel::kRecorderKeyCount>  depths    = {};
    bool                                                  dipping   = false;



    // A reset, a power cycle or an empty deck releases every key, and so does
    // a Stop or Eject press once the key has reached the bottom of its stroke.
    if (m_shell.m_machine.GetTape().GetResetCount() != m_seenTapeResets || transport == TapeTransport::Empty ||
        (m_shell.m_tapeDeck->GetKeyReleaseAtMs() != 0 && nowMs >= m_shell.m_tapeDeck->GetKeyReleaseAtMs()))
    {
        m_seenTapeResets      = m_shell.m_machine.GetTape().GetResetCount();
        m_shell.m_tapeDeck->SetKeyReleaseAtMs (0);
        m_shell.m_tapeDeck->GetKeyLatches().fill (false);
    }

    // A key is released when the deck stops by itself -- auto stop, or the
    // end of a load -- as the real mechanism does. A press of Stop or Eject is
    // handled above, after its own stroke.
    {
        bool  wasMoving = m_seenTransport != TapeTransport::Empty && m_seenTransport != TapeTransport::Stopped;

        if (wasMoving && transport == TapeTransport::Stopped && m_shell.m_tapeDeck->GetKeyReleaseAtMs() == 0)
        {
            m_shell.m_tapeDeck->GetKeyLatches().fill (false);
        }

        m_seenTransport = transport;
    }

    // The Rewind or Fast-forward key is released once the tape has reached
    // the end it was moving toward and stopped there.
    if (m_shell.m_tapeDeck->GetKeyLatches()[kRewind] && transport != TapeTransport::Rewinding && view.positionSeconds <= 0.0)
    {
        m_shell.m_tapeDeck->GetKeyLatches()[kRewind] = false;
    }

    if (m_shell.m_tapeDeck->GetKeyLatches()[kForward] && transport != TapeTransport::FastForwarding &&
        view.positionSeconds >= view.lengthSeconds)
    {
        m_shell.m_tapeDeck->GetKeyLatches()[kForward] = false;
    }

    dipping = m_shell.m_tapeDeck->GetKeyReleaseAtMs() != 0 || m_recorderHeldKey >= 0;

    for (size_t key = 0; key < depths.size(); key++)
    {
        depths[key] = (m_shell.m_tapeDeck->GetKeyLatches()[key] || (int) key == m_recorderHeldKey) ? kTravelMm : 0.0f;
    }

    for (size_t key = 0; key < depths.size(); key++)
    {
        int64_t  since = nowMs - m_recorderKeyDipMs[key];

        if (m_recorderKeyDipMs[key] != 0 && since >= 0 && since < kDipMs)
        {
            depths[key] = kTravelMm;
            dipping     = true;
        }
    }

    // A key is pushed down and springs back. Going down it starts slow and
    // speeds up to the bottom, as under a finger; coming up it returns fast
    // and at an even speed, as a spring sends it.
    {
        constexpr float  kDownMs  = (float) ShellTapeDeck::kRecorderKeyDownMs;
        constexpr float  kUpMs    = 35.0f;     // a full stroke back up
        float            elapsed  = (m_recorderKeyStepMs == 0) ? 0.0f : clamp ((float) (nowMs - m_recorderKeyStepMs), 0.0f, 100.0f);

        m_recorderKeyStepMs = nowMs;

        for (size_t key = 0; key < depths.size(); key++)
        {
            float &    shown = m_recorderKeyShownMm[key];
            int64_t &  start = m_recorderKeyDownMs[key];

            if (depths[key] > 0.0f)
            {
                float  p = 0.0f;

                if (start == 0)
                {
                    start                      = nowMs;
                    m_recorderKeyDownFrom[key] = shown;
                }

                p     = min (1.0f, (float) (nowMs - start) / kDownMs);
                shown = m_recorderKeyDownFrom[key] + (kTravelMm - m_recorderKeyDownFrom[key]) * p * p;
            }
            else
            {
                start = 0;
                shown = max (0.0f, shown - kTravelMm * elapsed / kUpMs);
            }

            dipping = dipping || shown != depths[key];
        }
    }

    // The door stands open with no tape in -- after Eject, or before the
    // first tape -- and closes over one. It eases both ways, and the cassette
    // behind it goes and comes with the tape.
    {
        constexpr float  kOpenMs   = 320.0f;
        constexpr float  kOpenRad  = 35.0f * 3.14159265f / 180.0f;
        bool             isEmpty   = transport == TapeTransport::Empty;
        float            elapsed   = (m_recorderLidStepMs == 0) ? 0.0f : clamp ((float) (nowMs - m_recorderLidStepMs), 0.0f, 100.0f);
        float            p         = 0.0f;

        m_recorderLidStepMs = nowMs;
        m_recorderLidOpen   = clamp (m_recorderLidOpen + (isEmpty ? 1.0f : -1.0f) * elapsed / kOpenMs, 0.0f, 1.0f);
        p                   = m_recorderLidOpen * m_recorderLidOpen * (3.0f - 2.0f * m_recorderLidOpen);
        dipping             = dipping || (m_recorderLidOpen > 0.0f && m_recorderLidOpen < 1.0f);

        m_deskScene.SetRecorderLid (kOpenRad * p, !isEmpty);
    }

    // The spindles turn while the tape moves: clockwise from above to play,
    // record or fast-forward, the other way to rewind, and faster for
    // fast-forward or rewind.
    {
        constexpr float  kPlayRadPerMs = 2.0f * 3.14159265f * 0.75f / 1000.0f;   // three quarters of a turn a second
        constexpr float  kWindRadPerMs = 2.0f * 3.14159265f * 5.0f  / 1000.0f;   // five turns a second
        float            elapsed       = (m_recorderReelStepMs == 0) ? 0.0f : clamp ((float) (nowMs - m_recorderReelStepMs), 0.0f, 100.0f);
        float            rate          = 0.0f;

        switch (transport)
        {
            case TapeTransport::Playing:
            case TapeTransport::Recording:      rate =  kPlayRadPerMs; break;
            case TapeTransport::FastForwarding: rate =  kWindRadPerMs; break;
            case TapeTransport::Rewinding:      rate = -kWindRadPerMs; break;
            default:                            break;
        }

        m_recorderReelStepMs = nowMs;
        m_recorderReelRad    = fmodf (m_recorderReelRad + rate * elapsed, 2.0f * 3.14159265f);
        dipping              = dipping || rate != 0.0f;

        m_deskScene.SetRecorderReelTurn (m_recorderReelRad);
    }

    m_deskScene.SetRecorderKeyDepths (m_recorderKeyShownMm);

    return dipping;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncSceneTapeLabel
//
//  The desk recorder's tape name, with its counter under it, hung below the
//  recorder's front edge as the drives' names hang below theirs: the name
//  opens the picker and the counter the position dialog. Re-hung every frame,
//  since the counter runs and the orbit moves the recorder.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncSceneTapeLabel()
{
    // In fullscreen and with auto-hide on, the recorder is on the strip, while
    // the strip is up.
    bool                          stripOn   = m_shell.AreDrivesOnStrip();
    bool                          onStrip   = stripOn && m_stripRectPx.bottom > m_stripRectPx.top;
    const DeskSceneComposition &  comp      = onStrip ? m_stripComp : m_deskScene.Composition();
    bool                          visible   = m_shell.DeskSceneActive() && (!stripOn || onStrip) &&
                                              comp.hasRecorder != 0 && m_deskScene.HasRecorder() &&
                                              m_shell.m_tapeDeck->IsRecorderOnDesk();
    TapeDeckView                  view      = m_shell.m_tapeDeck->GetTapeView();
    float                         anchor[3] = {};
    float                         screen[2] = {};
    int                           halfW     = GetSceneLabelHalfWidthPx (comp);
    int                           stripH    = m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
    int                           gapPx     = m_shell.m_scaler.ToPx (s_kSceneDriveLabelGapDp);
    std::wstring                  shown;



    m_sceneTapeNameRect    = {};
    m_sceneTapeCounterRect = {};

    // Where the name and counter stand on screen, for the clicks on them.
    if (visible && GetRecorderLabelAnchor (comp, -1, anchor) &&
        SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
    {
        m_sceneTapeNameRect    = { (LONG) screen[0] - halfW, (LONG) screen[1] + gapPx,
                                   (LONG) screen[0] + halfW, (LONG) screen[1] + gapPx + stripH };
        m_sceneTapeCounterRect = { m_sceneTapeNameRect.left,  m_sceneTapeNameRect.bottom,
                                   m_sceneTapeNameRect.right, m_sceneTapeNameRect.bottom + stripH };
    }

    // The labels themselves are baked with the drives' names, so any change
    // to what they say -- the counter ticking, a key under the pointer --
    // re-runs that bake.
    if (visible)
    {
        shown = TapeDeckWidget::GetDisplayName (view) + L"|" +
                TapeDeckWidget::FormatTime (view.positionSeconds) + L"|" +
                std::to_wstring (m_recorderHoverKey) + L"|" + std::to_wstring ((int) view.transport) + L"|" +
                FormatTapeVolumeTip (m_shell.m_audio->GetTapeSource().GetVolume());
    }

    if (shown != m_sceneTapeLabelShown)
    {
        m_sceneTapeLabelShown = shown;
        SyncSceneDriveLabels();
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetRecorderLabelAnchor
//
//  The world point a recorder label hangs from: the middle of the recorder's
//  front edge at the desk for its tape name (key -1), or the front of a key
//  for that key's name.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::GetRecorderLabelAnchor (const DeskSceneComposition & comp, int key, float anchor[3])
{
    float  lo[3]    = {};
    float  hi[3]    = {};
    float  model[3] = {};



    if (key < 0)
    {
        m_deskScene.RecorderModel().BoundsMin (lo);
        m_deskScene.RecorderModel().BoundsMax (hi);

        model[0] = (lo[0] + hi[0]) * 0.5f;
        model[1] = lo[1];
        model[2] = lo[2];
    }
    else if (key < (int) DeskSceneModel::kRecorderKeyCount)
    {
        const float *  box = m_deskScene.RecorderModel().KeyBoxes() + key * 6;

        model[0] = (box[0] + box[3]) * 0.5f;
        model[1] = box[1];
        model[2] = box[2];
    }
    else if (key == s_kVolumeWheelLabelKey)
    {
        // Under the volume wheel, at the front of its rim.
        const float *  box = m_deskScene.RecorderModel().VolumeWheelBox();

        model[0] = (box[0] + box[3]) * 0.5f;
        model[1] = box[1];
        model[2] = box[2];
    }
    else
    {
        return false;
    }

    return SceneCamera::TransformPoint (comp.recorderWorld, model, anchor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetSceneLabelHalfWidthPx
//
//  Half the width every name under the devices gets: the full label width,
//  but never more than half the space between two neighbors' names, so a
//  small scene -- a narrow window, the fullscreen strip -- cannot run one
//  name into the next. What no longer fits scrolls under the pointer.
//
//  Stacked drives on the desk have no labels under them, so they count for
//  nothing here: their labels share one x, and counting them collapsed every
//  label to its margin, leaving only a padlock visible.
//
////////////////////////////////////////////////////////////////////////////////

int ShellDeskScene::GetSceneLabelHalfWidthPx (const DeskSceneComposition & comp)
{
    std::vector<float>  centers;
    float               anchor[3] = {};
    float               screen[2] = {};
    int                 halfW     = m_shell.m_scaler.ToPx (s_kSceneDriveLabelWidthDp) / 2;
    int                 margin    = m_shell.m_scaler.ToPx (s_kSceneLabelNeighborGapDp);



    for (int i = 0; i < comp.driveCount && (&comp == &m_stripComp || comp.extrasInRow != 0 || !AreDiskIiStacked()); i++)
    {
        // A drive built in to the Apple /// is not on screen by itself.
        if (!IsRectEmpty (&comp.driveRectPx[i]))
        {
            centers.push_back ((float) comp.driveLabelPx[i].x);
        }
    }

    for (int i = 0; i < comp.extraCount && comp.extrasInRow != 0; i++)
    {
        if (GetExtraLabelAnchor (comp, i, anchor) && SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
        {
            centers.push_back (screen[0]);
        }
    }

    if (comp.hasRecorder != 0 && m_deskScene.HasRecorder() && GetRecorderLabelAnchor (comp, -1, anchor) &&
        SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
    {
        centers.push_back (screen[0]);
    }

    std::sort (centers.begin(), centers.end());

    for (size_t i = 1; i < centers.size(); i++)
    {
        halfW = std::min (halfW, (int) ((centers[i] - centers[i - 1]) / 2.0f) - margin);
    }

    return std::max (halfW, margin);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryMakeSceneLabelQuad
//
//  Where a baked label stands: a drive's under the drive, the recorder's tape
//  name under its front edge with the counter under that, and a key's name
//  under the key.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryMakeSceneLabelQuad (const DeskSceneComposition & comp, int cell, const SIZE & cellPx,
                                            int gapPx, float corners[4][3])
{
    float  anchor[3] = {};
    bool   isIcon    = IsSceneIconCell (cell);
    int    drive     = isIcon ? cell - kSceneInfoIconCell : cell;
    SIZE   size      = { GetSceneLabelCellWidthPx (cell, cellPx), cellPx.cy };
    float  fontPx    = s_kSceneDriveLabelFontDip * (float) m_shell.m_scaler.GetDpi() / (float) s_kBaseDpi;
    int    dropPx    = isIcon ? (int) lroundf (fontPx * DriveWidget::kInfoIconDropEm) : 0;



    // The info icon after a drive's name hangs a little lower, so its ring
    // centers on the name's capitals rather than on its box.
    if (isIcon)
    {
        return TryMakeDriveRowQuad (comp, false, drive, 0, size, gapPx, m_sceneLabelSpan[(size_t) cell].offsetPx, corners, dropPx);
    }

    // A drive's disk name, and its caption on the row under it.
    if (cell < s_kSceneTapeNameCell)
    {
        return TryMakeDriveRowQuad (comp, false, cell, 0, size, gapPx, m_sceneLabelSpan[(size_t) cell].offsetPx, corners);
    }

    if (cell >= s_kSceneCaptionCell && cell < s_kSceneExtraNameCell)
    {
        return TryMakeDriveRowQuad (comp, false, cell - s_kSceneCaptionCell, 1, size, gapPx, 0, corners);
    }

    if (cell >= s_kSceneExtraNameCell)
    {
        return TryMakeDriveRowQuad (comp, true, (cell - s_kSceneExtraNameCell) % kMaxDeskExtras,
                                    (cell >= s_kSceneExtraCaptionCell) ? 1 : 0, size, gapPx, 0, corners);
    }

    if (cell == s_kSceneCassetteCell)
    {
        return TryMakeCassetteTitleQuad (comp, cellPx, corners);
    }

    if (cell == s_kSceneHoverCell)
    {
        return TryMakeHoverLabelQuad (comp, cellPx, corners);
    }

    if (comp.hasRecorder == 0 ||
        !GetRecorderLabelAnchor (comp, (cell == s_kSceneKeyCell) ? m_recorderHoverKey : -1, anchor))
    {
        return false;
    }

    return DeskSceneLayout::TryMakeLabelQuad (comp, anchor, cellPx,
                                              (cell == s_kSceneCounterCell) ? gapPx + cellPx.cy : gapPx,
                                              corners);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryMakeDriveRowQuad
//
//  One of a drive's two label rows: its disk's name (row 0) or its caption
//  (row 1). The rows hang under the drive, unless the row would land on
//  another device, as under a drive stacked on another, or the drive is the
//  Apple ///'s built-in one, with the keyboard under it. Then both rows lie
//  on the drive's front, centered on it, at the size they were baked. In
//  both places the quad moves `offsetXPx` right and `dropPx` down, which
//  puts the info icon after the name.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryMakeDriveRowQuad (const DeskSceneComposition & comp, bool isExtra, int index, int row,
                                          const SIZE & size, int gapPx, int offsetXPx, float corners[4][3], int dropPx) const
{
    float          anchor[3]    = {};
    float          screen[2]    = {};
    float          boundsMin[3] = {};
    float          boundsMax[3] = {};
    float          normal[3]    = {};
    float          center[3]    = {};
    float          topPx[2]     = {};
    float          rightPx[2]   = {};
    float          bottomPx[2]  = {};
    float          down[3]      = {};
    float          across[3]    = {};
    float          extra[16]    = {};
    const float  * world        = nullptr;
    int            rowGapPx     = gapPx + dropPx + row * size.cy;
    size_t         nameCell     = (size_t) (isExtra ? s_kSceneExtraNameCell + index : index);
    size_t         captionCell  = (size_t) (isExtra ? s_kSceneExtraCaptionCell + index : s_kSceneCaptionCell + index);
    bool           isAlone      = m_sceneDiskLabelText[(row == 1) ? nameCell : captionCell].empty();
    float          shift        = isAlone ? 0.0f : (float) row - 0.5f;
    POINT          rowPx        = {};
    bool           isCovered    = false;
    bool           isMade       = false;
    bool           isLow        = isExtra || m_shell.m_disks->GetFloppyModel() == DeskDriveModel::Disk3;
    bool           isBuiltIn    = false;
    float          heightFrac   = isLow ? DeskSceneLayout::kFaceLabelHeightFrac : DeskSceneLayout::kDiskIiFaceLabelHeightFrac;



    if (isExtra)
    {
        isMade    = GetExtraLabelAnchor (comp, index, anchor) && TryGetExtraFront (comp, index, boundsMin, boundsMax, extra);
        world     = extra;
        isBuiltIn = isMade && m_deskScene.GetExtraDrive (index).model == DeskDriveModel::Apple3Body;
    }
    else if (index >= 0 && index < comp.driveCount && index < 2)
    {
        anchor[0] = comp.driveLabelWorld[index][0];
        anchor[1] = comp.driveLabelWorld[index][1];
        anchor[2] = comp.driveLabelWorld[index][2];
        m_deskScene.DriveModel().BoundsMin (boundsMin);
        m_deskScene.DriveModel().BoundsMax (boundsMax);
        world  = comp.driveWorld[index];
        isMade = comp.driveRectPx[index].right > comp.driveRectPx[index].left;
    }

    if (!isMade || !SceneCamera::ProjectToScreen (comp.viewProj, anchor, comp.viewportPx, screen))
    {
        return false;
    }

    rowPx.x = (LONG) screen[0];
    rowPx.y = (LONG) screen[1] + rowGapPx + size.cy / 2;

    //  Rows that would run off the bottom of the scene go on the drive's
    //  front too, both of them, so the name and caption stay together. The
    //  dock is lifted to make room for its labels, so they stay under its
    //  drives.
    isCovered = !m_shell.IsDeskSlideActive() &&
                DeskSceneLayout::DoLabelRowsLeaveViewport (comp.viewportPx, (LONG) screen[1], gapPx, size.cy);

    // In the auto-hide dock the drives stand at different heights, so every
    // drive's rows go on its front, where they line up.
    isCovered = isCovered || isBuiltIn || m_shell.IsDeskSlideActive();

    for (int j = 0; j < comp.driveCount && j < 2; j++)
    {
        isCovered = isCovered || ((isExtra || j != index) && PtInRect (&comp.driveRectPx[j], rowPx));
    }

    for (int k = 0; k < comp.extraCount && k < kMaxDeskExtras; k++)
    {
        isCovered = isCovered || ((!isExtra || k != index) && comp.IsExtraShown (k) && comp.extraDocked[k] == 0 &&
                                  PtInRect (&comp.extraRectPx[k], rowPx));
    }

    if (isBuiltIn)
    {
        heightFrac = DeskSceneHitTester::kApple3DriveLabelHeightFrac;
    }

    if (!isCovered)
    {
        return DeskSceneLayout::TryMakeLabelQuad (comp, anchor, size, rowGapPx, corners, offsetXPx, world);
    }

    isMade = size.cy > 0 &&
             DeskSceneLayout::TryMakeFaceLabelQuad (world, boundsMin, boundsMax, (float) size.cx / (float) size.cy, corners, normal,
                                                    heightFrac) &&
             SceneCamera::ProjectToScreen (comp.viewProj, corners[0], comp.viewportPx, topPx) &&
             SceneCamera::ProjectToScreen (comp.viewProj, corners[1], comp.viewportPx, rightPx) &&
             SceneCamera::ProjectToScreen (comp.viewProj, corners[2], comp.viewportPx, bottomPx);

    if (isMade)
    {
        float  heightPx = std::hypot (bottomPx[0] - topPx[0], bottomPx[1] - topPx[1]);
        float  widthPx  = std::hypot (rightPx[0]  - topPx[0], rightPx[1]  - topPx[1]);
        float  grow     = (heightPx > 0.0f) ? (float) size.cy / heightPx : 1.0f;
        float  nudge    = (widthPx  > 0.0f) ? (float) offsetXPx / widthPx : 0.0f;
        float  drop     = shift + ((size.cy > 0) ? (float) dropPx / (float) size.cy : 0.0f);

        for (int axis = 0; axis < 3; axis++)
        {
            center[axis] = (corners[0][axis] + corners[3][axis]) * 0.5f;
            down[axis]   = (corners[2][axis] - corners[0][axis]) * grow;
            across[axis] = (corners[1][axis] - corners[0][axis]) * nudge;
        }

        // Grown in the face's plane to the baked height, then moved half a
        // row up for the name and half a row down for the caption. A caption
        // with no disk name above it is centered.
        for (int corner = 0; corner < 4; corner++)
        {
            for (int axis = 0; axis < 3; axis++)
            {
                corners[corner][axis] = center[axis] + (corners[corner][axis] - center[axis]) * grow + down[axis] * drop + across[axis];
            }
        }
    }

    return isMade;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetExtraLabelAnchor
//
//  An extra drive's labels hang from its front-bottom center, as a Disk II's
//  do, in its desk spot or in the dock. A hidden drive doesn't have labels.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::GetExtraLabelAnchor (const DeskSceneComposition & comp, int extra, float outAnchor[3]) const
{
    float  boundsMin[3] = {};
    float  boundsMax[3] = {};
    float  front[3]     = {};
    bool   isShown      = comp.IsExtraShown (extra) &&
                          m_deskScene.GetExtraModelBounds (extra, boundsMin, boundsMax);



    front[0] = (boundsMin[0] + boundsMax[0]) * 0.5f;
    front[1] = boundsMin[1];
    front[2] = boundsMin[2];

    return isShown && SceneCamera::TransformPoint (comp.extraWorld[extra], front, outAnchor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryMakeCassetteTitleQuad
//
//  The cassette's title lies flat on its label, in the recorder's own frame,
//  so it turns and foreshortens with the cassette as anything written on it
//  would. The cell's aspect ratio is kept: as tall as the writing area, unless that
//  would run it past the area's ends, centered either way. Top-left,
//  top-right, bottom-left, bottom-right as seen from the keys, where the
//  label's top is the far edge.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryMakeCassetteTitleQuad (const DeskSceneComposition & comp, const SIZE & cellPx, float corners[4][3])
{
    const float *  box    = m_deskScene.RecorderModel().CassetteTitleBox();
    float          areaW  = box[3] - box[0];
    float          areaD  = box[4] - box[1];
    LONG           cellW  = GetSceneLabelCellWidthPx  (s_kSceneCassetteCell, cellPx);
    LONG           cellH  = GetSceneLabelCellHeightPx (s_kSceneCassetteCell, cellPx);
    float          aspect = (cellH > 0) ? (float) cellW / (float) cellH : 0.0f;
    float          halfD  = areaD * 0.5f;
    float          halfW  = halfD * aspect;
    float          cx     = (box[0] + box[3]) * 0.5f;
    float          cy     = (box[1] + box[4]) * 0.5f;
    bool           isMade = comp.hasRecorder != 0 && areaW > 0.0f && areaD > 0.0f && aspect > 0.0f;



    if (halfW > areaW * 0.5f)
    {
        halfD *= (areaW * 0.5f) / halfW;
        halfW  = areaW * 0.5f;
    }

    for (int corner = 0; isMade && corner < 4; corner++)
    {
        float  model[3] = { (corner & 1) ? cx + halfW : cx - halfW,
                            (corner & 2) ? cy - halfD : cy + halfD,
                            box[5] };

        isMade = SceneCamera::TransformPoint (comp.recorderWorld, model, corners[corner]);
    }

    return isMade;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryMakeHoverLabelQuad
//
//  The hover label lies on the drive's front, a little proud of it, so it
//  turns with the drive, and the drive's case and anything in front of it
//  cover it. It fades out as the front turns edge-on and is not drawn from
//  behind.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryMakeHoverLabelQuad (const DeskSceneComposition & comp, const SIZE & cellPx, float corners[4][3])
{
    float          boundsMin[3] = {};
    float          boundsMax[3] = {};
    float          normal[3]    = {};
    float          center[3]    = {};
    float          topPx[2]     = {};
    float          bottomPx[2]  = {};
    float          extra[16]    = {};
    float          heightFrac   = DeskSceneLayout::kFaceLabelHeightFrac;
    const float *  world        = nullptr;
    LONG           cellW        = GetSceneLabelCellWidthPx  (s_kSceneHoverCell, cellPx);
    LONG           cellH        = GetSceneLabelCellHeightPx (s_kSceneHoverCell, cellPx);
    float          aspect       = (cellH > 0) ? (float) cellW / (float) cellH : 0.0f;
    bool           isMade       = false;



    m_hoverLabelAlpha = 0.0f;

    if (comp.IsExtraShown (m_hoverExtra) && TryGetExtraFront (comp, m_hoverExtra, boundsMin, boundsMax, extra))
    {
        world = extra;

        if (m_deskScene.GetExtraDrive (m_hoverExtra).model == DeskDriveModel::Apple3Body)
        {
            heightFrac = DeskSceneHitTester::kApple3DriveLabelHeightFrac;
        }
    }
    else if (m_hoverDiskIi >= 0 && m_hoverDiskIi < comp.driveCount)
    {
        m_deskScene.DriveModel().BoundsMin (boundsMin);
        m_deskScene.DriveModel().BoundsMax (boundsMax);
        world = comp.driveWorld[m_hoverDiskIi];
    }

    isMade = world != nullptr && DeskSceneLayout::TryMakeFaceLabelQuad (world, boundsMin, boundsMax, aspect, corners, normal, heightFrac);

    for (int axis = 0; isMade && axis < 3; axis++)
    {
        center[axis] = (corners[0][axis] + corners[3][axis]) * 0.5f;
    }

    // The quad is scaled in its plane until the name is as tall on screen as
    // it was baked, so every drive's name is the same size: fitted to the
    // face, a wider drive or a shorter name drew larger text, and a small
    // drive, such as one slid up in front of the monitor, too small to read.
    if (isMade && SceneCamera::ProjectToScreen (comp.viewProj, corners[0], comp.viewportPx, topPx) &&
                  SceneCamera::ProjectToScreen (comp.viewProj, corners[2], comp.viewportPx, bottomPx))
    {
        float  heightPx = std::hypot (bottomPx[0] - topPx[0], bottomPx[1] - topPx[1]);
        float  grow     = (heightPx > 0.0f) ? (float) cellH / heightPx : 1.0f;

        for (int corner = 0; corner < 4; corner++)
        {
            for (int axis = 0; axis < 3; axis++)
            {
                corners[corner][axis] = center[axis] + (corners[corner][axis] - center[axis]) * grow;
            }
        }
    }

    if (isMade)
    {
        m_hoverLabelAlpha = DeskSceneLayout::GetFaceLabelAlpha (DeskSceneLayout::GetFacing (comp.viewProj, center, normal));
    }

    return isMade && m_hoverLabelAlpha > 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SetSceneCaptionNames
//
//  Under each drive on the desk, its disk's name, or "Empty" in the caption
//  row when there is no disk. The drive's model and size are in its context
//  menu. A Disk II's name is the name strip's, so it has only a caption here.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SetSceneCaptionNames (const DeskSceneComposition                 & comp,
                                           std::array<std::wstring, s_kSceneLabelCount> & names) const
{
    constexpr LPCWSTR  kpszEmpty = L"(Empty)";
    int                extras    = std::min ({ comp.extraCount, m_deskScene.GetExtraCount(), kMaxDeskExtras });



    for (int i = 0; i < comp.driveCount && i < 2; i++)
    {
        if (comp.driveRectPx[i].right > comp.driveRectPx[i].left)
        {
            names[(size_t) (s_kSceneCaptionCell + i)] = m_shell.GetShownDriveStatus().GetBay (6, i).path.empty() ? kpszEmpty : L"";
        }
    }

    for (int i = 0; i < extras; i++)
    {
        const DeskDrive  & drive    = m_deskScene.GetExtraDrive (i);
        std::string        path     = GetDriveImagePath (drive);
        std::wstring       name     = path.empty() ? std::wstring() : fs::path (path).filename().wstring();
        float              front[3] = {};

        if (!GetExtraLabelAnchor (comp, i, front))
        {
            continue;
        }

        if (!name.empty() && IsDriveWriteProtected (drive))
        {
            name = std::wstring (s_kpszLock) + L" " + name;
        }

        names[(size_t) (s_kSceneExtraNameCell + i)]    = name;
        names[(size_t) (s_kSceneExtraCaptionCell + i)] = path.empty() ? kpszEmpty : L"";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SetHoverDrive
//
//  -1 for both clears it. Returns whether the drive changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::SetHoverDrive (int extraIndex, int diskIi)
{
    bool  isChanged = extraIndex != m_hoverExtra || diskIi != m_hoverDiskIi;



    if (isChanged)
    {
        m_hoverExtra   = extraIndex;
        m_hoverDiskIi  = diskIi;
        m_hoverLabelMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();

        SyncSceneDriveLabels();
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncSceneDiskLabelQuads
//
//  Puts both names in the scene: one baked texture, two camera-facing quads.
//
//  The texture is baked on a change; the quads are solved every pass. A name
//  changes when a disk is mounted; the quad changes whenever the camera
//  moves, because holding a constant pixel size at a moving distance is
//  exactly what it is for.
//
//  The two cells are stacked in one texture and each quad takes its own half
//  through its uv rect. Both halves are the same size, so drive 1's cell is
//  simply the second one down.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncSceneDiskLabelQuads (const std::array<std::wstring, s_kSceneLabelCount> & names,
                                              const SIZE                                         & cellPx,
                                              int                                                  gapPx)
{
    const DeskSceneComposition  & comp  = m_deskScene.Composition();
    IDxuiTextRenderer           * text  = (m_shell.m_host != nullptr) ? m_shell.m_host->GetTextRenderer() : nullptr;
    UINT                          texW  = 0;
    UINT                          texH  = 0;
    int64_t                       nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();



    if (text == nullptr || std::all_of (names.begin(), names.end(), [] (const std::wstring & n) { return n.empty(); }))
    {
        ClearSceneDiskLabels();
        return;
    }

    if (names != m_sceneDiskLabelText ||
        cellPx.cx != m_sceneDiskLabelCell.cx || cellPx.cy != m_sceneDiskLabelCell.cy)
    {
        if (!TryBakeSceneDiskLabels (names, cellPx))
        {
            ClearSceneDiskLabels();
            return;
        }
    }

    text->GetDrawToTextureSize (texW, texH);

    if (m_sceneDiskLabelSrv == nullptr || texW == 0 || texH == 0)
    {
        ClearSceneDiskLabels();
        return;
    }

    for (int i = 0; i < (int) names.size(); i++)
    {
        float  corners[4][3] = {};
        float  uv[4]         = {};

        if (names[i].empty() || !TryMakeSceneLabelQuad (comp, i, cellPx, gapPx, corners))
        {
            m_deskScene.SetDiskLabel (i, nullptr, nullptr, nullptr);
            continue;
        }

        // Against the texture's actual size, not the size the bake requested.
        // The renderer grows that texture and never shrinks it, so the cells
        // usually cover only part of it and a 0..1 mapping would stretch
        // whatever else is still in there across the name.
        //
        // A scrolling name slides its window along the double bake.
        {
            float  scroll = GetSceneLabelScrollPx (i, nowMs);

            float  top    = (float) GetSceneLabelCellTopPx (i, cellPx);
            float  height = (float) GetSceneLabelCellHeightPx (i, cellPx);

            uv[0] = scroll                        / (float) texW;
            uv[1] = top                           / (float) texH;
            uv[2] = (scroll + (float) GetSceneLabelCellWidthPx (i, cellPx)) / (float) texW;
            uv[3] = (top + height)                / (float) texH;
        }

        m_deskScene.SetDiskLabel (i, m_sceneDiskLabelSrv, corners, uv, (i == s_kSceneHoverCell) ? m_hoverLabelAlpha : 1.0f);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetSceneLabelCellTopPx
//
//  Where a label's cell starts in the baked texture. The cells are stacked
//  with a glow's reach of empty texture above and below each: a name's glow
//  spills past its cell, and with the cells touching that spill showed in
//  the next cell down as a hard dark band along its top.
//
////////////////////////////////////////////////////////////////////////////////

LONG ShellDeskScene::GetSceneLabelCellTopPx (int cell, const SIZE & cellPx)
{
    LONG  pad = (LONG) ceilf (DxuiShadowedText::kGlowReachPx);
    LONG  top = pad;



    for (int k = 0; k < cell; k++)
    {
        top += GetSceneLabelCellHeightPx (k, cellPx) + 2 * pad;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetSceneLabelCellHeightPx
//
//  Every cell is a name strip tall, except the cassette's title, which is
//  written larger across the label and gets a taller cell so its letters
//  keep their detail.
//
////////////////////////////////////////////////////////////////////////////////

LONG ShellDeskScene::GetSceneLabelCellHeightPx (int cell, const SIZE & cellPx)
{
    return (cell == s_kSceneCassetteCell) ? cellPx.cy * s_kCassetteCellTall : cellPx.cy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetSceneLabelCellWidthPx
//
//  The cassette's title cell takes the writing area's aspect ratio, its height
//  times the area's width over its depth, so the quad laid over the area
//  fills it exactly and each row lands on its ruled line. The other cells
//  are a name strip wide.
//
////////////////////////////////////////////////////////////////////////////////

LONG ShellDeskScene::GetSceneLabelCellWidthPx (int cell, const SIZE & cellPx) const
{
    const float *  box   = m_deskScene.RecorderModel().CassetteTitleBox();
    float          areaW = box[3] - box[0];
    float          areaD = box[4] - box[1];
    LONG           width = cellPx.cx;



    // A name sharing its strip with the info icon, and the icon itself.
    if (m_sceneLabelSpan[(size_t) cell].widthPx > 0)
    {
        width = m_sceneLabelSpan[(size_t) cell].widthPx;
    }
    else if (cell == s_kSceneCassetteCell && areaW > 0.0f && areaD > 0.0f)
    {
        width = (LONG) lroundf ((float) GetSceneLabelCellHeightPx (cell, cellPx) * areaW / areaD);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TryBakeSceneDiskLabels
//
//  Draws every label into one off-screen texture, stacked, and keeps the view.
//
//  One texture for the pair, because the text renderer has exactly one: its
//  view is replaced by the next BeginDrawToTexture, so baking a label per
//  drive leaves the first drive pointing at the second drive's name. Stacking
//  the cells is what makes a single bake serve both.
//
//  Painted with the same static, color and glow reach the chrome label uses,
//  so moving a name into the scene does not restyle it.
//
//  The shadow is baked in, not painted over the scene afterwards. The name is
//  geometry now and can be occluded; a halo laid on in screen space would
//  stay flat on the glass while the text it belongs to went behind the case.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TryBakeSceneDiskLabels (const std::array<std::wstring, s_kSceneLabelCount> & names,
                                             const SIZE                                         & cellPx)
{
    // Baked white, which is what the chrome label has always defaulted to;
    // the glow behind it is what separates it from the case.
    constexpr uint32_t           kLabelArgb = 0xFFFFFFFF;
    IDxuiTextRenderer         *  text       = (m_shell.m_host != nullptr) ? m_shell.m_host->GetTextRenderer() : nullptr;
    ID3D11ShaderResourceView  *  srv        = nullptr;
    float                        fontPx     = 0.0f;
    LONG                         bakeW      = cellPx.cx;
    HRESULT                      hr         = S_OK;



    if (text == nullptr || cellPx.cx <= 0 || cellPx.cy <= 0)
    {
        return false;
    }

    // The same DIP-to-pixel the chrome label paints at.
    fontPx = s_kSceneDriveLabelFontDip * (float) m_shell.m_scaler.GetDpi() / (float) s_kBaseDpi;

    // A name too long for its cell is baked whole, twice, a gap apart, so the
    // quad can slide its window along it and come back to the start without a
    // seam -- the flat widget's marquee, done in texture coordinates so
    // scrolling never re-bakes. The texture widens to hold it.
    for (int i = 0; i < (int) names.size(); i++)
    {
        float    textW     = 0.0f;
        float    textH     = 0.0f;
        HRESULT  hrMeasure = E_FAIL;

        m_sceneDiskLabelPeriod[i] = 0.0f;

        // The cassette's title never scrolls: it is sized to fit instead. Nor
        // does an info icon, whose cell is its own width.
        if (!names[i].empty() && i != s_kSceneCassetteCell && !IsSceneIconCell (i))
        {
            hrMeasure = text->MeasureString (names[i].c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);
        }

        if (SUCCEEDED (hrMeasure) && textW > (float) GetSceneLabelCellWidthPx (i, cellPx) - 2.0f * DxuiShadowedText::kGlowReachPx)
        {
            m_sceneDiskLabelPeriod[i] = ceilf (textW + (float) m_shell.m_scaler.ToPx (s_kSceneLabelScrollGapDp));
            bakeW = max (bakeW, GetSceneLabelCellWidthPx (i, cellPx) + (LONG) m_sceneDiskLabelPeriod[i]);
        }
    }

    bakeW = max (bakeW, GetSceneLabelCellWidthPx (s_kSceneCassetteCell, cellPx));

    hr = text->BeginDrawToTexture ((UINT) bakeW, (UINT) GetSceneLabelCellTopPx ((int) names.size(), cellPx));

    if (FAILED (hr))
    {
        return false;
    }

    for (int i = 0; i < (int) names.size(); i++)
    {
        float  period = m_sceneDiskLabelPeriod[i];
        float  glow   = DxuiShadowedText::kGlowReachPx;

        if (names[i].empty())
        {
            continue;
        }

        // The cassette's title is written, not captioned.
        if (i == s_kSceneCassetteCell)
        {
            TextRendererInkPen  pen (*text);

            InkWriter::Write (pen, names[i], 0.0f, (float) GetSceneLabelCellTopPx (i, cellPx),
                              (float) GetSceneLabelCellWidthPx (i, cellPx),
                              (float) GetSceneLabelCellHeightPx (i, cellPx));
            continue;
        }

        if (period <= 0.0f)
        {
            // The info icon's cell holds only the glyph, in the one font that
            // has it.
            DxuiShadowedText::PaintShadowed (*text, names[i].c_str(),
                                             0.0f, (float) GetSceneLabelCellTopPx (i, cellPx),
                                             (float) GetSceneLabelCellWidthPx (i, cellPx), (float) cellPx.cy,
                                             kLabelArgb, fontPx,
                                             IsSceneIconCell (i) ? DriveWidget::kInfoIconFamily : DxuiTheme::GetUiFace(),
                                             DxuiTextHAlign::Center, DxuiTextVAlign::Center,
                                             DxuiShadowedText::kGlowReachPx);
            continue;
        }

        for (float x : { glow, glow + period })
        {
            DxuiShadowedText::PaintShadowed (*text, names[i].c_str(),
                                             x, (float) GetSceneLabelCellTopPx (i, cellPx),
                                             period, (float) cellPx.cy,
                                             kLabelArgb, fontPx, DxuiTheme::GetUiFace(),
                                             DxuiTextHAlign::Left, DxuiTextVAlign::Center,
                                             DxuiShadowedText::kGlowReachPx);
        }
    }

    hr = text->EndDrawToTexture (&srv);

    if (FAILED (hr) || srv == nullptr)
    {
        return false;
    }

    m_sceneDiskLabelSrv  = srv;
    m_sceneDiskLabelText = names;
    m_sceneDiskLabelCell = cellPx;

    // Redrawn into the same texture, so the scene's cached picture has to be
    // invalidated, or the counter only moves when something else, such as the
    // camera, redraws the scene.
    m_deskScene.OnLabelsRebaked();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ClearSceneDiskLabels
//
//  Retires both quads and forgets what was baked, so the next name that needs
//  one bakes rather than reusing a texture drawn for a different cell.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ClearSceneDiskLabels()
{
    for (int i = 0; i < (int) m_sceneDiskLabelText.size(); i++)
    {
        m_deskScene.SetDiskLabel (i, nullptr, nullptr, nullptr);
        m_sceneDiskLabelText[i].clear();
    }

    m_sceneDiskLabelSrv  = nullptr;
    m_sceneDiskLabelCell = SIZE {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PlaceSceneNameAndIcon
//
//  Laid out on the ink, inside the halo's reach at either end of the strip,
//  and each part's rect then gets its own halo back. That way the name and
//  the icon each get a whole halo in their own quad or label, rather than
//  the icon's being cut off at the edge of the name's.
//
//  The icon's drawn rect sits a little lower than the name's, so its ring
//  centers on the name's capitals; its hover target does not move with it.
//
//  If the name cannot be measured, the name keeps the whole strip and no
//  icon is placed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PlaceSceneNameAndIcon (
    IDxuiTextRenderer   & text,
    const std::wstring  & name,
    float                 fontPx,
    const RECT          & strip,
    RECT                & outName,
    RECT                & outIcon,
    RECT                & outIconTarget) const
{
    HRESULT             hr      = S_OK;
    HRESULT             hrGlyph = S_OK;
    float               halo    = (float) DxuiShadowedText::kGlowReachPx;
    float               gap     = (float) m_shell.m_scaler.ToPx (s_kSceneInfoIconGapDp);
    float               textW   = 0.0f;
    float               textH   = 0.0f;
    float               glyphW  = 0.0f;
    float               glyphH  = 0.0f;
    float               iconW   = (float) m_shell.m_scaler.ToPx (s_kSceneInfoIconWidthDp);
    LONG                dropPx  = (LONG) lroundf (fontPx * DriveWidget::kInfoIconDropEm);
    DriveNameRowLayout  row;



    outName       = strip;
    outIcon       = {};
    outIconTarget = {};

    hr = text.MeasureString (name.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);
    CHR (hr);

    hrGlyph = text.MeasureString (s_kpszMdl2Info, fontPx, DriveWidget::kInfoIconFamily, glyphW, glyphH);

    if (SUCCEEDED (hrGlyph) && glyphW > 0.0f)
    {
        iconW = glyphW;
    }

    row = DriveWidget::LayoutNameRow ((float) strip.left + halo,
                                      (float) (strip.right - strip.left) - 2.0f * halo,
                                      textW,
                                      0.0f,
                                      iconW,
                                      gap);

    outName       = { (LONG) floorf (row.nameLeft - halo),         strip.top,
                      (LONG) ceilf  (row.nameLeft + row.nameW + halo), strip.bottom };
    outIcon       = { (LONG) floorf (row.iconX - halo),            strip.top    + dropPx,
                      (LONG) ceilf  (row.iconX + iconW + halo),    strip.bottom + dropPx };
    outIconTarget = { (LONG) floorf (row.iconX - gap * 0.5f),      strip.top,
                      (LONG) ceilf  (row.iconX + iconW + gap * 0.5f), strip.bottom };

    // A name that scrolls is cut where its ink is meant to stop, not a halo
    // later: its quad clips the moving text at its own edge, and a halo's
    // width more would run the text into the icon.
    if (!row.fits)
    {
        outName.right = (LONG) ceilf (row.nameLeft + row.nameW);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SetSceneAntiAliasing
//
//  The scene's multisampling, in samples (1 / 2 / 4). Applies to the very next
//  frame -- the renderer drops its offscreen targets and rebuilds them at the
//  new count -- so the user sees the trade they just made without restarting.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SetSceneAntiAliasing (int samples)
{
    HRESULT  hr     = S_OK;
    int      wanted = (samples >= 4) ? 4 : ((samples >= 2) ? 2 : 1);



    BAIL_OUT_IF (m_shell.m_settings->GetPrefs().sceneAntiAliasing == wanted, S_OK);

    m_shell.m_settings->GetPrefs().sceneAntiAliasing = wanted;

    ApplySceneAntiAliasing();

    if (m_shell.m_settings->GetConfigStore() != nullptr)
    {
        hr = m_shell.m_settings->GetConfigStore()->SaveAll (m_shell.m_settings->GetPrefs(), m_shell.m_settings->GetFileSystem());
    }
    else
    {
        hr = m_shell.m_settings->GetPrefs().Save (m_shell.m_machine.GetAssetBaseDir(), m_shell.m_settings->GetFileSystem());
    }

    IGNORE_RETURN_VALUE (hr, S_OK);

    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ApplySceneAntiAliasing
//
//  Pushes the stored count at every renderer that draws the scene. Separate
//  from the setter because startup has to apply it too, without re-saving the
//  file it was just read from.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ApplySceneAntiAliasing()
{
    m_deskScene.SetSampleCount ((UINT) m_shell.m_settings->GetPrefs().sceneAntiAliasing);
}





// (LayoutPrinterIndicator deleted: the standalone printer indicator is
// retired -- the toolbar's Printer button carries the status LED now.)





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PanSceneByNotch
//
//  A touchpad slide, in wheel notches, moved into the scene's pan.
//
//  DECLINED AT 1x, exactly as the touch pan is: with the scene framed to fit,
//  there is nowhere to pan to, and claiming the message would only take the
//  slide away from whatever else might want it. Returning NotHandled leaves
//  it to be scrolled by something that can.
//
//  THE SIGNS MATCH THE TOUCH DRAG, not the scrollbar. Windows' own convention
//  for a wheel is that the viewport follows the fingers, so content appears to
//  go the other way; a DRAG is the opposite bargain -- the content is what you
//  have hold of, and it goes where your fingers go, the way it does on a map.
//  Since this gesture exists to be the touchpad's version of the one-finger
//  touch pan, it copies that one's relationship to the hand.
//
//  Which took two goes, because the reasoning above does not settle the sign
//  on its own: it says the scene follows the fingers, and then you still have
//  to know which way Windows reports fingers going. It reports a downward
//  slide as a NEGATIVE vertical delta and a rightward slide as a POSITIVE
//  horizontal one -- opposite senses, on the same hand movement -- so one of
//  the two axes was always going to come out backward from a single rule.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult ShellDeskScene::PanSceneByNotch (float notch, bool horizontal)
{
    if (m_sceneView.zoom <= 1.0f)
    {
        return DxuiMessageResult::NotHandled;
    }

    if (horizontal)
    {
        m_sceneView.panX -= notch * s_kScenePanStep;
    }
    else
    {
        m_sceneView.panY -= notch * s_kScenePanStep;
    }

    ClampSceneView();
    InvalidateSceneComposition();

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OrbitSceneBy / BeginSceneOrbit / UpdateSceneOrbit
//
//  The inspection orbit: the camera swings about its gaze target so every
//  side of the devices can be looked at. The signs follow the touch drag's
//  bargain, the same one the pan keeps -- the CONTENT goes where the fingers
//  go. Dragging right pushes the stack's front to the right, which shows its
//  left flank, which is the eye swinging the OTHER way; dragging down tips
//  the top toward the viewer, which is the eye rising. Hence yaw takes the
//  negative of the drag and pitch the positive.
//
//  Yaw wraps rather than clamps -- spinning past the back and around is the
//  point. Pitch is bounded here only loosely, against unbounded wind-up while
//  pinned; the REAL elevation clamp lives in the layout, on the total, where
//  the seat's own baseline is known.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::OrbitSceneBy (float yawRad, float pitchRad)
{
    m_sceneView.orbitYawRad   = SceneOrbit::AddYaw   (m_sceneView.orbitYawRad, yawRad);
    m_sceneView.orbitPitchRad = SceneOrbit::AddPitch (m_sceneView.orbitPitchRad, pitchRad,
                                                      -s_kOrbitPitchLimit, s_kOrbitPitchLimit);

    InvalidateSceneComposition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::BeginSceneOrbit
//
//  Arms an orbit drag at the press: everything after is absolute from this
//  anchor, so the drag tracks the pointer exactly and cannot creep.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::BeginSceneOrbit (int x, int y)
{
    m_sceneOrbiting      = true;
    m_sceneOrbitMoved    = false;
    m_sceneOrbitStartPx  = POINT { x, y };
    m_sceneOrbitStartYaw = m_sceneView.orbitYawRad;
    m_sceneOrbitStartPit = m_sceneView.orbitPitchRad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OrbitRadPerPx
//
//  Radians per pixel of drag, FROM THE VIEWPORT, not a constant. The
//  coordinates the handlers see are DPI-scaled, so a fixed radians-per-pixel
//  was twice as touchy at 200% as at 100% -- a forty-degree drag came out
//  eighty, and the first captures of this feature were of poses nobody had
//  asked for. Tying the sweep to the viewport's width makes the same hand
//  motion the same turn on every monitor: a drag across the window is
//  s_kOrbitDragSweepRad, wherever it happens.
//
////////////////////////////////////////////////////////////////////////////////

float ShellDeskScene::OrbitRadPerPx() const
{
    RECT   box = m_deskScene.Composition().viewportPx;
    float  w   = (float) (box.right - box.left);



    return SceneOrbit::GetRadPerPx (w);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::UpdateSceneOrbit
//
//  Absolute from the press's anchor, like the pan: a long drag tracks the
//  cursor exactly and cannot creep.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::UpdateSceneOrbit (int x, int y)
{
    float  radPerPx = OrbitRadPerPx();



    m_sceneView.orbitYawRad   = m_sceneOrbitStartYaw
                              - (float) (x - m_sceneOrbitStartPx.x) * radPerPx;
    m_sceneView.orbitPitchRad = std::clamp (
        m_sceneOrbitStartPit + (float) (y - m_sceneOrbitStartPx.y) * radPerPx,
        -s_kOrbitPitchLimit, s_kOrbitPitchLimit);

    InvalidateSceneComposition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnMouseWheel
//
//  The wheel frames the desk scene, and WHICH WAY it frames it depends on
//  what sent it. A touchpad and a mouse produce the same message, and only
//  the DELTA distinguishes them. A wheel is detented and reports whole
//  WHEEL_DELTA notches; a precision touchpad reports the finger, in
//  fractions of one. So:
//
//    - a touchpad PINCH arrives as Ctrl+wheel, and zooms.
//    - a whole notch is a mouse wheel, and zooms -- a mouse has no pinch, and
//      taking its zoom away to gain a pan would be a poor trade.
//    - anything else is a two-finger slide, and PANS.
//
//  On a touchpad this works like every map and every drawing program: drag
//  to move, pinch to scale. Horizontal wheel input is used as well, because
//  panning on one axis with no way to pan the other is worse than not
//  panning, and a precision touchpad sends both axes.
//
//  The test is deliberately one-sided: only a delta that is NOT a whole notch
//  is treated as a touchpad. On a touchpad whose driver rounds to 120, a
//  slide zooms, as it did before touchpad panning was added.
//
//  Touchscreen gestures do not come through here at all. They arrive as
//  WM_GESTURE and are handled in OnGesture, whose pinch and one-finger drag
//  are untouched by any of this.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult ShellDeskScene::OnMouseWheel (WPARAM wParam, LPARAM lParam, bool horizontal)
{
    int     delta   = GET_WHEEL_DELTA_WPARAM (wParam);
    POINT   pt      = { (int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam) };
    bool    pinch   = (GET_KEYSTATE_WPARAM (wParam) & MK_CONTROL) != 0;
    bool    detent  = (delta % WHEEL_DELTA) == 0;
    float   notch   = 0.0f;
    float   factor  = 1.0f;



    // Not in fullscreen: the picture fills the client and the desk is not on
    // screen, so there is no camera to move, only hidden state to scramble
    // for the return to windowed.
    if (delta == 0 || !m_shell.DeskSceneActive() || m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        return DxuiMessageResult::NotHandled;
    }

    // Screen -> client: WM_MOUSEWHEEL packs the point in SCREEN coordinates,
    // unlike every button message, which is a reliable way to zoom toward the
    // wrong place on a window that is not at the origin.
    if (m_shell.m_hwnd == nullptr || !ScreenToClient (m_shell.m_hwnd, &pt))
    {
        return DxuiMessageResult::NotHandled;
    }

    // Fractional notches matter: a precision touchpad sends many small
    // deltas rather than one WHEEL_DELTA, and rounding them to whole notches
    // turns a smooth slide into a series of jumps.
    notch = (float) delta / (float) WHEEL_DELTA;

    // Shift turns the slide into an orbit -- the touchpad's spin-the-scene,
    // matching Shift+drag on the buttons. Content follows the fingers, and
    // Windows reports a downward slide negative and a rightward one positive
    // (see PanSceneByNotch), so both axes take the negative.
    //
    // THE KEYBOARD STATE IS READ DIRECTLY, not the message's. Windows turns
    // Shift+slide into horizontal scrolling, and the precision-touchpad path
    // synthesizes those wheel messages WITHOUT MK_SHIFT in their keystate,
    // so that gesture arrived with no flag, fell through, and panned.
    if (((GET_KEYSTATE_WPARAM (wParam) & MK_SHIFT) != 0 ||
         DxuiInputState::IsKeyDown (VK_SHIFT)) && !pinch)
    {
        // BOTH SIGNS ARE DERIVED FROM THE PAN, not measured one gesture at
        // a time. The pan is the one slide mapping the user has validated:
        // panX -= notch reads as content-follows-fingers, which pins what
        // this hardware reports -- a rightward or upward slide arrives
        // NEGATIVE. The drag's mapping then fixes the orbit: drag right is
        // yaw negative and drag up is pitch negative, so a slide, with a
        // negative notch for the same motion, multiplies by POSITIVE
        // rates on both axes. The first flip fixed the vertical axis alone
        // and left horizontal inverted, which read as "backwards" the
        // moment the scene was spun side to side.
        if (horizontal)
        {
            OrbitSceneBy (notch * s_kOrbitRadPerNotch, 0.0f);
        }
        else
        {
            OrbitSceneBy (0.0f, notch * s_kOrbitRadPerNotch);
        }

        return DxuiMessageResult::Handled;
    }

    if (!pinch && !detent)
    {
        return PanSceneByNotch (notch, horizontal);
    }

    // A horizontal wheel that got this far is a tilt wheel, which has no
    // second axis to pair with, so it means nothing here.
    if (horizontal)
    {
        return DxuiMessageResult::NotHandled;
    }

    factor = std::pow (s_kSceneZoomStep, notch);

    ZoomSceneAt (pt, factor);

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnGesture
//
//  Touchscreen pinch and drag, framing the desk scene exactly as the wheel
//  and a mouse drag do.
//
//  Windows reports both gestures ABSOLUTELY -- a pinch as the current
//  separation between the fingers, a pan as the current point -- so each step
//  is the ratio or difference against the previous report, and GF_BEGIN
//  reseeds rather than measuring the first step of a new gesture against
//  wherever the last one ended.
//
//  A pinch is a RATIO, not a difference: fingers moving 20 px apart means
//  something quite different starting from 40 px apart than from 400, and
//  only the ratio matches the motion of the fingers.
//
//  ptsLocation is in SCREEN coordinates like the wheel's point, not client
//  like the button messages -- the same trap, in a second place.
//
//  A single-finger drag pans without the zoom gate the mouse path applies.
//  On a mouse the press has to be shared with clicking, so panning waits
//  until there is something to pan to; a touch drag on the backdrop has no
//  competing meaning, and not moving would look broken.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult ShellDeskScene::OnGesture (WPARAM wParam, LPARAM lParam, bool isGuestPointing)
{
    GESTUREINFO  info    = {};
    POINT        pt      = {};
    bool         handled = false;



    info.cbSize = sizeof (info);

    // In fullscreen the picture fills the client and the desk is not on
    // screen, so there is no camera to move.
    if (!m_shell.DeskSceneActive() || m_shell.m_renderer->GetD3D().IsFullscreen() ||
        !GetGestureInfo (reinterpret_cast<HGESTUREINFO> (lParam), &info))
    {
        return DxuiMessageResult::NotHandled;
    }

    pt.x = info.ptsLocation.x;
    pt.y = info.ptsLocation.y;

    if (m_shell.m_hwnd == nullptr || !ScreenToClient (m_shell.m_hwnd, &pt))
    {
        return DxuiMessageResult::NotHandled;
    }

    switch (wParam)
    {
        case GID_ZOOM:
        {
            if ((info.dwFlags & GF_BEGIN) != 0 || m_gestureZoomLast == 0)
            {
                m_gestureZoomLast = info.ullArguments;
                handled           = true;
                break;
            }

            if (info.ullArguments > 0)
            {
                ZoomSceneAt (pt, (float) info.ullArguments / (float) m_gestureZoomLast);
                m_gestureZoomLast = info.ullArguments;
            }

            handled = true;
            break;
        }

        case GID_PAN:
        {
            RECT   box    = m_deskScene.Composition().viewportPx;
            float  width  = (float) (box.right - box.left);
            float  height = (float) (box.bottom - box.top);

            // TWO fingers dragging together orbit; one finger pans. Windows
            // reports the finger separation in ullArguments for a pan, and a
            // single finger reports zero -- which is the whole discriminator.
            // The two-finger form is always handled: it has no widget
            // meaning to preserve, and orbit works at any zoom.
            if (info.ullArguments > 0)
            {
                if ((info.dwFlags & GF_BEGIN) != 0)
                {
                    m_gesturePanLastPx = pt;
                    handled            = true;
                    break;
                }

                OrbitSceneBy (-(float) (pt.x - m_gesturePanLastPx.x) * OrbitRadPerPx(),
                                       (float) (pt.y - m_gesturePanLastPx.y) * OrbitRadPerPx());

                m_gesturePanLastPx = pt;
                handled            = true;
                break;
            }

            // NOT HANDLED when there is nothing to pan to. Windows promotes
            // an unhandled gesture to mouse input, so handling a one-finger
            // drag at 1x would swallow it, and touch could not work the drive
            // widgets at all: the scene would gain a pan it cannot use, and
            // every touch drag that meant something else would be swallowed.
            //
            // Not handled while the guest is pointing, for the same reason:
            // a one-finger drag is then someone pointing, and it has to be
            // promoted to mouse input.
            if (m_sceneView.zoom <= 1.0f || width <= 0.0f || height <= 0.0f ||
                isGuestPointing)
            {
                break;
            }

            if ((info.dwFlags & GF_BEGIN) != 0)
            {
                m_gesturePanLastPx = pt;
                handled            = true;
                break;
            }

            m_sceneView.panX += ((float) (pt.x - m_gesturePanLastPx.x) / width)  * 2.0f;
            m_sceneView.panY -= ((float) (pt.y - m_gesturePanLastPx.y) / height) * 2.0f;

            ClampSceneView();
            InvalidateSceneComposition();

            m_gesturePanLastPx = pt;
            handled            = true;
            break;
        }

        default:
            break;
    }

    if ((info.dwFlags & GF_END) != 0)
    {
        m_gestureZoomLast = 0;
    }

    return handled ? DxuiMessageResult::Handled : DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnLButtonDown
//
//  The left button on the scene, once the chrome and the guest mouse have had
//  the press: Shift orbits and Ctrl pans, the recorder's volume wheel and keys,
//  the compass, the bezel's tilt marks, and a plain drag turns the scene.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult ShellDeskScene::OnLButtonDown (int x, int y, WPARAM keys, const ScenePointerContext & context)
{
    HRESULT            hr     = S_OK;
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    // Every press the user could have meant as a click has been handled
    // before this, so a drag armed here never replaces one.
    //
    // NOT WHILE THE GUEST IS POINTING. //c Mouse mode maps the host pointer
    // absolutely, over the BACKGROUND too, so a drag out there is very likely
    // someone steering the guest cursor toward an edge, and a pan would both
    // replace that drag and freeze the guest pointer for its duration. Live
    // rather than Active on purpose: at a BASIC prompt nothing is reading the
    // mouse, so panning is available.
    //
    // Shift turns the press into an orbit, the touchpad's way to it, where a
    // right-drag is awkward. Before the pan, and at any zoom. Never in
    // fullscreen, where the desk is not on screen.
    if (m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() &&
        (keys & MK_SHIFT) != 0 && !context.isMenuOpen &&
        PointInSceneRect (x, y) && !context.isChromeTaken)
    {
        BeginSceneOrbit (x, y);
        m_sceneOrbitLeftBtn = true;
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Ctrl turns the press into a pan, the mouse's way to do what the touchpad
    // does with a two-finger slide. Beside the Shift orbit, for the same
    // reasons, and like it never in fullscreen. Not on the compass, which
    // has its own Ctrl gestures and is handled below.
    if (m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() &&
        (keys & MK_CONTROL) != 0 && !context.isMenuOpen &&
        PointInSceneRect (x, y) && !context.isChromeTaken && !PointOnCompass (x, y))
    {
        m_scenePanning    = true;
        m_scenePanStartPx = POINT { x, y };
        m_scenePanStartX  = m_sceneView.panX;
        m_scenePanStartY  = m_sceneView.panY;
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Pressing on the recorder's volume wheel starts its drag, which handles
    // every move until the release: no orbit, no click.
    if (m_shell.DeskSceneActive() && !context.isMenuOpen && !context.isGuestPointing)
    {
        float  span  = 0.0f;
        RECT   wheel = GetVolumeWheelRect (&span);
        POINT  pt    = { x, y };

        if (PtInRect (&wheel, pt))
        {
            m_volumeDragging      = true;
            m_volumeDragStartX    = x;
            m_volumeDragStartGain = m_shell.m_audio->GetTapeSource().GetVolume();
            m_volumeDragSpanPx    = span;

            result = DxuiMessageResult::Handled;
            BAIL_OUT_IF (true, S_OK);
        }
    }

    // A desk recorder key goes down the moment it is pressed, as under a
    // finger, and is down until the button is released; its command runs on
    // the release, like any button's. Stop is the exception: on the real
    // deck the key at the bottom of its travel trips the latch, so the keys
    // that are down are released then, with the button down.
    if (m_shell.DeskSceneActive() && !context.isMenuOpen)
    {
        SceneHitResult  keyHit = RecorderHit (x, y);

        if (keyHit.target == SceneHitResult::Target::Recorder && keyHit.recorderKey >= 0)
        {
            int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                std::chrono::steady_clock::now().time_since_epoch()).count();

            m_recorderKeyDipMs[(size_t) keyHit.recorderKey] = nowMs;
            m_recorderHeldKey                               = keyHit.recorderKey;

            if (TapeDeckWidget::GetButtonRegion ((size_t) keyHit.recorderKey) == TapeDeckRegion::Stop)
            {
                m_shell.m_tapeDeck->SetKeyReleaseAtMs (nowMs + ShellTapeDeck::kRecorderKeyDownMs);
            }

            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }

    // The compass is drawn on top of everything on the scene, so a press on
    // it is the compass's.
    if (m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() && !context.isMenuOpen &&
        m_sceneCompass.OnPointerDown (x, y))
    {
        result = DxuiMessageResult::Handled;
        BAIL_OUT_IF (true, S_OK);
    }

    // Grabbing a tilt mark starts the bezel drag. Before the orbit, which is
    // the only other thing a press on the scene begins, and which would
    // otherwise swallow the gesture.
    if (m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() && !context.isMenuOpen
        && !context.isGuestPointing && m_deskScene.MaxBezelTiltRad() > 0.0f)
    {
        SceneHitResult  hit = DeskSceneHit (x, y);

        if (hit.target == SceneHitResult::Target::BezelTilt)
        {
            m_bezelTilting      = true;
            m_bezelTiltStartPx  = POINT { x, y };
            m_bezelTiltStartRad = m_deskScene.BezelTiltRad();

            result = DxuiMessageResult::Handled;
            BAIL_OUT_IF (true, S_OK);
        }
    }

    // A PLAIN DRAG ON THE SCENE TURNS IT, AND THE SCENE INCLUDES THE MACHINE.
    // It used to pan, and only when zoomed, so at rest the most natural
    // gesture in the window did nothing at all. Dragging a 3D object turns it
    // in other programs; the pan is on the touchpad's two-finger slide,
    // beside the zoom on its pinch.
    //
    // ARMED OVER EVERYTHING ON THE SCENE, not only over the empty backdrop.
    // Requiring a target miss made the picture and the drives' faces, the
    // largest and most obvious surfaces in the window, dead to the gesture: a
    // drag begun on the machine did nothing while the same drag an inch to
    // the left turned it. A press there means what it meant before; the
    // release determines which, exactly as for a button or the compass:
    //
    //     travel past the slop  ->  a turn, and the release ends it
    //     released inside it    ->  a click, and the chain below runs
    //
    // The two grab targets are excluded because a press on them begins a
    // different drag or a command: the bezel's tilt marks (armed above, which
    // returns before this) and a drive's door.
    //
    // ONLY ON THE SCENE'S OWN RECT, and only where no chrome took the press.
    // A scene hit of None is true of every pixel of the toolbar and the
    // status bar as well -- there is no machine out there to hit -- so arming
    // on that alone armed a turn under the command buttons, and the release
    // that would have fired them ended the turn instead.
    if (m_shell.DeskSceneActive() && !m_shell.m_renderer->GetD3D().IsFullscreen() &&
        !context.isMenuOpen && !context.isGuestPointing &&
        PointInSceneRect (x, y) && !context.isChromeTaken)
    {
        SceneHitResult  hit    = DeskSceneHit (x, y);
        bool            onDoor = hit.target == SceneHitResult::Target::Drive
                                 && hit.region == DriveWidgetRegion::Eject
                                 && GetExtraUnder (hit, x, y) < 0;

        if (!onDoor && hit.target != SceneHitResult::Target::BezelTilt)
        {
            BeginSceneOrbit (x, y);
            m_sceneOrbitLeftBtn = true;
        }
    }

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ReleaseRecorderKey
//
//  A desk recorder key down under the pointer comes back up with the button,
//  wherever the pointer has moved since.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ReleaseRecorderKey()
{
    if (m_recorderHeldKey < 0)
    {
        return;
    }

    m_recorderHeldKey = -1;
    m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::EndLButtonDrag
//
//  The release that ends a drag the press began on the scene: the volume
//  wheel, a pan, the compass, an orbit and a bezel tilt. True when the release
//  ends one, so the click chain does not run.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::EndLButtonDrag (int x, int y)
{
    bool  isTaken = false;



    // Letting go of the volume wheel saves the volume it was left at, and the
    // release ends the drag rather than clicking.
    if (m_volumeDragging)
    {
        m_volumeDragging = false;
        PersistTapeVolume();
        isTaken = true;
    }

    // The release ends a pan. No widget received the press that began it, so
    // running the click chain on the release would fire whatever is under the
    // cursor after the drag.
    else if (m_scenePanning)
    {
        m_scenePanning = false;
        isTaken        = true;
    }

    // The compass's release fires its click or ends its drag, and either way
    // no widget received the press.
    else if (m_sceneCompass.OnPointerUp (x, y))
    {
        isTaken = true;
    }

    // An orbit's release, BUT ONLY IF IT TURNED. A press that armed one and
    // never moved past the slop is a click, and ending the chain there would
    // make every press on the machine do nothing at all, so the click chain
    // runs on it.
    else if (m_sceneOrbiting && m_sceneOrbitLeftBtn)
    {
        isTaken = m_sceneOrbitMoved;

        m_sceneOrbiting   = false;
        m_sceneOrbitMoved = false;
    }

    // A bezel tilt's release saves where the tilt came to rest. Saved on
    // release rather than on every step of the drag: the tilt is a
    // preference, not an animation, and a file rewritten per mouse move is a
    // file rewritten a hundred times a second.
    else if (m_bezelTilting)
    {
        m_bezelTilting = false;
        PersistBezelTilt();
        isTaken = true;
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnLButtonUp
//
//  A click on the desk's drives and recorder, or on the fullscreen strip's;
//  true when one took it. The actions are the 2D widgets' own handlers: the
//  scene changes how a hit is found, never what it does.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::OnLButtonUp (int x, int y)
{
    POINT           pt       = { x, y };
    bool            inStrip  = m_shell.AreDrivesOnStrip() &&
                               m_stripRectPx.bottom > m_stripRectPx.top &&
                               PtInRect (&m_stripRectPx, pt);
    SceneHitResult  sceneHit = inStrip ? StripHit (x, y) : DeskSceneHit (x, y);
    int             extra    = GetExtraUnder (sceneHit, x, y);
    bool            isTaken  = false;



    // The /// Plus's interlace switch is on the machine's case, which is
    // otherwise its built-in drive.
    if (IsOverCaseSwitch (x, y))
    {
        TextInterlaceSwitch::Toggle (m_shell.m_machine, [this] (const char * key, bool isOn)
        {
            m_shell.m_settings->PersistSwitchState (key, isOn);
        });

        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        return true;
    }

    // A 3.5-inch drive or hard disk in front of the Disk II takes the click,
    // below.
    if (extra >= 0)
    {
        sceneHit = SceneHitResult {};
    }

    // ONLY THE DOOR ACTS. The body region is there for hover, the tooltip
    // with the disk's name, but a click there does nothing: a drive is opened
    // by its door, and a whole case that browses on any touch turned every
    // stray click into a dialog.
    if (sceneHit.target == SceneHitResult::Target::Drive &&
        sceneHit.region == DriveWidgetRegion::Eject)
    {
        m_shell.m_disks->Eject (6, sceneHit.driveIndex);
        m_shell.m_disks->BrowseForDisk (sceneHit.driveIndex);

        isTaken = true;
    }

    // The labels under the recorder: its counter sets the position and its
    // name picks a tape, as on the flat deck, on the strip too, which a
    // dialog opened from it pins, as a drive's browse does.
    m_stripBrowseOpen = inStrip || m_shell.IsDeskSlideActive();

    if (PtInRect (&m_sceneTapeCounterRect, pt))
    {
        m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Counter);
        isTaken = true;
    }
    else if (PtInRect (&m_sceneTapeNameRect, pt))
    {
        m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Name);
        isTaken = true;
    }

    // A key does what the flat deck's button of the same name does, and dips
    // as it is pressed; the rest of the case picks a tape.
    else if (sceneHit.target == SceneHitResult::Target::Recorder)
    {
        if (sceneHit.recorderKey >= 0)
        {
            m_shell.m_tapeDeck->HandleTapeClick (TapeDeckWidget::GetButtonRegion ((size_t) sceneHit.recorderKey));
        }
        else
        {
            m_shell.m_tapeDeck->HandleTapeClick (TapeDeckRegion::Name);
        }

        isTaken = true;
    }

    // A 3.5-inch drive, a 5.25-inch drive outside the pair, or a hard disk on
    // the desk picks an image for itself. The rest of the Apple /// is not its
    // built-in drive.
    else if (extra >= 0 && !isTaken && TakesImage (m_deskScene.GetExtraDrive (extra)) && IsOverExtraDrive (extra, x, y))
    {
        BrowseExtraDrive (extra);
        isTaken = true;
    }

    m_stripBrowseOpen = false;

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnRButtonDown
//
//  A right drag orbits the scene, anywhere on it: unlike the left button there
//  is no widget to share the button with, and an orbit is useful at any zoom.
//  Not in fullscreen, where the desk is not on screen. True when the press
//  began an orbit.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::OnRButtonDown (int x, int y)
{
    if (!m_shell.DeskSceneActive() || m_shell.m_renderer->GetD3D().IsFullscreen())
    {
        return false;
    }

    BeginSceneOrbit (x, y);
    m_sceneOrbitLeftBtn = false;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnRButtonUp
//
//  The release that ends a right-drag orbit; true when one was in progress.
//  A motionless right click on a drive or the recorder opens its menu, on the
//  drive bar or the switch bar that bar's menu, and anywhere else the view
//  menu, whose Reset view replaces the double right-click reset. The Apple
//  /// away from its drive opens the view menu too.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::OnRButtonUp (int x, int y)
{
    bool  isStill = false;



    if (!m_sceneOrbiting || m_sceneOrbitLeftBtn)
    {
        return false;
    }

    isStill = std::abs (x - m_sceneOrbitStartPx.x) <= 3 &&
              std::abs (y - m_sceneOrbitStartPx.y) <= 3;

    m_sceneOrbiting = false;
    ReleaseCapture();

    // A motionless right-click opens the menu of what is under it. A drag
    // turned the scene, wherever it began.
    if (isStill)
    {
        (void) m_shell.ShowContextMenu (DxuiContextMenuRequest { POINT { x, y }, false }, true);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::OnDragMove
//
//  A pointer move during a drag the press began on the scene: the compass, an
//  orbit, the volume wheel, a bezel tilt and a pan. True when the move is the
//  drag's, so the rest of the window does not see it. Not called under paddle
//  capture, which has the pointer to itself.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::OnDragMove (int x, int y, WPARAM keys, int64_t nowMs)
{
    bool  leftDown    = (keys & MK_LBUTTON) != 0;
    bool  rightDown   = (keys & MK_RBUTTON) != 0;
    bool  isUnderSlop = false;
    bool  isTaken     = false;
    bool  isOnFlyout  = !m_sceneCompass.IsArmed() && m_shell.m_chrome->GetStatus().GetBar().IsPointOnFlyout (x, y);
    POINT onCompass   = isOnFlyout ? POINT { LONG_MIN / 2, LONG_MIN / 2 } : POINT { x, y };



    // Every move goes to the compass: when armed, the move is part of its
    // gesture; when idle, the call updates its hover highlight. The volume
    // flyout is drawn over the compass, so an idle compass gets a point off
    // the screen for a move there. Ahead of the drags below, so a press on the
    // compass never also moves the orbit's anchor.
    if (m_sceneCompass.OnPointerMove (onCompass.x, onCompass.y))
    {
        isTaken = true;
    }

    // An orbit in progress uses the move, whichever button is driving it.
    // Under the slop a left press may yet be a click, so the scene does not
    // move: a picture that shifts a pixel under a press and
    // shifts back is worse than one that does not move at all. The right
    // button's orbit has no click to protect and turns at once.
    else if (m_sceneOrbiting && ((m_sceneOrbitLeftBtn && leftDown) || (!m_sceneOrbitLeftBtn && rightDown)))
    {
        isUnderSlop = !m_sceneOrbitMoved && m_sceneOrbitLeftBtn &&
                      std::abs (x - m_sceneOrbitStartPx.x) <= s_kSceneOrbitSlopPx &&
                      std::abs (y - m_sceneOrbitStartPx.y) <= s_kSceneOrbitSlopPx;

        if (!isUnderSlop)
        {
            m_sceneOrbitMoved = true;
            UpdateSceneOrbit (x, y);
        }

        isTaken = true;
    }

    // The recorder's volume wheel follows the pointer across.
    else if (m_volumeDragging && leftDown)
    {
        DragVolumeWheel (x, nowMs);
        isTaken = true;
    }

    // THE TILT FOLLOWS THE POINTER, not the mark. Dragging up tips the face up
    // and dragging down tips it down, whichever mark the drag started on: the
    // marks indicate which way the control goes, and are not two handles that
    // move in opposite senses. Screen y grows downward, so the travel is
    // negated.
    else if (m_bezelTilting && leftDown)
    {
        m_deskScene.SetBezelTilt (m_bezelTiltStartRad + ((float) (m_bezelTiltStartPx.y - y)) * kBezelTiltRadPerPx);
        InvalidateSceneComposition();
        isTaken = true;
    }

    // A pan is measured from the anchor stored at the press rather than
    // accumulated move to move, so the scene tracks the cursor exactly
    // however far or slowly it travels, and a long drag cannot creep away
    // from it.
    else if (m_scenePanning && leftDown)
    {
        RECT   box    = m_deskScene.Composition().viewportPx;
        float  width  = (float) (box.right - box.left);
        float  height = (float) (box.bottom - box.top);

        if (width > 0.0f && height > 0.0f)
        {
            // A pixel of cursor travel is two NDC units across the whole
            // viewport, and NDC y runs opposite client y.
            m_sceneView.panX = m_scenePanStartX + ((float) (x - m_scenePanStartPx.x) / width)  * 2.0f;
            m_sceneView.panY = m_scenePanStartY - ((float) (y - m_scenePanStartPx.y) / height) * 2.0f;

            ClampSceneView();
            InvalidateSceneComposition();
        }

        isTaken = true;
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::UpdateHover
//
//  The desk's hover state under the pointer: a drive name that scrolls while
//  the pointer is on its drive or the name, and the label over the recorder
//  with the name of the key under the pointer or the volume wheel's level.
//  The label text changes in place rather than reopening.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::UpdateHover (int x, int y, int64_t nowMs)
{
    int    key   = -1;
    POINT  pt    = { x, y };
    RECT   wheel = GetVolumeWheelRect();



    // A change repositions the drive labels, so the one that was scrolling
    // returns to its start.
    if (UpdateSceneLabelHover (x, y, nowMs))
    {
        SyncSceneDriveLabels();
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if (m_shell.DeskSceneActive() && (m_volumeDragging || PtInRect (&wheel, pt)))
    {
        key = s_kVolumeWheelLabelKey;
    }
    else if (m_shell.DeskSceneActive())
    {
        SceneHitResult  hit = RecorderHit (x, y);

        key = (hit.target == SceneHitResult::Target::Recorder) ? hit.recorderKey : -1;
    }

    if (key != m_recorderHoverKey)
    {
        m_recorderHoverKey = key;
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    // A Disk II in a stack has no name strip, so the drive under the pointer
    // has its image's name on its front.
    {
        const DeskSceneComposition  & comp       = m_deskScene.Composition();
        int                           hoverExtra = -1;
        int                           hoverDisk  = -1;
        bool                          isOnDesk   = m_shell.DeskSceneActive() && !m_shell.AreDrivesOnStrip();
        float                         extraT     = 0.0f;



        if (isOnDesk)
        {
            hoverExtra = GetExtraAt (x, y, extraT);
        }

        // The ray test, not the projected bounds: a //c's bounds rectangle
        // covers the drives stacked on it, so the gaps between them showed
        // the //c's disk name.
        if (isOnDesk && hoverExtra < 0 && AreDiskIiStacked())
        {
            SceneHitResult  hit = DeskSceneHit (x, y);

            if (hit.target == SceneHitResult::Target::Drive && hit.driveIndex >= 0 && hit.driveIndex < comp.driveCount && hit.driveIndex < 2)
            {
                hoverDisk = hit.driveIndex;
            }
        }

        if (SetHoverDrive (hoverExtra, hoverDisk))
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ClearHover
//
//  The pointer left the window: the recorder's key name goes, and a scrolling
//  drive name returns to its start.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ClearHover (int64_t nowMs)
{
    m_recorderHoverKey = -1;
    SetHoverDrive (-1, -1);

    if (UpdateSceneLabelHover (INT_MIN / 2, INT_MIN / 2, nowMs))
    {
        SyncSceneDriveLabels();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveTooltip
//
//  The drive tooltip for a point on the desk or the strip, or empty. Every
//  name and padlock is on the name strips, the strip's drives included, so
//  the tooltips are the info icon's and, for a padlock, the write-protect
//  composition anchored to its label. A tooltip on a drive's case would
//  repeat its label.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::GetDriveTooltip (int x, int y, std::wstring & outTip, RECT & outAnchor) const
{
    POINT                                                               pt     = { x, y };
    const std::array<DriveWidgetState, DiskBayTable::kDriveCount>    &  states = m_shell.m_disks->GetDriveWidgetState();



    outTip.clear();
    outAnchor = {};

    // The info icon first, since its target is inside the label's.
    for (int i = 0; i < (int) m_sceneInfoIconRect.size() && outTip.empty(); i++)
    {
        if (states[i].wozConflict && PtInRect (&m_sceneInfoIconRect[i], pt))
        {
            outAnchor = m_sceneInfoIconRect[i];
            outTip    = m_shell.m_disks->ComposeDriveInfoTooltip (i);
        }
    }

    // The name strip's padlock, on the desk and on the strip.
    for (int i = 0; i < (int) m_sceneDriveLabelRect.size() && outTip.empty(); i++)
    {
        if (m_sceneDriveLabelRect[i].right > m_sceneDriveLabelRect[i].left &&
            PtInRect (&m_sceneDriveLabelRect[i], pt) &&
            states[i].writeProtect.Any())
        {
            outAnchor = m_sceneDriveLabelRect[i];
            outTip    = ComposeWriteProtectTooltip (
                            i + 1,
                            std::filesystem::path (m_shell.GetShownDriveStatus().GetBay (6, i).path).filename().wstring(),
                            states[i].writeProtect);
        }
    }

    if (outTip.empty() && IsOverCaseSwitch (x, y, &outAnchor))
    {
        outTip = TextInterlaceSwitch::IsOn (m_shell.m_machine) ? L"Text interlace: on" : L"Text interlace: off";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsGrabbableAt
//
//  Whether the point is on something the left button can drag: the
//  recorder's volume wheel, or windowed, a bezel tilt mark. Resolved through
//  the hit tests the press uses, so the IDC_HAND cursor appears exactly where
//  a drag would start. True during either drag, wherever the pointer is.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsGrabbableAt (int x, int y) const
{
    POINT  pt          = { x, y };
    RECT   wheel       = GetVolumeWheelRect();
    bool   isGrabbable = false;



    if (m_volumeDragging || PtInRect (&wheel, pt))
    {
        isGrabbable = true;
    }
    else if (!m_shell.m_renderer->GetD3D().IsFullscreen() && m_deskScene.MaxBezelTiltRad() > 0.0f)
    {
        isGrabbable = m_bezelTilting || DeskSceneHit (x, y).target == SceneHitResult::Target::BezelTilt;
    }

    return isGrabbable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::StorageHit
//
//  The recorder has its own hit test, which checks whether it is on the strip
//  or the desk; the drives' test does not include it.
//
////////////////////////////////////////////////////////////////////////////////

SceneHitResult ShellDeskScene::StorageHit (int x, int y) const
{
    POINT           pt      = { x, y };
    bool            inStrip = m_shell.AreDrivesOnStrip() &&
                              m_stripRectPx.bottom > m_stripRectPx.top &&
                              PtInRect (&m_stripRectPx, pt);
    SceneHitResult  hit     = inStrip ? StripHit (x, y) : DeskSceneHit (x, y);



    if (hit.target != SceneHitResult::Target::Drive)
    {
        hit        = {};
        hit.target = (RecorderHit (x, y).target == SceneHitResult::Target::Recorder ||
                      PtInRect (&m_sceneTapeCounterRect, pt) || PtInRect (&m_sceneTapeNameRect, pt))
                         ? SceneHitResult::Target::Recorder
                         : SceneHitResult::Target::None;
    }

    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::AdoptOverlays
//
//  The scene's chrome over the picture, added to the window's root panel: the
//  pose readout, the drive labels and info icons, the strip's recorder labels,
//  the compass and its hint. The compass's handlers are set here too.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::AdoptOverlays (DxuiPanel & root)
{
    root.Adopt (m_sceneViewReadout);
    root.Adopt (m_sceneDriveLabel[0]);
    root.Adopt (m_sceneDriveLabel[1]);
    root.Adopt (m_sceneDriveInfoIcon[0]);
    root.Adopt (m_sceneDriveInfoIcon[1]);
    root.Adopt (m_stripTapeLabel[0]);
    root.Adopt (m_stripTapeLabel[1]);
    root.Adopt (m_stripTapeLabel[2]);

    for (DxuiShadowedText & label : m_stripExtraLabel)
    {
        root.Adopt (label);
    }

    root.Adopt (m_focusOutline);
    root.Adopt (m_sceneCompass);
    root.Adopt (m_compassHint);

    // The compass's gestures. The CONTENT moves the way the arrow points, as
    // in a drag, so the right arrow and a rightward drag turn the scene the
    // same way. With Ctrl down the compass pans instead, as Ctrl does to a drag on the
    // scene itself: an arrow click moves the scene a pan step its way, and a
    // drag moves it with the pointer.
    m_sceneCompass.SetOnStep ([this] (DxuiOrbitControl::Part part)
    {
        float  step = s_kScenePanStep;

        if (DxuiInputState::IsKeyDown (VK_CONTROL))
        {
            switch (part)
            {
                case DxuiOrbitControl::Part::Left:   PanSceneByCompass (-step, 0.0f); break;
                case DxuiOrbitControl::Part::Right:  PanSceneByCompass ( step, 0.0f); break;
                case DxuiOrbitControl::Part::Up:     PanSceneByCompass (0.0f, -step); break;
                case DxuiOrbitControl::Part::Down:   PanSceneByCompass (0.0f,  step); break;
                default: break;
            }

            return;
        }

        switch (part)
        {
            case DxuiOrbitControl::Part::Left:   OrbitSceneBy ( kCompassStepYawRad,   0.0f); break;
            case DxuiOrbitControl::Part::Right:  OrbitSceneBy (-kCompassStepYawRad,   0.0f); break;
            case DxuiOrbitControl::Part::Up:     OrbitSceneBy (0.0f, -kCompassStepPitchRad); break;
            case DxuiOrbitControl::Part::Down:   OrbitSceneBy (0.0f,  kCompassStepPitchRad); break;
            default: break;
        }
    });

    m_sceneCompass.SetOnDrag ([this] (DxuiOrbitControl::Part part, float dxPx, float dyPx)
    {
        float  rate = OrbitRadPerPx();

        if (DxuiInputState::IsKeyDown (VK_CONTROL))
        {
            const RECT &  vp = m_deskScene.Composition().viewportPx;

            if (vp.right > vp.left && vp.bottom > vp.top)
            {
                PanSceneByCompass (dxPx / (float) (vp.right - vp.left) * 2.0f,
                                            dyPx / (float) (vp.bottom - vp.top) * 2.0f);
            }

            return;
        }

        // Axis-locked to the arrow the drag started on: each arrow is one
        // axis, and a free two-axis tumble from a single arrow would make
        // the four of them meaningless.
        switch (part)
        {
            case DxuiOrbitControl::Part::Left:
            case DxuiOrbitControl::Part::Right:  OrbitSceneBy (-dxPx * rate, 0.0f); break;
            case DxuiOrbitControl::Part::Up:
            case DxuiOrbitControl::Part::Down:   OrbitSceneBy (0.0f,  dyPx * rate); break;
            default: break;
        }
    });

    // Ctrl+click on the center is Ctrl+0: the whole view reset, zoom and
    // window size included, with the window's placement saved.
    m_sceneCompass.SetOnHome ([this] ()
    {
        if (DxuiInputState::IsKeyDown (VK_CONTROL))
        {
            PostMessage (m_shell.m_hwnd, WM_COMMAND, IDM_VIEW_RESET_SIZE, 0);
            return;
        }

        m_sceneView.orbitYawRad   = 0.0f;
        m_sceneView.orbitPitchRad = 0.0f;
        InvalidateSceneComposition();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::MeasurePictureHeightPx
//
//  The picture's measured height on the monitor glass, in pixels; zero when
//  it cannot be measured.
//
////////////////////////////////////////////////////////////////////////////////

float ShellDeskScene::MeasurePictureHeightPx (int framebufferW, int framebufferH)
{
    return DeskSceneLayout::MeasurePictureHeightPx (m_deskScene.Composition(), m_deskScene.MonitorModel().Surface(),
                                                   framebufferW, framebufferH);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDisplaySrv
//
//  The texture drawn on the monitor glass: the picture, or with
//  CASSO_SCENE_DEBUG=2 the stripe pattern that checks the glass texel mapping
//  end to end.
//
////////////////////////////////////////////////////////////////////////////////

ID3D11ShaderResourceView * ShellDeskScene::GetDisplaySrv (ID3D11ShaderResourceView * pictureSrv, const RECT & fittedRect)
{
    ID3D11ShaderResourceView *  srv = pictureSrv;



    if (m_deskSceneDebug >= 2)
    {
        EnsureSceneCalibration (fittedRect);

        if (m_sceneCalibSrv != nullptr)
        {
            srv = m_sceneCalibSrv.Get();
        }
    }

    return srv;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RenderMonitor
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::RenderMonitor (ID3D11RenderTargetView    * rtv,
                                       ID3D11ShaderResourceView  * displaySrv,
                                       const CrtUvRect           & uv,
                                       int                         framebufferW,
                                       int                         framebufferH)
{
    HRESULT  hr = S_OK;



    hr = m_deskScene.Render (rtv, displaySrv, uv, framebufferW, framebufferH);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RenderStripOverlay
//
//  The drive strip, in fullscreen or with auto-hide on: the slid band
//  TickStrip composed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::RenderStripOverlay (ID3D11RenderTargetView * rtv)
{
    if (m_shell.AreDrivesOnStrip() && m_stripRectPx.bottom > m_stripRectPx.top)
    {
        HRESULT  hrStrip = RenderClippedStrip (rtv);

        IGNORE_RETURN_VALUE (hrStrip, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SetFlatStripTextClip
//
//  The flat counterpart of RenderClippedStrip. The widgets' fills are drawn
//  before the //c switch strip and stay under it; their text is drawn in a
//  later pass, so only the text is cropped. Null clears the crop.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SetFlatStripTextClip (const RECT * clipPx)
{
    for (DriveWidget & drive : m_shell.m_disks->GetDriveChrome())
    {
        drive.SetTextClip (clipPx);
    }

    m_shell.m_tapeDeck->GetWidget().SetTextClip (clipPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RenderClippedStrip
//
//  Crops the 3D strip to the picture area. Mid-slide the strip extends below
//  that area, and in a window the //c switch strip is down there: cropped,
//  the drives slide in and out from behind it instead of over it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::RenderClippedStrip (ID3D11RenderTargetView * rtv)
{
    HRESULT  hr   = S_OK;
    RECT     area = m_shell.m_chrome->GetDriveStripAreaPx();



    m_deskScene.SetClipRect (&area);

    hr = m_deskScene.RenderStrip (rtv, m_stripComp);

    m_deskScene.SetClipRect (nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::DrawLayoutDebug
//
//  With CASSO_SCENE_DEBUG set: the scene viewport in red, the projected glass
//  in green, the drives in orange, the drive band in yellow, the switch band
//  in magenta and the strip in cyan. The projected drive bounds are the
//  drop-target rects the hit registry has, so drawing them separates a bad
//  rect from a problem upstream when a drop fails.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::DrawLayoutDebug (int backBufferW, int backBufferH)
{
    const DeskSceneComposition &  comp = m_deskScene.Composition();



    if (!m_deskSceneDebug)
    {
        return;
    }

    m_deskScene.DrawDebugRect (comp.viewportPx,  backBufferW, backBufferH, 0xFFFF3030);
    m_deskScene.DrawDebugRect (comp.glassRectPx, backBufferW, backBufferH, 0xFF30FF30);

    for (int i = 0; i < comp.driveCount; i++)
    {
        m_deskScene.DrawDebugRect (comp.driveRectPx[i], backBufferW, backBufferH, 0xFFFFA030);
    }

    m_deskScene.DrawDebugRect (m_shell.m_chrome->GetDriveBandBounds(),  backBufferW, backBufferH, 0xFFFFFF30);
    m_deskScene.DrawDebugRect (m_shell.m_chrome->GetSwitchBandBounds(), backBufferW, backBufferH, 0xFFFF30FF);
    m_deskScene.DrawDebugRect (m_stripRectPx,                           backBufferW, backBufferH, 0xFF30FFFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RenderDriveRow
//
//  The windowed drive row with the monitor off: the drives are the only
//  scene objects, rendered after the chrome paints.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDeskScene::RenderDriveRow (ID3D11RenderTargetView * rtv)
{
    HRESULT  hr = S_OK;



    hr = m_deskScene.RenderStrip (rtv, m_deskScene.Composition());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::SyncDeviceVisuals
//
//  The 3D drives' activity lamps, door swings and padlocks, from the same
//  per-drive state the 2D widgets mirror, the recorder's volume wheel and
//  keys, and the drive labels. badgeMoved is true when a padlock or an info
//  icon appeared or went, which moves the labels. The scene rebuilds geometry
//  only when a value changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::SyncDeviceVisuals (bool badgeMoved)
{
    if (m_shell.DeskSceneActive())
    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();

        for (int i = 0; i < 2; i++)
        {
            const DriveWidgetState &  st       = m_shell.m_disks->GetDriveWidgetState()[i];
            float                     t        = std::clamp ((float) (nowMs - st.animationStartTimeMs) /
                                                             (float) DriveWidgetState::kDoorAnimationMs, 0.0f, 1.0f);
            float                     progress = 0.0f;
            bool                      lampOn   = st.motorOn.load    (std::memory_order_relaxed) ||
                                                 st.diskActive.load (std::memory_order_relaxed);

            switch (st.doorState)
            {
                case DriveWidgetState::Door::Open:     progress = 1.0f;     break;
                case DriveWidgetState::Door::Opening:  progress = t;        break;
                case DriveWidgetState::Door::Closing:  progress = 1.0f - t; break;
                case DriveWidgetState::Door::Closed:   progress = 0.0f;     break;
            }

            m_deskScene.SetDriveVisuals (i, lampOn, progress, st.writeProtect.Any());
        }

        // Each desk drive's lamp is lit for a tenth of a second after a hard
        // disk command, so a run of reads reads as steady activity, and while
        // a 3.5-inch drive's motor runs. A ProFile's is its READY light, dark
        // with no image. A 3.5-inch drive with a disk in is
        // drawn with the disk in its slot. An HD20SC's front has its card's
        // model label ("20SC").
        for (int i = 0; i < m_deskScene.GetExtraCount(); i++)
        {
            const DeskDrive  & drive  = m_deskScene.GetExtraDrive (i);
            bool               lampOn = IsDriveBusy (drive);



            if (drive.model == DeskDriveModel::ProFile)
            {
                lampOn = !GetDriveImagePath (drive).empty() && DriveLamp::IsReadyLit (lampOn, nowMs);
            }

            m_deskScene.SetExtraVisuals (i, lampOn, HasDiskIn (drive), GetDriveModelLabel (drive));
        }

        m_deskScene.SetCaseSwitch (m_shell.GetChromeFacts().hasInterlaceSwitch, TextInterlaceSwitch::IsOn (m_shell.m_machine));
        m_deskScene.SetCardSlots  (m_shell.GetChromeFacts().apple3ProFileSlots);

        // The volume wheel is turned to the tape volume, however it was last
        // set: dragged, or from the Settings slider.
        m_deskScene.SetRecorderVolumeTurn (m_shell.m_audio->GetTapeSource().GetVolume() * s_kVolumeWheelTurnRad);

        // A mount or eject changes the basename strip under the drive, and so
        // does write-protecting the disk, since the padlock is a glyph at the
        // head of that name, and so does the info icon after it. None of them
        // runs a layout pass, so watch them here and re-hang the labels (with
        // their text measurement) on a change.
        {
            bool  labelsMoved = badgeMoved;

            for (int i = 0; i < (int) m_sceneLabelPath.size(); i++)
            {
                std::string  source = m_shell.GetShownDriveStatus().GetBay (6, i).path;

                if (source != m_sceneLabelPath[i])
                {
                    m_sceneLabelPath[i] = source;
                    labelsMoved         = true;
                }
            }

            // Every other drive has its name in the desk's extra drives'
            // labels.
            for (int i = 0; i < (int) m_sceneExtraPath.size() && i < m_deskScene.GetExtraCount(); i++)
            {
                const DeskDrive  & drive  = m_deskScene.GetExtraDrive (i);
                std::string        source = GetDriveImagePath (drive);

                if (!source.empty() && IsDriveWriteProtected (drive))
                {
                    source += "*";
                }

                if (source != m_sceneExtraPath[(size_t) i])
                {
                    m_sceneExtraPath[(size_t) i] = source;
                    labelsMoved                  = true;
                }
            }

            // The recorder's keys follow the transport, and a clicked key's
            // dip is redrawn every frame until the key is back up.
            if (SyncRecorderKeys ((int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                                       std::chrono::steady_clock::now().time_since_epoch()).count()))
            {
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }

            // A name scrolling under the pointer moves every frame.
            if (m_sceneLabelHover >= 0 && m_sceneDiskLabelPeriod[(size_t) m_sceneLabelHover] > 0.0f)
            {
                labelsMoved = true;
            }

            if ((m_hoverExtra >= 0 || m_hoverDiskIi >= 0) && m_sceneDiskLabelPeriod[(size_t) s_kSceneHoverCell] > 0.0f)
            {
                labelsMoved = true;
            }

            if (labelsMoved)
            {
                SyncSceneDriveLabels();
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TickStrip
//
//  The drive overlay strip (FR-015), in fullscreen or with auto-hide on:
//  ticks the state machine from this frame's observations, applies its
//  capture effects, and composes the slid band the present hook renders. The
//  flat themes use the same state machine with the 2D widgets laid into the
//  band, so the drives hide and come back the same way in every theme. On the
//  windowed desk with the monitor, the same state machine raises the desk's
//  drives instead.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::TickStrip()
{
    // The desk slide also raises the 3.5-inch drives, so a desk with only
    // those has drives to reveal too.
    bool  stripHasDrives = m_shell.DeskSceneActive()
                         ? HasDriveRow() || AreDrivesOnBar() || (m_shell.IsDeskSlideActive() && HasDockedExtra())
                         : m_shell.GetChromeFacts().hasDiskController || AreDrivesOnBar();



    if ((m_shell.AreDrivesOnStrip() || m_shell.IsDeskSlideActive()) && stripHasDrives)
    {
        StripInputs   inputs;
        StripEffects  effects;
        POINT         cursor     = {};
        RECT          client     = {};
        RECT          area       = m_shell.m_chrome->GetDriveStripAreaPx();
        bool          deskSlide  = m_shell.IsDeskSlideActive();
        RECT          engageRect = deskSlide ? m_shell.m_chrome->GetDeskSlideCoverPx() : m_stripRectPx;
        bool          isHovering = false;
        float         progress   = 0.0f;
        bool          isOverDeck = false;
        int64_t       stripNowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                       std::chrono::steady_clock::now().time_since_epoch()).count();

        GetClientRect (m_shell.m_hwnd, &client);
        SetFlatStripTextClip (&area);

        inputs.nowMs = stripNowMs;

        // The reveal zone is half an inch tall at the bottom of the strip's
        // area (the screen's bottom in fullscreen, the bottom of the center
        // band in a window), or the bottom quarter of the free space under
        // the monitor when that is more than two inches. It is as wide as the
        // drives that rise into it.
        isHovering = m_shell.TryGetHoverPoint (cursor) && PtInRect (&client, cursor);

        if (isHovering)
        {
            LONG  edgeTop    = m_shell.m_chrome->GetDeskSlideRevealTopPx();
            bool  isAtEdge   = false;
            bool  isInRect   = false;
            bool  isInColumn = false;



            isAtEdge = PtInRect (&area, cursor) && cursor.y >= edgeTop;

            // Mid-slide the strip extends below its area, over the //c switch
            // strip. The strip stays raised only for a pointer on the part in
            // the area; otherwise a pointer on the switch strip raised it
            // again each time it went down.
            IntersectRect (&engageRect, &engageRect, &area);

            isInRect   = PtInRect (&engageRect, cursor) != FALSE;
            isInColumn = (isAtEdge || isInRect) && m_shell.m_chrome->IsPointInDriveColumn (cursor);
            isOverDeck = isInRect && isInColumn;

            inputs.pointerAtBottomEdge = isAtEdge && isInColumn;
            inputs.pointerOverStrip    = m_stripState.Mode() != StripMode::Hidden &&
                                         (isOverDeck || m_shell.m_chrome->IsPointOnDriveBar (cursor));
        }

        inputs.buttonDown    = DxuiInputState::IsKeyDown (VK_LBUTTON) || DxuiInputState::IsKeyDown (VK_RBUTTON) ||
                               DxuiInputState::IsKeyDown (VK_MBUTTON);

        // Keyboard focus on a drive raises the strip, or its outline would be
        // on a drive that is off the screen.
        inputs.hotkey        = m_stripHotkeyPending || (m_shell.IsDriveRowFocused() && m_stripState.Mode() == StripMode::Hidden);
        m_stripHotkeyPending = false;

        // A drive's menu pins the strip too, or the drive it was opened on
        // would slide away while the pointer is on the menu. So does a drag
        // of the window's frame, which takes the pointer off the strip.
        // The status bar doesn't pin the strip: a pointer on it is not on the
        // drives.
        inputs.pinned        = m_shell.m_window->IsInSizeMove() || m_stripBrowseOpen || m_shell.m_chrome->IsDriveTooltipVisible() ||
                               m_shell.IsDriveRowFocused() ||
                               (m_shell.m_host != nullptr && m_shell.m_host->GetContextMenu().IsVisible());

        // LIVE, not Active: Mouse mode being CONFIGURED is not the guest
        // owning the pointer. At a BASIC prompt in Mouse mode the host
        // cursor is the only pointer there is, and the bottom edge must
        // summon the strip -- Active gated the reveal off for the whole
        // session on a machine whose mouse is built in.
        inputs.guestPointer  = m_shell.m_input->GetMouseInput().IsPaddleCaptured()    ? GuestPointerMode::Paddle
                             : m_shell.m_input->GetMouseInput().IsGuestMouseLive()    ? GuestPointerMode::Mouse
                             :                       GuestPointerMode::None;

        effects = m_stripState.Tick (inputs);

        if (effects.releaseCapture)
        {
            if (m_shell.m_input->GetMouseInput().IsPaddleCaptured())
            {
                m_shell.m_input->GetMouseInput().StopPaddleCapture();
            }
            else
            {
                m_stripSuppressGuestMouse = true;
            }
        }

        if (effects.restoreCapture == GuestPointerMode::Paddle)
        {
            m_shell.m_input->GetMouseInput().StartPaddleCapture();
        }
        else if (effects.restoreCapture == GuestPointerMode::Mouse)
        {
            m_stripSuppressGuestMouse = false;
        }

        progress = m_stripState.SlideProgress (stripNowMs);

        // The desk's slide re-solves the scene only when the progress moves,
        // and the frame at progress 0 is presented too, so nothing is left
        // part-way up.
        if (deskSlide)
        {
            if (progress != m_shell.m_chrome->GetDeskSlideProgress())
            {
                m_shell.m_chrome->ComposeDeskSlide (progress);
                m_shell.m_chrome->SlideDriveBar (m_shell.m_chrome->GetDriveBarSlideForDesk (progress));
                m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
            }

        }

        // The drives grow under the pointer once they are up. The flat
        // widgets don't.
        if (m_shell.DeskSceneActive() && m_shell.m_chrome->UpdateDockHover (cursor, isOverDeck, progress, stripNowMs))
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }

        // The band slides up from the bottom edge: only the top
        // `progress * height` sliver is on-screen mid-animation. The flat
        // widgets' band is the windowed drive bar's height; the scene's is
        // the row its drives compose into.
        if (!deskSlide)
        {
            PlaceStripSlide (stripNowMs);
        }

        // The strip's drive labels move with its slide: positioned again on
        // every pass so they track the band on its way in and out, and gone
        // with it. The flat widgets draw their labels themselves. The desk's
        // slide positions them in ComposeDeskSlide.
        if (m_shell.DeskSceneActive() && !deskSlide)
        {
            SyncSceneDriveLabels();
        }

        if (m_stripState.Mode() != StripMode::Hidden)
        {
            m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
        }
    }
    else
    {
        // Not presenting the strip (windowed without auto-hide, or fullscreen
        // left): never strand a suppressed guest mouse.
        m_stripSuppressGuestMouse = false;
        m_stripRectPx             = {};

        SetFlatStripTextClip (nullptr);
    }

    PlaceFullscreenStatusBar ((m_shell.AreDrivesOnStrip() || m_shell.IsDeskSlideActive()) && stripHasDrives);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PlaceFullscreenStatusBar
//
//  In fullscreen the status bar is along the bottom edge, under the drive
//  strip, and slides up with it. It stays up while the pointer is on the bar
//  and while one of its menus is open, after the strip has gone. With no
//  strip, the pointer at the bottom edge also raises it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PlaceFullscreenStatusBar (bool isStripRunning)
{
    ShellStatusBar  & status   = m_shell.m_chrome->GetStatus();
    RECT              client   = {};
    POINT             cursor   = {};
    float             progress = 0.0f;
    int               edgePx   = m_shell.m_scaler.ToPx (status.GetBar().GetBandDp());
    int64_t           nowMs    = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                     std::chrono::steady_clock::now().time_since_epoch()).count();



    if (!m_shell.m_renderer->GetD3D().IsFullscreen() || m_shell.m_hwnd == nullptr || !GetClientRect (m_shell.m_hwnd, &client))
    {
        return;
    }

    if (isStripRunning)
    {
        progress = m_stripState.SlideProgress (nowMs);

        if (m_shell.TryGetHoverPoint (cursor) && status.IsHolding (cursor))
        {
            progress = 1.0f;
        }
    }
    else if (m_shell.TryGetHoverPoint (cursor))
    {
        progress = (cursor.y >= client.bottom - edgePx || status.IsHolding (cursor)) ? 1.0f : 0.0f;
    }

    status.PlaceFullscreen (client, progress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PlaceStripSlide
//
//  Places the auto-hide strip where its slide is at nowMs: its band, and the
//  drives on it. Called each UI frame, and by a resize, so the strip follows
//  the window's new size in the frame the resize draws.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PlaceStripSlide (int64_t nowMs)
{
    RECT   area       = m_shell.m_chrome->GetDriveStripAreaPx();
    float  progress   = m_stripState.SlideProgress (nowMs);
    float  stripZoom  = m_shell.m_chrome->GetStripZoom();
    int    bandH      = m_shell.DeskSceneActive() ? m_shell.m_scaler.ToPx (s_kStripBandDp)
                                                  : m_shell.m_scaler.Zoomed (stripZoom).ToPx (m_shell.m_chrome->GetDriveBarThicknessDp());
    bool   wasShowing = m_stripRectPx.bottom > m_stripRectPx.top;
    int    barH       = 0;



    // The widgets' text is cropped to the area this layout has, which a
    // resize moves.
    SetFlatStripTextClip (&area);

    // The drive bar rides the strip's slide too.
    if ((m_shell.DeskSceneActive() || AreDrivesOnBar()) && progress != m_shell.m_chrome->GetDriveBarSlideProgress())
    {
        m_shell.m_chrome->SlideDriveBar (progress);
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    // The drives in 3D go above the drive bar's boxes, not behind them.
    if (m_shell.DeskSceneActive() && HasDriveRow() && AreDrivesOnBar())
    {
        barH   = m_shell.m_chrome->GetDriveBarSlideHeightPx();
        bandH += barH;
    }

    // On the frame where the strip finishes hiding, the mode is
    // already Hidden, so nothing else requests a present. Without
    // this, the last partly-slid frame stays on screen.
    if (progress <= 0.0f && wasShowing)
    {
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }

    if (progress > 0.0f)
    {
        m_stripRectPx = { area.left, area.bottom - (int) (progress * (float) bandH),
                          area.right, area.bottom - (int) (progress * (float) bandH) + bandH };

        if (m_shell.DeskSceneActive())
        {
            m_shell.m_chrome->ComposeStripScene (m_stripRectPx, barH, m_shell.m_chrome->GetDockHover(), m_stripComp);

            // A drive grown under the pointer is taller than the band, and a
            // click on its top is a click on the strip.
            for (int i = 0; i < m_stripComp.driveCount; i++)
            {
                m_stripRectPx.top = std::min (m_stripRectPx.top, m_stripComp.driveRectPx[i].top);
            }

            for (int i = 0; i < m_stripComp.extraCount; i++)
            {
                m_stripRectPx.top = std::min (m_stripRectPx.top, m_stripComp.extraRectPx[i].top);
            }
        }
        else if (!AreDrivesOnBar())
        {
            // The flat widgets sit in the band wherever the slide has
            // put it this frame, bottom-anchored the way the windowed
            // bar anchors them, over the band's own surface. They paint
            // after the picture, so they ride over it.
            m_shell.m_chrome->LayoutDriveBandSurface (true, m_stripRectPx);
            m_shell.m_chrome->LayoutDriveWidgetsInCommandBar (m_shell.m_disks->GetDriveChrome(), bandH, area.right,
                                                              m_stripRectPx.bottom, stripZoom,
                                                              m_shell.m_disks->GetShownDriveCount());
        }
    }
    else
    {
        m_stripRectPx = {};
        m_stripComp   = {};

        if (!m_shell.DeskSceneActive() && !AreDrivesOnBar())
        {
            m_shell.m_chrome->SetDriveBandSurfaceVisible (false);
            m_shell.m_disks->GetDriveChrome()[0].SetVisible (false);
            m_shell.m_disks->GetDriveChrome()[1].SetVisible (false);
            m_shell.m_disks->GetDriveChrome()[0].Hide();
            m_shell.m_disks->GetDriveChrome()[1].Hide();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TickCompass
//
//  A COMPASS ARROW REPEATS WHILE PRESSED, and a pressed arrow produces no
//  messages for the frame loop: the pointer is not moving, which is the
//  condition the repeat exists for. So the compass requests a present the
//  whole time it is pressed, not only on the frames it fires; true when it
//  does.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TickCompass (int64_t nowMs)
{
    bool  wantsTick = m_sceneCompass.WantsTick();



    if (wantsTick)
    {
        m_sceneCompass.Tick (nowMs);
    }

    return wantsTick;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::WantsAnimationTick
//
//  Whether the compass is repeating or its hint is fading, so the idle frame
//  loop's wait is cut to the animation rate.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::WantsAnimationTick() const
{
    return m_sceneCompass.WantsTick() ||
           m_compassHintOpacity != (m_sceneCompass.IsHovered() ? 1.0f : 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::PlanDrives
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::PlanDrives()
{
    const GlobalUserPrefs   & prefs     = m_shell.m_settings->GetPrefs();
    float                     lo[3]     = {};
    float                     hi[3]     = {};
    float                     monitor   = 0.0f;
    std::vector<DeskDrive>    drives;
    DeskClassPlace            floppies  = DeskDrivePlan::ParsePlace (prefs.deskFloppies);
    DeskClassPlace            hardDisks = DeskDrivePlan::ParsePlace (prefs.deskHardDisks);
    bool                      hideCase  = !prefs.IsApple3CaseOnDesk();



    m_deskScene.MonitorModel().BoundsMin (lo);
    m_deskScene.MonitorModel().BoundsMax (hi);
    monitor = hi[0] - lo[0];

    m_plannedDiskIiCount = CountDiskIiDrives();
    drives               = GetMachineDrives();
    m_plannedDrives      = drives;

    // A compact theme's drive band has the Disk II widgets or the drive bar.
    // It has nothing for the Apple /// itself, so the built-in drive is there
    // with the others, as it is in a hidden monitor's row of drives.
    if (m_shell.m_chrome->GetTheme().compactDrives)
    {
        DeskDrivePlan::GetCompactPlaces (drives, floppies, hardDisks);
        hideCase = true;
    }

    m_plannedProFileSpot = m_proFileSpot;
    m_drivePlan          = DeskDrivePlan::Place (drives, floppies, hardDisks, monitor, prefs.deskFloppyPairBeside, m_plannedProFileSpot, hideCase);
    m_floppyPairMovable  = DeskDrivePlan::HasDiskIiPairUnderMonitor (DeskDrivePlan::Place (drives, floppies, hardDisks, monitor, false));

    for (const DeskDrivePlacement & placed : m_drivePlan)
    {
        int  meshId = 0;



        switch (placed.drive.model)
        {
            case DeskDriveModel::HardDisk20SC: meshId = IDR_MODEL_HARDDISK20SC_MESH; break;
            case DeskDriveModel::ProFile:      meshId = IDR_MODEL_PROFILE_MESH;      break;
            case DeskDriveModel::Sider:        meshId = IDR_MODEL_SIDER_MESH;        break;
            case DeskDriveModel::UniDisk35:    meshId = IDR_MODEL_UNIDISK35_MESH;    break;
            case DeskDriveModel::Apple35Drive:
            case DeskDriveModel::Apple35Plus:  meshId = IDR_MODEL_APPLE35_MESH;      break;
            case DeskDriveModel::Apple3Body:   meshId = IDR_MODEL_APPLE3_MESH;       break;
            case DeskDriveModel::DiskII:       meshId = DeskDrivePlan::IsMainDiskII (placed.drive) ? 0 : IDR_MODEL_DISKII_MESH; break;
            case DeskDriveModel::Disk3:        meshId = DeskDrivePlan::IsPairDrive (placed.drive) ? 0 : IDR_MODEL_DISK3_MESH;   break;
            default:                           break;
        }

        if (meshId != 0 && placed.spot != DeskDriveSpot::DriveBar)
        {
            HRESULT  hr = m_deskScene.LoadExtraModel (placed.drive.model, PrinterPanel::LoadBinaryResource (meshId));



            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (placed.drive.model == DeskDriveModel::Apple3Body)
        {
            HRESULT  hr = m_deskScene.LoadCaseSwitch (PrinterPanel::LoadBinaryResource (IDR_MODEL_APPLE3_SWITCH_MESH));



            IGNORE_RETURN_VALUE (hr, S_OK);

            hr = m_deskScene.LoadCardConnector (PrinterPanel::LoadBinaryResource (IDR_MODEL_APPLE3_PROFILE_CARD_MESH));
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }

    m_deskScene.SetDrivePlan (m_drivePlan);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetProFileSpot
//
////////////////////////////////////////////////////////////////////////////////

DeskDriveSpot ShellDeskScene::GetProFileSpot (SettingsProFilePlacement placement)
{
    DeskDriveSpot  spot = DeskDriveSpot::UnderMonitor;



    switch (placement)
    {
        case SettingsProFilePlacement::OnComputer: spot = DeskDriveSpot::UnderMonitor; break;
        case SettingsProFilePlacement::Side:       spot = DeskDriveSpot::LeftStack;    break;
        case SettingsProFilePlacement::Hidden:     spot = DeskDriveSpot::DriveBar;     break;
    }

    return spot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::RestoreProFilePlacement
//
//  The next layout plans the drives again if the place is a new one.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::RestoreProFilePlacement (const JsonValue * uiPrefs)
{
    SettingsProFilePlacement  placement = SettingsProFilePlacement::OnComputer;
    std::string               text;



    if (uiPrefs != nullptr && uiPrefs->HasString (SettingsJson::kpszProFilePlacementKey, text))
    {
        placement = SettingsJson::ProFilePlacementFromString (text, placement);
    }

    m_proFileSpot = GetProFileSpot (placement);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ApplyProFilePlacement
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ApplyProFilePlacement (SettingsProFilePlacement placement)
{
    m_proFileSpot = GetProFileSpot (placement);

    if (m_deskSceneReady && m_proFileSpot != m_plannedProFileSpot)
    {
        PlanDrives();
        LayOutWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::LayOutWindow
//
//  Lays the window out at its current size, for a drive plan that changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::LayOutWindow()
{
    RECT  rcClient = {};



    if (m_shell.m_hwnd != nullptr && GetClientRect (m_shell.m_hwnd, &rcClient))
    {
        (void) m_shell.OnSize ((UINT) (rcClient.right - rcClient.left), (UINT) (rcClient.bottom - rcClient.top));
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ReplanIfDrivesChanged
//
//  The plan is made when the machine's models load, which at startup is
//  ahead of the //c's external drive being connected from its saved state.
//  Planned for one drive, the pair stacked beside the monitor. A machine
//  rebuilt with the same monitor doesn't load its models again, so a drive
//  plugged into the //c Plus's disk port is found here too.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ReplanIfDrivesChanged()
{
    int  diskIiCount = CountDiskIiDrives();



    if (m_deskSceneReady &&
        (diskIiCount != m_plannedDiskIiCount || m_proFileSpot != m_plannedProFileSpot || GetMachineDrives() != m_plannedDrives))
    {
        PlanDrives();

        //  Drives added or removed in a rebuild move the desk's layout, so
        //  the window is sized to it again, as Ctrl+0 does.
        if (m_resetViewOnReplan.exchange (false) && m_shell.DeskSceneActive() && m_shell.m_hwnd != nullptr)
        {
            PostMessage (m_shell.m_hwnd, WM_COMMAND, IDM_VIEW_RESET_SIZE, 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::HasDriveClass
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::HasDriveClass (DeskDriveClass driveClass) const
{
    bool  has = false;



    for (const DeskDrivePlacement & placed : m_drivePlan)
    {
        if (DeskDrivePlan::GetClass (placed.drive.model) == driveClass)
        {
            has = true;
        }
    }

    return has;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsClassOnDesk
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsClassOnDesk (DeskDriveClass driveClass) const
{
    bool  onDesk = false;



    for (const DeskDrivePlacement & placed : m_drivePlan)
    {
        if (DeskDrivePlan::GetClass (placed.drive.model) == driveClass && placed.spot != DeskDriveSpot::DriveBar)
        {
            onDesk = true;
        }
    }

    return onDesk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ToggleClassOnDesk
//
//  Saves the class's new place and lays the window out again, as the
//  auto-hide switch does.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ToggleClassOnDesk (DeskDriveClass driveClass)
{
    GlobalUserPrefs  & prefs    = m_shell.m_settings->GetPrefs();
    const char       * place    = DeskDrivePlan::FormatPlace (IsClassOnDesk (driveClass) ? DeskClassPlace::Bar : DeskClassPlace::Desk);



    (driveClass == DeskDriveClass::Floppy ? prefs.deskFloppies : prefs.deskHardDisks) = place;
    m_shell.m_settings->SaveGlobalPrefs();

    PlanDrives();
    LayOutWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ToggleRecorderOnDesk
//
//  Saves the recorder's new place and lays the window out again, as a drive
//  class's toggle does.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ToggleRecorderOnDesk()
{
    GlobalUserPrefs  & prefs = m_shell.m_settings->GetPrefs();



    prefs.recorderInDock = !prefs.recorderInDock;
    m_shell.m_settings->SaveGlobalPrefs();

    m_deskScene.SetRecorderShown (m_shell.m_tapeDeck->IsRecorderOnDesk());
    InvalidateSceneComposition();
    LayOutWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsFloppyPairBesideOffered
//
//  The choice is saved for every machine, so a pair that can't go under the
//  monitor, such as the Apple ///'s drives, has no row even when it is on.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsFloppyPairBesideOffered() const
{
    return m_floppyPairMovable && (m_shell.m_settings->GetPrefs().deskFloppyPairBeside || !m_shell.AreDrivesAutoHidden());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ToggleApple3Case
//
//  Saves the choice and plans the drives again, since the built-in drive is a
//  separate Disk /// while the case is hidden. The case is on the desk only
//  with its monitor, so a hidden monitor comes back with it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ToggleApple3Case()
{
    GlobalUserPrefs  & prefs = m_shell.m_settings->GetPrefs();



    prefs.showApple3Case = !prefs.IsApple3CaseOnDesk();
    m_shell.m_settings->SaveGlobalPrefs();

    if (prefs.showApple3Case && !prefs.crtMonitor)
    {
        m_shell.m_chrome->SetCrtMonitorEnabled (true);
    }
    else
    {
        PlanDrives();
        LayOutWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::ToggleFloppyPairBeside
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::ToggleFloppyPairBeside()
{
    GlobalUserPrefs  & prefs = m_shell.m_settings->GetPrefs();



    prefs.deskFloppyPairBeside = !prefs.deskFloppyPairBeside;
    m_shell.m_settings->SaveGlobalPrefs();

    PlanDrives();
    LayOutWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsFloppy35
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsFloppy35 (const DeskDrive & drive)
{
    return drive.model == DeskDriveModel::UniDisk35 || drive.model == DeskDriveModel::Apple35Drive || drive.model == DeskDriveModel::Apple35Plus;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsHardDisk
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsHardDisk (const DeskDrive & drive)
{
    return DeskDrivePlan::GetClass (drive.model) == DeskDriveClass::HardDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsSecondDiskII
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsSecondDiskII (const DeskDrive & drive)
{
    return DeskDrivePlan::IsDiskII (drive.model) && !DeskDrivePlan::IsMainDiskII (drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsExtraFloppy525
//
//  A 5.25-inch drive the scene draws by itself: a second card's Disk II, the
//  Apple ///'s drives 3 and 4, or the Apple ///, for its built-in drive.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsExtraFloppy525 (const DeskDrive & drive)
{
    DeskDrive  mount = DeskDrivePlan::GetMountDrive (drive);



    return DeskDrivePlan::IsDiskII (mount.model) && (drive.model == DeskDriveModel::Apple3Body || !DeskDrivePlan::IsPairDrive (drive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::TakesImage
//
//  A 3.5-inch drive or a 5.25-inch drive outside the pair, which mounts the
//  image, or a hard disk, which attaches it after a confirmed restart. The
//  pair has its widgets' clicks and drop targets instead.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::TakesImage (const DeskDrive & drive)
{
    return IsFloppy35 (drive) || IsHardDisk (drive) || IsExtraFloppy525 (drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsDriveBusy
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsDriveBusy (const DeskDrive & drive) const
{
    bool  busy = false;



    switch (drive.model)
    {
        case DeskDriveModel::HardDisk20SC:
        case DeskDriveModel::ProFile:
        case DeskDriveModel::Sider:
            busy = m_shell.GetShownDriveStatus().GetHardDiskActivity (drive.slot, drive.drive).isBusy;
            break;

        case DeskDriveModel::UniDisk35:
        case DeskDriveModel::Apple35Drive:
        case DeskDriveModel::Apple35Plus:
            busy = m_shell.GetShownDriveStatus().GetFloppy35Activity (drive.slot, drive.drive).isMotorOn;
            break;

        case DeskDriveModel::DiskII:
        case DeskDriveModel::Disk3:
        case DeskDriveModel::Apple3Body:
            busy = m_shell.GetShownDriveStatus().GetActivity (drive.slot, drive.drive).isMotorOn;
            break;

        default:
            break;
    }

    return busy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::HasDiskIn
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::HasDiskIn (const DeskDrive & drive) const
{
    bool  hasDisk = false;



    if (drive.model == DeskDriveModel::UniDisk35 || drive.model == DeskDriveModel::Apple35Drive || drive.model == DeskDriveModel::Apple35Plus)
    {
        hasDisk = m_shell.GetShownDriveStatus().GetFloppy35 (drive.slot, drive.drive).hasDisk;
    }
    else if (IsExtraFloppy525 (drive))
    {
        hasDisk = m_shell.GetShownDriveStatus().GetBay (drive.slot, drive.drive).isMounted;
    }

    return hasDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveImagePath
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDeskScene::GetDriveImagePath (const DeskDrive & drive) const
{
    std::string  path;



    switch (drive.model)
    {
        case DeskDriveModel::HardDisk20SC:
        case DeskDriveModel::ProFile:
        case DeskDriveModel::Sider:
            path = m_shell.GetShownDriveStatus().GetHardDisk (drive.slot, drive.drive).path;
            break;

        case DeskDriveModel::UniDisk35:
        case DeskDriveModel::Apple35Drive:
        case DeskDriveModel::Apple35Plus:
            path = m_shell.GetShownDriveStatus().GetFloppy35 (drive.slot, drive.drive).path;
            break;

        case DeskDriveModel::DiskII:
        case DeskDriveModel::Disk3:
        case DeskDriveModel::Apple3Body:
            path = m_shell.GetShownDriveStatus().GetBay (drive.slot, drive.drive).path;
            break;

        default:
            break;
    }

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetMachineDrives
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DeskDrive> ShellDeskScene::GetMachineDrives() const
{
    return DeskDrivePlan::Collect (m_shell.m_machine.GetConfig(), CountDiskIiDrives(), m_shell.m_disks->GetFloppyModel());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDeskScene::GetDriveTitle (const DeskDrive & drive) const
{
    std::wstring  title = GetModelTitle (drive);
    int           count = 0;



    for (const DeskDrive & other : GetMachineDrives())
    {
        count += (GetModelTitle (other) == title) ? 1 : 0;
    }

    return (count > 1) ? DriveLabel::AddAddress (title, drive) : title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetModelTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDeskScene::GetModelTitle (const DeskDrive & drive) const
{
    std::wstring  title;
    uint32_t      blocks = (drive.model == DeskDriveModel::HardDisk20SC) ? GetDriveDiskBlocks (drive) : GetDriveCapacityBlocks (drive);
    std::wstring  size   = (blocks != 0) ? L" " + DriveLabel::FormatDriveSize (drive.model, blocks) : std::wstring();



    switch (drive.model)
    {
        case DeskDriveModel::DiskII:        title = (drive.labelSlot != 0) ? std::format (L"Disk ][, slot {} drive {}", drive.labelSlot, drive.drive + 1)
                                                                           : std::format (L"Disk ][, drive {}", drive.drive + 1); break;
        case DeskDriveModel::Disk2c:        title = drive.onPort ? std::format (L"Disk IIc, slot 6 drive {}", drive.drive + 1) : std::format (L"//c drive {}", drive.drive + 1); break;
        case DeskDriveModel::UniDisk35:     title = L"UniDisk 3.5";                                       break;
        case DeskDriveModel::Apple35Drive:  title = L"Apple 3.5 Drive";                                   break;
        case DeskDriveModel::Apple35Plus:   title = L"Built-in 3.5 drive";                                break;
        case DeskDriveModel::HardDisk20SC:  title = std::format (L"Hard Disk 20SC{}, SCSI ID {}", size, drive.drive); break;
        case DeskDriveModel::ProFile:       title = L"ProFile" + size;                                    break;
        case DeskDriveModel::Sider:         title = std::format (L"Sider{}, drive {}", size, drive.drive + 1); break;
        case DeskDriveModel::Apple3Body:    title = L"Built-in drive"; break;
        case DeskDriveModel::Disk3:         title = drive.builtIn ? L"Built-in drive" : std::format (L"Disk ///, drive {}", drive.drive + 1); break;
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDiskIiDrive
//
////////////////////////////////////////////////////////////////////////////////

DeskDrive ShellDeskScene::GetDiskIiDrive (int drive) const
{
    DeskDrive  out = { m_deskSceneFloppy, 6, drive };



    for (const DeskDrive & planned : m_plannedDrives)
    {
        if (DeskDrivePlan::IsMainDiskII (planned) && planned.drive == drive)
        {
            out = planned;
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveDiskBlocks
//
//  A 3.5-inch disk's size follows its sides: one side is 400K, two 800K.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ShellDeskScene::GetDriveDiskBlocks (const DeskDrive & drive) const
{
    constexpr uint32_t  kBlocksPerSide = 800;
    uint32_t            blocks         = 0;



    switch (drive.model)
    {
        case DeskDriveModel::HardDisk20SC:
        case DeskDriveModel::ProFile:
        case DeskDriveModel::Sider:
            blocks = m_shell.GetShownDriveStatus().GetHardDisk (drive.slot, drive.drive).imageBlocks;
            break;

        case DeskDriveModel::UniDisk35:
        case DeskDriveModel::Apple35Drive:
        case DeskDriveModel::Apple35Plus:
            blocks = (uint32_t) m_shell.GetShownDriveStatus().GetFloppy35 (drive.slot, drive.drive).sides * kBlocksPerSide;
            break;

        default:
            break;
    }

    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveCapacityBlocks
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ShellDeskScene::GetDriveCapacityBlocks (const DeskDrive & drive) const
{
    bool  hasCapacity = drive.model == DeskDriveModel::ProFile || drive.model == DeskDriveModel::Sider;



    return hasCapacity ? m_shell.GetShownDriveStatus().GetHardDisk (drive.slot, drive.drive).capacityBlocks : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::GetDriveModelLabel
//
//  The model on the front of an HD20SC ("20SC"), from the first drive on its
//  card with an image. Empty for any other drive.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDeskScene::GetDriveModelLabel (const DeskDrive & drive) const
{
    const DriveStatus  & status = m_shell.GetShownDriveStatus();
    uint32_t             blocks = 0;



    if (drive.model != DeskDriveModel::HardDisk20SC)
    {
        return std::wstring();
    }

    for (int id = 0; id < AppleScsiCard::kTargets && blocks == 0; id++)
    {
        blocks = status.GetHardDisk (drive.slot, id).imageBlocks;
    }

    return ScsiHardDisk::FormatModelLabel (blocks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::IsDriveWriteProtected
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::IsDriveWriteProtected (const DeskDrive & drive) const
{
    bool  protect = false;



    switch (drive.model)
    {
        case DeskDriveModel::HardDisk20SC:
        case DeskDriveModel::ProFile:
        case DeskDriveModel::Sider:
            protect = m_shell.GetShownDriveStatus().GetHardDisk (drive.slot, drive.drive).isWriteProtected;
            break;

        case DeskDriveModel::UniDisk35:
        case DeskDriveModel::Apple35Drive:
        case DeskDriveModel::Apple35Plus:
            protect = m_shell.GetShownDriveStatus().GetFloppy35 (drive.slot, drive.drive).isWriteProtected;
            break;

        case DeskDriveModel::DiskII:
        case DeskDriveModel::Disk3:
        case DeskDriveModel::Apple3Body:
            protect = m_shell.GetShownDriveStatus().GetBay (drive.slot, drive.drive).writeProtect.Any();
            break;

        default:
            break;
    }

    return protect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::AreDiskIiStacked
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::AreDiskIiStacked() const
{
    bool  stacked = false;



    for (const DeskDrivePlacement & placement : m_drivePlan)
    {
        stacked = stacked || (DeskDrivePlan::IsMainDiskII (placement.drive) && (placement.spot == DeskDriveSpot::LeftStack || placement.spot == DeskDriveSpot::RightStack));
    }

    return stacked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::AreDrivesOnBar
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDeskScene::AreDrivesOnBar() const
{
    bool  onBar = false;



    for (const DeskDrivePlacement & placement : m_drivePlan)
    {
        onBar = onBar || placement.spot == DeskDriveSpot::DriveBar;
    }

    return onBar || m_shell.m_tapeDeck->IsRecorderDocked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::BrowseExtraDrive
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::BrowseExtraDrive (int index)
{
    if (index >= 0 && index < m_deskScene.GetExtraCount() && IsHardDisk (m_deskScene.GetExtraDrive (index)))
    {
        m_shell.BrowseHardDisk (m_deskScene.GetExtraDrive (index));
    }
    else if (index >= 0 && index < m_deskScene.GetExtraCount())
    {
        BrowseDeskDrive (m_deskScene.GetExtraDrive (index));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::BrowseDeskDrive
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::BrowseDeskDrive (const DeskDrive & drive)
{
    if (TakesImage (drive))
    {
        m_shell.m_drivePickers->OpenForDeskDrive (DeskDrivePlan::GetMountDrive (drive));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDeskScene::InsertInExtraDrive
//
////////////////////////////////////////////////////////////////////////////////

void ShellDeskScene::InsertInExtraDrive (int index, const std::wstring & path)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (index < 0 || index >= m_deskScene.GetExtraCount(), S_OK);

    if (IsHardDisk (m_deskScene.GetExtraDrive (index)))
    {
        m_shell.ChangeHardDiskImage (m_deskScene.GetExtraDrive (index), path);
    }
    else if (TakesImage (m_deskScene.GetExtraDrive (index)))
    {
        DeskDrive  drive = DeskDrivePlan::GetMountDrive (m_deskScene.GetExtraDrive (index));

        hr = m_shell.m_disks->MountInDeskDrive (drive, path);
        CHR (hr);
    }

Error:
    return;
}
