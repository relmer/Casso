#include "Pch.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "EmuTests/EmbeddedMachineJson.h"
#include "HResultAssert.h"
#include "Ui/Settings/HardwarePage.h"
#include "Ui/Settings/PortsPage.h"
#include "Ui/Settings/PrintingPage.h"
#include "Ui/Settings/SettingsJson.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SlotCards.h"
#include "SettingsRecordingSink.h"
#include "resource.h"

// The settings state is large on the stack. Suppress C6262 for this file only.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3SettingsTests
//
//  The Apple ///'s settings model, over the machine files Casso ships: the
//  memory sizes, external drives, slots 1 to 4 with the ProFile interface
//  card, the serial port and the ProFile placement it offers, the Apple II
//  options it doesn't, and each value written to the machine's file, with a
//  reset for the ones that take one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3SettingsTests)
{
public:

    static JsonValue Parse (const std::string & text)
    {
        JsonValue       value;
        JsonParseError  error;



        AssertSucceeded (JsonParser::Parse (text, value, error));

        return value;
    }


    static std::string Write (const JsonValue & value)
    {
        std::string          text;
        JsonWriter::Options  opts;



        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (value, opts, text));

        return text;
    }


    static void LoadMachine (SettingsPanelState & state, const std::string & machine, int resourceId)
    {
        JsonValue  json = Parse (EmbeddedMachineJson::Load (resourceId));



        AssertSucceeded (state.LoadFromMachine (machine, json, json));
    }


    static bool Contains (const std::string & text, const std::string & part)
    {
        return text.find (part) != std::string::npos;
    }


    TEST_METHOD (Apple3_OffersItsMemoryDrivesSlotsAndSerialPort)
    {
        SettingsPanelState           state;
        const SettingsMachineInfo  * info = nullptr;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        info = &state.GetMachineInfo();

        Assert::IsTrue   (state.HasMemoryChoice());
        Assert::AreEqual ((size_t) 2,           info->memoryOptions.size());
        Assert::AreEqual (std::string ("128K"), info->memoryOptions[0]);
        Assert::AreEqual (std::string ("256K"), info->memoryOptions[1]);
        Assert::AreEqual (3,                    info->maxExternalDrives);
        Assert::AreEqual (1,                    info->firstSlot);
        Assert::AreEqual (4,                    info->lastSlot);
        Assert::AreEqual (1,                    state.GetSerialPortCount());
        Assert::AreEqual (std::string ("128K"), state.GetPrefs().memory);
        Assert::AreEqual (1,                    state.GetPrefs().externalDrives);
        Assert::IsTrue   (state.HasProFileCard(), L"slot 4's ProFile interface card");
    }


    TEST_METHOD (Apple3Plus_OffersOnly256K)
    {
        SettingsPanelState  state;



        LoadMachine (state, "Apple3Plus", IDR_MACHINE_APPLE3_PLUS);

        Assert::AreEqual ((size_t) 1,           state.GetMachineInfo().memoryOptions.size());
        Assert::AreEqual (std::string ("256K"), state.GetMachineInfo().memoryOptions[0]);
        Assert::AreEqual (E_INVALIDARG,         state.SetMemory ("128K"));
        Assert::AreEqual (std::string ("256K"), state.GetPrefs().memory);
        Assert::IsTrue   (state.HasProFileCard(), L"slot 4's ProFile interface card");
    }


    TEST_METHOD (Apple2e_HasNoneOfTheApple3Options)
    {
        SettingsPanelState  state;



        LoadMachine (state, "Apple2e", IDR_MACHINE_APPLE2E);

        Assert::IsFalse  (state.HasMemoryChoice());
        Assert::AreEqual (0, state.GetMachineInfo().firstSlot);
        Assert::AreEqual (7, state.GetMachineInfo().lastSlot);
        Assert::AreEqual (0, state.GetSerialPortCount());
        Assert::AreEqual (E_INVALIDARG, state.SetExternalDrives (1));
        Assert::IsFalse  (Contains (Write (state.BuildCurrentJson()), "\"proFilePlacement\""));
    }


    //  No Language Card, 80-column card or cassette among the Apple ///'s
    //  devices, and its slots offer only the ProFile interface card.
    TEST_METHOD (Apple3_HasNoAppleIIOptions)
    {
        SettingsPanelState           state;
        std::vector<SlotCardChoice>  choices;
        std::vector<std::string>     devices;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        choices = state.GetCardChoices();

        for (const HardwareEntry & entry : state.GetHardware())
        {
            Assert::IsFalse (entry.type == "language-card",      L"a Language Card");
            Assert::IsFalse (entry.type == "extended-80-column", L"an 80-column card");
            Assert::IsFalse (entry.type.find ("cassette") != std::string::npos, L"a cassette port");
        }

        // Slot 0 is the Language Card's.
        Assert::AreEqual (1, state.GetMachineInfo().firstSlot);

        for (const SlotCardChoice & choice : choices)
        {
            if (!choice.isHeading)
            {
                devices.push_back (choice.device);
            }
        }

        Assert::AreEqual ((size_t) 2,                                devices.size());
        Assert::AreEqual (std::string(),                             devices[0], L"Empty");
        Assert::AreEqual (std::string (kpszApple3ProFileCardDevice), devices[1]);
        Assert::AreEqual (std::wstring (L"Empty"),                   choices.front().label);
        Assert::AreEqual (std::wstring (L"ProFile interface card"),  choices.back().label);
    }


    TEST_METHOD (Memory_IsSavedAndTakesAReset)
    {
        SettingsPanelState     state;
        SettingsRecordingSink  sink;
        JsonValue              saved;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);

        Assert::IsFalse (state.RequiresReset());
        AssertSucceeded (state.SetMemory ("256K"));

        Assert::IsTrue  (state.IsDirty());
        Assert::IsTrue  (state.RequiresReset());
        AssertSucceeded (state.Apply (sink, saved));
        Assert::AreEqual (1, sink.queuedResetCount);
        Assert::IsTrue  (Contains (Write (saved), "\"memory\":\"256K\""));
        Assert::IsFalse (Contains (Write (saved), "\"memory\":\"128K\""));
    }


    TEST_METHOD (Apple2Emulation_IsSavedAndTakesAReset)
    {
        SettingsPanelState  state;
        SettingsPanelState  reloaded;
        JsonValue           defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));
        JsonValue           saved;



        AssertSucceeded (state.LoadFromMachine ("Apple3", defaults, defaults));

        Assert::IsTrue  (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::None);
        Assert::IsFalse (Contains (Write (state.BuildCurrentJson()), "apple2Emulation"), L"off isn't written");

        state.SetApple2Emulation (Apple2EmulationLanguage::IntegerBasic);
        saved = state.BuildCurrentJson();

        Assert::IsTrue  (state.RequiresReset());
        Assert::IsTrue  (Contains (Write (saved), "\"apple2Emulation\":\"integer\""));

        AssertSucceeded (reloaded.LoadFromMachine ("Apple3", defaults, saved));
        Assert::IsTrue  (reloaded.GetPrefs().apple2Emulation == Apple2EmulationLanguage::IntegerBasic);

        reloaded.SetApple2Emulation (Apple2EmulationLanguage::None);

        Assert::IsFalse (Contains (Write (reloaded.BuildCurrentJson()), "apple2Emulation"), L"off removes the saved language");
    }


    //  A language picked on the status bar replaces the open sheet's value,
    //  unless the sheet has an unsaved choice.
    TEST_METHOD (Apple2Emulation_FollowsTheStatusBar)
    {
        SettingsPanelState  state;
        SettingsPanelState  bar;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        LoadMachine (bar,   "Apple3", IDR_MACHINE_APPLE3);
        bar.SetApple2Emulation (Apple2EmulationLanguage::Applesoft);

        state.RefreshMergedJson (bar.BuildCurrentJson());

        Assert::IsTrue  (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::Applesoft);
        Assert::IsFalse (state.IsDirty());
        Assert::IsFalse (state.FollowApple2Emulation (Apple2EmulationLanguage::Applesoft), L"no change to display");

        state.SetApple2Emulation (Apple2EmulationLanguage::IntegerBasic);

        Assert::IsFalse (state.FollowApple2Emulation (Apple2EmulationLanguage::None));
        Assert::IsTrue  (state.GetPrefs().apple2Emulation == Apple2EmulationLanguage::IntegerBasic);
    }


    TEST_METHOD (Memory_TheMachineDoesNotTake_IsRefused)
    {
        SettingsPanelState  state;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);

        Assert::AreEqual (E_INVALIDARG,         state.SetMemory ("64K"));
        Assert::AreEqual (std::string ("128K"), state.GetPrefs().memory);
        Assert::IsFalse  (state.IsDirty());
    }


    TEST_METHOD (ExternalDrives_AreSavedAndTakeAReset)
    {
        SettingsPanelState  state;
        std::string         text;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);

        AssertSucceeded  (state.SetExternalDrives (3));
        Assert::AreEqual (E_INVALIDARG, state.SetExternalDrives (4));
        Assert::AreEqual (E_INVALIDARG, state.SetExternalDrives (-1));

        text = Write (state.BuildCurrentJson());

        Assert::IsTrue   (state.RequiresReset());
        Assert::IsTrue   (Contains (text, "\"externalDrives\":3"));
        Assert::IsFalse  (Contains (text, "\"externalDrives\":1"));
    }


    //  A saved document loads back with the values, which is what the next
    //  start reads.
    TEST_METHOD (SavedValues_LoadBack)
    {
        SettingsPanelState  state;
        SettingsPanelState  reloaded;
        JsonValue           defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));
        JsonValue           saved;



        AssertSucceeded (state.LoadFromMachine ("Apple3", defaults, defaults));
        AssertSucceeded (state.SetMemory ("256K"));
        AssertSucceeded (state.SetExternalDrives (0));
        state.SetProFilePlacement (SettingsProFilePlacement::Hidden);

        saved = state.BuildCurrentJson();
        AssertSucceeded (reloaded.LoadFromMachine ("Apple3", defaults, saved));

        Assert::AreEqual (std::string ("256K"), reloaded.GetPrefs().memory);
        Assert::AreEqual (0,                    reloaded.GetPrefs().externalDrives);
        Assert::IsTrue   (reloaded.GetPrefs().proFilePlacement == SettingsProFilePlacement::Hidden);
        Assert::IsFalse  (reloaded.IsDirty());
    }


    TEST_METHOD (ProFilePlacement_IsSavedWithNoReset)
    {
        SettingsPanelState  state;
        std::string         text;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        Assert::IsTrue (state.GetPrefs().proFilePlacement == SettingsProFilePlacement::OnComputer);

        state.SetProFilePlacement (SettingsProFilePlacement::Side);
        text = Write (state.BuildCurrentJson());

        Assert::IsTrue  (state.IsDirty());
        Assert::IsFalse (state.RequiresReset());
        Assert::IsTrue  (Contains (text, "\"proFilePlacement\":\"side\""));
    }


    //  The setting is saved in the pref the desk's switch uses and applied with
    //  no reset. An Apple /// doesn't write the pref.
    TEST_METHOD (TextInterlace_IsSavedAndAppliedWithNoReset)
    {
        SettingsPanelState     plus;
        SettingsPanelState     apple3;
        SettingsRecordingSink  plusSink;
        SettingsRecordingSink  apple3Sink;
        JsonValue              saved;



        LoadMachine (plus,   "Apple3Plus", IDR_MACHINE_APPLE3_PLUS);
        LoadMachine (apple3, "Apple3",     IDR_MACHINE_APPLE3);

        plus.SetTextInterlace (true);

        Assert::IsTrue  (plus.IsDirty());
        Assert::IsFalse (plus.RequiresReset());
        AssertSucceeded (plus.Apply (plusSink, saved));
        Assert::AreEqual (0, plusSink.queuedResetCount);
        Assert::IsTrue  (plusSink.lastTextInterlace == true);
        Assert::IsTrue  (Contains (Write (saved), "\"textInterlace\":true"));

        apple3.SetProFilePlacement (SettingsProFilePlacement::Side);
        AssertSucceeded (apple3.Apply (apple3Sink, saved));
        Assert::IsTrue  (apple3Sink.lastProFilePlacement == SettingsProFilePlacement::Side, L"the ProFile moves with no restart");
        Assert::IsFalse (apple3Sink.lastTextInterlace.has_value());
        Assert::IsFalse (Contains (Write (saved), "textInterlace"));
    }


    //  A click on the desk's switch while the sheet is open is what OK saves,
    //  unless the checkbox was changed too.
    TEST_METHOD (TextInterlace_FollowsTheDeskSwitch)
    {
        SettingsPanelState  state;
        SettingsPanelState  bar;



        LoadMachine (state, "Apple3Plus", IDR_MACHINE_APPLE3_PLUS);
        LoadMachine (bar,   "Apple3Plus", IDR_MACHINE_APPLE3_PLUS);
        bar.SetTextInterlace (true);

        state.RefreshMergedJson (bar.BuildCurrentJson());

        Assert::IsTrue  (state.GetPrefs().textInterlace == true);
        Assert::IsFalse (state.IsDirty());

        state.SetTextInterlace (false);

        Assert::IsFalse (state.FollowTextInterlace (true));
        Assert::IsTrue  (state.GetPrefs().textInterlace == false);
    }


    TEST_METHOD (SerialPort_IsTheBuiltInPort)
    {
        SettingsPanelState     state;
        SettingsRecordingSink  sink;
        JsonValue              saved;



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);

        Assert::AreEqual (std::string(), state.GetSerialPortDevice (1));

        state.SetSerialPortDevice (1, "tcp:6501");

        Assert::AreEqual (std::string ("tcp:6501"), state.GetSerialPortDevice (1));
        Assert::IsTrue   (state.IsDirty());
        AssertSucceeded  (state.Apply (sink, saved));
        Assert::AreEqual ((size_t) 1, sink.serialConnects.size());
        Assert::IsTrue   (Contains (Write (saved), "\"tcp:6501\""));
    }


    //  The Ports tab has the serial port's row on the Apple ///, whose
    //  options are the ones every serial connector has, and the disk port's
    //  row right below it. Port 2's row is hidden.
    TEST_METHOD (SerialPort_IsTheFirstPortsRow)
    {
        SettingsPanelState             state;
        std::unique_ptr<PortsPage>     page    = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
        const std::vector<std::string> devices = { "", kpszSerialLoopback, kpszSerialFileOut, kpszSerialFileIn, kpszImageWriterDevice };



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        page->SetState (&state);

        Assert::IsTrue   (state.HasBuiltInSerialPorts());
        Assert::AreEqual (std::wstring (L"Serial port:"), page->GetRowLabel (PortsPage::kPort1Row));
        Assert::IsTrue   (page->GetRowValue (PortsPage::kPort1Row).IsVisible());
        Assert::IsFalse  (page->GetRowValue (PortsPage::kPort2Row).IsVisible());
        Assert::IsTrue   (page->GetRowValue (PortsPage::kDiskRow).IsVisible());

        page->SelectRow (PortsPage::kPort2Row);
        Assert::AreEqual ((int) PortsPage::kPort1Row, page->GetSelectedRow());

        for (const std::string & device : devices)
        {
            const std::vector<std::string>  & offered = page->GetPort (SerialPortId::Port1).GetDevices();

            Assert::IsTrue (std::find (offered.begin(), offered.end(), device) != offered.end(), TextEncoding::NarrowToWide (device).c_str());
        }

        //  The same page on a //c has every row again.
        LoadMachine (state, "Apple2c", IDR_MACHINE_APPLE2C);
        page->Rebuild();

        Assert::AreEqual (std::wstring (L"Port 1 (Printer):"), page->GetRowLabel (PortsPage::kPort1Row));
        Assert::IsTrue   (page->GetRowValue (PortsPage::kPort2Row).IsVisible());
        Assert::IsTrue   (page->GetRowValue (PortsPage::kDiskRow).IsVisible());
    }


    //  The disk port's row stages how many Disk /// drives are plugged in,
    //  up to the three the port takes.
    TEST_METHOD (DiskPort_StagesTheExternalDrives)
    {
        SettingsPanelState          state;
        std::unique_ptr<PortsPage>  page         = std::make_unique<PortsPage>();   // heap: the page overflows the frame (C6262)
        DxuiDpiScaler               scaler;
        DxuiKeyEvent                down;
        int                         serialBottom = 0;



        down.vk = VK_DOWN;

        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        AssertSucceeded (state.SetExternalDrives (0));
        page->SetState (&state);
        page->Layout ({ 0, 0, 900, 700 }, scaler);

        Assert::AreEqual (std::wstring (L"Disk port:"), page->GetRowLabel (PortsPage::kDiskRow));
        Assert::AreEqual (std::wstring (L"Empty"),      page->GetRowValue (PortsPage::kDiskRow).GetText());

        //  The row is right below the serial port's, and Down moves to it.
        serialBottom = static_cast<IDxuiControl &> (page->GetRowValue (PortsPage::kPort1Row)).GetBounds().bottom;
        Assert::IsTrue (static_cast<IDxuiControl &> (page->GetRowValue (PortsPage::kDiskRow)).GetBounds().top - serialBottom < serialBottom,
                        L"no gap for a hidden row");
        Assert::IsTrue (static_cast<IDxuiControl &> (page->GetRowValue (PortsPage::kPort1Row)).OnKey (down));
        Assert::AreEqual ((int) PortsPage::kDiskRow, page->GetSelectedRow());
        Assert::IsTrue   (page->IsRowDetailVisible (PortsPage::kDiskRow));

        //  The number of drives is the panel's one control, level with the
        //  serial port's device.
        Assert::IsTrue   (page->GetDiskPort().GetCountDropdown().IsVisible());
        Assert::IsFalse  (page->GetDiskPort().IsAddRowShown());
        Assert::AreEqual (page->GetPanelRect().top + scaler.ToPx (SettingsRowPanel::kPagePadDp) / 2, page->GetDiskPort().GetCountDropdown().GetBounds().top);

        page->GetDiskPort().ChooseCount (1);
        Assert::AreEqual (1, state.GetPrefs().externalDrives);
        Assert::AreEqual (std::wstring (L"Disk ///"), page->GetRowValue (PortsPage::kDiskRow).GetText());

        page->GetDiskPort().ChooseCount (3);
        Assert::AreEqual (3, state.GetPrefs().externalDrives);
        Assert::AreEqual (3, page->GetDiskPort().GetCountDropdown().GetSelectedIndex());
        Assert::AreEqual (std::wstring (L"3 Disk /// drives"), page->GetRowValue (PortsPage::kDiskRow).GetText());
        Assert::IsTrue   (state.IsDirty());

        page->GetDiskPort().ChooseCount (0);
        Assert::AreEqual (std::wstring (L"Empty"), page->GetRowValue (PortsPage::kDiskRow).GetText());

        //  The same page on a //c has the drive rows again.
        LoadMachine (state, "Apple2c", IDR_MACHINE_APPLE2C);
        page->Rebuild();
        Assert::IsFalse (page->GetDiskPort().GetCountDropdown().IsVisible());
        Assert::IsTrue  (page->GetDiskPort().IsAddRowShown());
    }


    TEST_METHOD (SerialPort_TakesTheImageWriter)
    {
        SettingsPanelState              state;
        std::vector<PrinterConnection>  builtIn = { { PrinterConnection::Kind::SerialPort, 1 } };



        LoadMachine (state, "Apple3", IDR_MACHINE_APPLE3);
        AssertSucceeded (state.SetSerialAttachment (SerialPortId::Port1, { kpszImageWriterDevice, "" }));

        Assert::IsTrue (state.GetPrinterConnections() == builtIn);
        Assert::IsTrue (PrintingPage::GetLineTexts (builtIn, true, true) == std::vector<std::wstring> { L"ImageWriter II on the serial port" });

        AssertSucceeded (state.SetSerialAttachment (SerialPortId::Port1, {}));

        Assert::IsTrue (state.GetPrinterConnections().empty());
        AssertFailed   (state.SetSerialAttachment (SerialPortId::Port2, { kpszSerialLoopback, "" }));
    }


    TEST_METHOD (SerialPort_FileIsSavedAndApplied)
    {
        SettingsPanelState     state;
        SettingsPanelState     reloaded;
        SettingsRecordingSink  sink;
        JsonValue              defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));
        JsonValue              saved;



        AssertSucceeded (state.LoadFromMachine ("Apple3", defaults, defaults));

        AssertSucceeded (state.SetSerialAttachment (SerialPortId::Port1, { kpszSerialFileOut, "C:\\out.txt" }));

        Assert::IsTrue  (state.IsDirty());
        Assert::IsFalse (state.RequiresReset());
        AssertSucceeded (state.Apply (sink, saved));
        Assert::AreEqual ((size_t) 1, sink.serialConnects.size());

        AssertSucceeded (reloaded.LoadFromMachine ("Apple3", defaults, saved));
        Assert::AreEqual (std::string (kpszSerialFileOut), reloaded.GetSerialPortDevice (1));
        Assert::AreEqual (std::string ("C:\\out.txt"),     reloaded.GetSerialAttachment (SerialPortId::Port1).path);
    }


    TEST_METHOD (JoystickPorts_AreSavedAndTakeAReset)
    {
        SettingsPanelState  state;
        SettingsPanelState  reloaded;
        JsonValue           defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));



        AssertSucceeded (state.LoadFromMachine ("Apple3", defaults, defaults));
        Assert::IsTrue  (state.HasJoystickPorts());
        Assert::IsFalse (state.IsDirty());

        state.SetJoystickPortDevice (1, kpszJoystickPlayer1);

        Assert::IsTrue  (state.IsDirty());
        Assert::IsTrue  (state.RequiresReset());

        AssertSucceeded (reloaded.LoadFromMachine ("Apple3", defaults, state.BuildCurrentJson()));
        Assert::AreEqual (std::string (kpszJoystickPlayer1), reloaded.GetJoystickPortDevice (1));
        Assert::AreEqual (std::string(),                     reloaded.GetJoystickPortDevice (0));
    }


    TEST_METHOD (JoystickChoices_DefaultToPlayer1OnPortAAndPlayer2OnPortB)
    {
        std::vector<std::wstring>  choices = HardwarePage::MakeJoystickChoices();



        Assert::AreEqual ((size_t) 3,                  choices.size());
        Assert::AreEqual (std::wstring (L"None"),      choices[0]);
        Assert::AreEqual (std::wstring (L"Player 1"),  choices[1]);
        Assert::AreEqual (std::wstring (L"Player 2"),  choices[2]);
        Assert::AreEqual (1,                           HardwarePage::GetJoystickChoice ("", 0));
        Assert::AreEqual (2,                           HardwarePage::GetJoystickChoice ("", 1));
        Assert::AreEqual (0,                           HardwarePage::GetJoystickChoice (kpszJoystickNone, 0));
        Assert::AreEqual (std::string(),               HardwarePage::MakeJoystickDevice (2, 1));
        Assert::AreEqual (std::string (kpszJoystickPlayer1), HardwarePage::MakeJoystickDevice (1, 1));
        Assert::AreEqual (std::string (kpszJoystickNone),    HardwarePage::MakeJoystickDevice (0, 0));
    }


    TEST_METHOD (ProFileCard_MovesBetweenSlots)
    {
        SettingsPanelState  state;
        SettingsPanelState  reloaded;
        JsonValue           defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));
        std::wstring        error;



        AssertSucceeded (state.LoadFromMachine ("Apple3", defaults, defaults));

        AssertSucceeded (state.SetSlotCard (4, std::string(), error));
        Assert::IsFalse (state.HasProFileCard());

        AssertSucceeded (state.SetSlotCard (2, kpszApple3ProFileCardDevice, error));
        Assert::IsTrue  (state.HasProFileCard());
        Assert::IsTrue  (state.IsSlotFilled (2));
        Assert::IsFalse (state.IsSlotFilled (4));
        Assert::IsTrue  (state.RequiresReset());

        AssertSucceeded (reloaded.LoadFromMachine ("Apple3", defaults, state.BuildCurrentJson()));
        Assert::IsTrue  (reloaded.IsSlotFilled (2));
        Assert::IsFalse (reloaded.IsSlotFilled (4));
    }


    //  The card's drive can be the 10 MB one or none, which takes a reset.
    TEST_METHOD (ProFileCard_TakesEitherSizeOfDrive)
    {
        SettingsPanelState  state;
        SettingsPanelState  reloaded;
        JsonValue           defaults = Parse (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3));
        size_t              card     = 0;
        HRESULT             hr       = S_OK;
        auto                find     = [] (const SettingsPanelState & from)
        {
            return (size_t) (std::ranges::find (from.GetHardware(), kpszApple3ProFileCardDevice, &HardwareEntry::type) - from.GetHardware().begin());
        };



        AssertSucceeded  (state.LoadFromMachine ("Apple3", defaults, defaults));
        card = find (state);
        Assert::IsTrue   (card < state.GetHardware().size());
        Assert::AreEqual (std::string (kpszProFile5Device), state.GetHardware()[card].ports[0]);

        AssertSucceeded  (state.SetPortDrive (card, 0, kpszProFile10Device));
        Assert::IsTrue   (state.RequiresReset());

        hr = state.SetPortDrive (card, 0, kpszSider20Device);
        Assert::IsTrue   (FAILED (hr), L"not a drive the card takes");

        AssertSucceeded  (reloaded.LoadFromMachine ("Apple3", defaults, state.BuildCurrentJson()));
        Assert::AreEqual (std::string (kpszProFile10Device), reloaded.GetHardware()[find (reloaded)].ports[0]);

        AssertSucceeded  (state.SetPortDrive (card, 0, std::string()));
        AssertSucceeded  (reloaded.LoadFromMachine ("Apple3", defaults, state.BuildCurrentJson()));
        Assert::AreEqual (std::string(), reloaded.GetHardware()[find (reloaded)].ports[0]);
    }


    TEST_METHOD (PlacementChoices)
    {
        std::vector<std::wstring>  placements = HardwarePage::MakeProFileChoices();



        Assert::AreEqual ((size_t) 3,                       placements.size());
        Assert::AreEqual (std::wstring (L"On the computer"), placements[(size_t) SettingsProFilePlacement::OnComputer]);
        Assert::AreEqual (std::wstring (L"To the side"),     placements[(size_t) SettingsProFilePlacement::Side]);
        Assert::AreEqual (std::wstring (L"Hidden"),          placements[(size_t) SettingsProFilePlacement::Hidden]);
    }
};
