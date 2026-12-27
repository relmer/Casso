#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/CassoExplorerLinkDialog.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutesTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkWizardRoutesTests)
{
public:

    using Route   = LinkWizardRoute;
    using Medium  = LinkWizardMedium;
    using Missing = LinkWizardMissing;
    using Item    = LinkWizardItem;
    using Page    = LinkWizardPage;

    static constexpr AppleModel  kAllModels[] =
    {
        AppleModel::AppleII,
        AppleModel::AppleIIe,
        AppleModel::AppleIIc,
        AppleModel::AppleIIcPlus,
        AppleModel::AppleIIgs,
        AppleModel::Apple3,
    };

    static constexpr unsigned  kItemBits = 14;



    static LinkWizardChecklist MakeChecklist (AppleModel model)
    {
        LinkWizardChecklist  checklist;

        checklist.model = model;
        LinkWizardRoutes::ApplyModel (checklist);

        return checklist;
    }



    //  An //e with a Super Serial Card and a null-modem cable.
    static LinkWizardChecklist MakeSerialIIe()
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;

        return checklist;
    }



    //  Every checkable item set from the low bits of a number.
    static LinkWizardChecklist MakeFromBits (AppleModel model, unsigned bits)
    {
        LinkWizardChecklist  checklist = MakeChecklist (model);

        checklist.hasSuperSerialCard = (bits & (1u << 0))  != 0;
        checklist.hasBuiltInSerial   = checklist.hasBuiltInSerial || (bits & (1u << 1)) != 0;
        checklist.hasNullModemCable  = (bits & (1u << 2))  != 0;
        checklist.hasWifiModem       = (bits & (1u << 3))  != 0;
        checklist.hasAudioCable      = (bits & (1u << 4))  != 0;
        checklist.hasUthernet2       = (bits & (1u << 5))  != 0;
        checklist.hasUthernet        = (bits & (1u << 6))  != 0;
        checklist.hasAdtProDisk      = (bits & (1u << 7))  != 0;
        checklist.hasBlank525        = (bits & (1u << 8))  != 0;
        checklist.hasBlank35         = (bits & (1u << 9))  != 0;
        checklist.hasFloppyEmulator  = (bits & (1u << 10)) != 0;
        checklist.hasStorageCard     = (bits & (1u << 11)) != 0;
        checklist.hasDiskWriter      = (bits & (1u << 12)) != 0;
        checklist.hasSosDisk         = (bits & (1u << 13)) != 0;

        return checklist;
    }



    static bool HasRoute (const std::vector<Route> & routes, Route route)
    {
        return std::find (routes.begin(), routes.end(), route) != routes.end();
    }



    static LinkWizardConnectionFields MakeFields()
    {
        LinkWizardConnectionFields  fields;

        fields.comPorts     = { L"COM1", L"COM3" };
        fields.comPortIndex = 2;
        fields.address      = L"192.168.1.20:6502";
        fields.outputId     = L"out-id";
        fields.inputId      = L"in-id";
        fields.folder       = L"C:\\Disks";

        return fields;
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Built-in hardware
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (IsLocked_BuiltInSerial_IsLockedForTheModelsThatHaveIt)
    {
        Assert::IsFalse (LinkWizardRoutes::IsLocked (AppleModel::AppleII,      Item::BuiltInSerial));
        Assert::IsFalse (LinkWizardRoutes::IsLocked (AppleModel::AppleIIe,     Item::BuiltInSerial));
        Assert::IsTrue  (LinkWizardRoutes::IsLocked (AppleModel::AppleIIc,     Item::BuiltInSerial));
        Assert::IsTrue  (LinkWizardRoutes::IsLocked (AppleModel::AppleIIcPlus, Item::BuiltInSerial));
        Assert::IsTrue  (LinkWizardRoutes::IsLocked (AppleModel::AppleIIgs,    Item::BuiltInSerial));
        Assert::IsTrue  (LinkWizardRoutes::IsLocked (AppleModel::Apple3,       Item::BuiltInSerial));
    }



    TEST_METHOD (IsLocked_EveryOtherItem_IsNeverLocked)
    {
        for (AppleModel model : kAllModels)
        {
            for (Item item : { Item::SuperSerialCard, Item::NullModemCable, Item::WifiModem, Item::AudioCable, Item::Uthernet2, Item::Uthernet,
                               Item::AdtProDisk, Item::Blank525, Item::Blank35, Item::FloppyEmulator, Item::StorageCard, Item::DiskWriter, Item::SosDisk })
            {
                Assert::IsFalse (LinkWizardRoutes::IsLocked (model, item));
            }
        }
    }



    TEST_METHOD (IsHidden_SuperSerialCard_IsHiddenWhereThereAreNoSlotsOrTheModemPortIsTheSerialPort)
    {
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleII,      Item::SuperSerialCard));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe,     Item::SuperSerialCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc,     Item::SuperSerialCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIcPlus, Item::SuperSerialCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIgs,    Item::SuperSerialCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::Apple3,       Item::SuperSerialCard));
    }



    TEST_METHOD (IsHidden_BuiltInSerial_IsHiddenForTheAppleIIAndIIe)
    {
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleII,  Item::BuiltInSerial));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe, Item::BuiltInSerial));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc, Item::BuiltInSerial));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::Apple3,   Item::BuiltInSerial));
    }



    TEST_METHOD (IsHidden_AudioCable_IsHiddenWithoutACassettePort)
    {
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleII,      Item::AudioCable));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe,     Item::AudioCable));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc,     Item::AudioCable));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIcPlus, Item::AudioCable));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIgs,    Item::AudioCable));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::Apple3,       Item::AudioCable));
    }



    TEST_METHOD (IsHidden_UthernetCards_AreHiddenWhereTheModelTakesNoAppleIICard)
    {
        for (Item item : { Item::Uthernet2, Item::Uthernet })
        {
            Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleII,      item));
            Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe,     item));
            Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc,     item));
            Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIcPlus, item));
            Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIgs,    item));
            Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::Apple3,       item));
        }
    }



    TEST_METHOD (IsHidden_Blank35_IsHiddenForTheAppleIIAndApple3)
    {
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleII,      Item::Blank35));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::Apple3,       Item::Blank35));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe,     Item::Blank35));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc,     Item::Blank35));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIcPlus, Item::Blank35));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIgs,    Item::Blank35));
    }



    TEST_METHOD (IsHidden_SosDisk_IsShownOnlyForTheApple3)
    {
        for (AppleModel model : kAllModels)
        {
            Assert::AreEqual (model != AppleModel::Apple3, LinkWizardRoutes::IsHidden (model, Item::SosDisk));
        }
    }



    TEST_METHOD (IsHidden_StorageCard_IsHiddenOnTheModelsWithoutSlotsAndTheApple3)
    {
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleII,      Item::StorageCard));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIe,     Item::StorageCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIc,     Item::StorageCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::AppleIIcPlus, Item::StorageCard));
        Assert::IsFalse (LinkWizardRoutes::IsHidden (AppleModel::AppleIIgs,    Item::StorageCard));
        Assert::IsTrue  (LinkWizardRoutes::IsHidden (AppleModel::Apple3,       Item::StorageCard));
    }



    TEST_METHOD (IsHidden_Blank525AndTheTools_AreShownForEveryModel)
    {
        for (AppleModel model : kAllModels)
        {
            for (Item item : { Item::Blank525, Item::NullModemCable, Item::WifiModem, Item::AdtProDisk, Item::FloppyEmulator, Item::DiskWriter })
            {
                Assert::IsFalse (LinkWizardRoutes::IsHidden (model, item));
            }
        }
    }



    TEST_METHOD (ApplyModel_ChecksTheBuiltInSerialPortOfTheModelsThatHaveOne)
    {
        for (AppleModel model : { AppleModel::AppleIIc, AppleModel::AppleIIcPlus, AppleModel::AppleIIgs, AppleModel::Apple3 })
        {
            Assert::IsTrue (MakeChecklist (model).hasBuiltInSerial);
        }
    }



    TEST_METHOD (ApplyModel_LeavesTheBuiltInSerialPortUncheckedOnTheOthers)
    {
        Assert::IsFalse (MakeChecklist (AppleModel::AppleII).hasBuiltInSerial);
        Assert::IsFalse (MakeChecklist (AppleModel::AppleIIe).hasBuiltInSerial);
    }



    TEST_METHOD (IsPresent_HiddenItemChecked_DoesNotCount)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIc);

        checklist.hasSuperSerialCard = true;
        checklist.hasAudioCable      = true;

        Assert::IsFalse (LinkWizardRoutes::IsPresent (checklist, Item::SuperSerialCard));
        Assert::IsFalse (LinkWizardRoutes::IsPresent (checklist, Item::AudioCable));
    }



    TEST_METHOD (IsPresent_LockedItem_CountsEvenWhenTheFieldIsClear)
    {
        LinkWizardChecklist  checklist;

        checklist.model            = AppleModel::AppleIIgs;
        checklist.hasBuiltInSerial = false;

        Assert::IsTrue (LinkWizardRoutes::IsPresent (checklist, Item::BuiltInSerial));
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Medium
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (GetMedium_NothingChecked_IsNone)
    {
        for (AppleModel model : { AppleModel::AppleII, AppleModel::AppleIIe })
        {
            Assert::IsTrue (LinkWizardRoutes::GetMedium (MakeChecklist (model)) == Medium::None);
        }
    }



    TEST_METHOD (GetMedium_CableWithACard_IsTheSerialCable)
    {
        Assert::IsTrue (LinkWizardRoutes::GetMedium (MakeSerialIIe()) == Medium::SerialCable);
    }



    TEST_METHOD (GetMedium_CableWithoutASerialPort_IsNone)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasNullModemCable = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::None);
    }



    TEST_METHOD (GetMedium_CableOnABuiltInPort_IsTheSerialCable)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIc);

        checklist.hasNullModemCable = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::SerialCable);
    }



    TEST_METHOD (GetMedium_CableOnAHiddenBuiltInPort_IsNone)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasBuiltInSerial  = true;
        checklist.hasNullModemCable = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::None);
    }



    TEST_METHOD (GetMedium_SeveralConnections_IsTheSerialCableThenWifiThenUthernetIIThenUthernetThenAudio)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasWifiModem  = true;
        checklist.hasUthernet2  = true;
        checklist.hasUthernet   = true;
        checklist.hasAudioCable = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::SerialCable);

        checklist.hasNullModemCable = false;
        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::WifiModem);

        checklist.hasWifiModem = false;
        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::Uthernet2);

        checklist.hasUthernet2 = false;
        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::Uthernet);

        checklist.hasUthernet = false;
        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::AudioCable);

        checklist.hasAudioCable = false;
        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::None);
    }



    TEST_METHOD (GetAdtProMedium_WifiModemAlone_IsNone)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasWifiModem = true;

        Assert::IsTrue (LinkWizardRoutes::GetAdtProMedium (checklist) == Medium::None);
    }



    TEST_METHOD (GetAdtProMedium_WifiModemWithUthernetII_IsTheUthernetII)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasWifiModem = true;
        checklist.hasUthernet2 = true;

        Assert::IsTrue (LinkWizardRoutes::GetAdtProMedium (checklist) == Medium::Uthernet2);
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Routes
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (GetRoutes_EverythingChecked_ListsTheFourRoutesInOrder)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasFloppyEmulator = true;
        checklist.hasDiskWriter     = true;
        checklist.hasAdtProDisk     = true;
        checklist.hasBlank525       = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::SaveToDevice, Route::SaveForDiskWriter, Route::AdtPro, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_FloppyEmulatorAndAConnection_IsSaveToDeviceWithoutABlankDisk)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasFloppyEmulator = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::SaveToDevice });
    }



    TEST_METHOD (GetRoutes_StorageCardAndAConnection_IsSaveToDeviceWithoutABlankDisk)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasStorageCard = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::SaveToDevice });
    }



    TEST_METHOD (GetRoutes_DiskWriterWithADiskTheModelReads_IsSaveForDiskWriter)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasDiskWriter = true;
        checklist.hasBlank525   = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::SaveForDiskWriter, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_DiskWriterWithoutABlankDisk_IsNotAllowed)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasDiskWriter = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
    }



    TEST_METHOD (GetRoutes_DiskWriterWithOnlyA35DiskOnAnAppleII_IsNotAllowed)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleII);

        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;
        checklist.hasDiskWriter      = true;
        checklist.hasBlank35         = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
    }



    TEST_METHOD (GetRoutes_AdtProDiskWithASerialCable_IsAdtProAndBootstrap)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::AdtPro, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_AdtProDiskWithAnUthernetII_IsAdtProAlone)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasUthernet2  = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::AdtPro });
    }



    TEST_METHOD (GetRoutes_AdtProDiskWithAWifiModemAlone_IsBootstrapOnly)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasSuperSerialCard = true;
        checklist.hasWifiModem       = true;
        checklist.hasAdtProDisk      = true;
        checklist.hasBlank525        = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_AdtProDiskWithAWifiModemAndAnUthernetII_AllowsAdtPro)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasSuperSerialCard = true;
        checklist.hasWifiModem       = true;
        checklist.hasUthernet2       = true;
        checklist.hasAdtProDisk      = true;
        checklist.hasBlank525        = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::AdtPro, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_AnAudioCable_AllowsBootstrapOnAnAppleIIe)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasAudioCable = true;
        checklist.hasBlank525   = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_AnUthernetIIAlone_DoesNotAllowBootstrap)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasUthernet2 = true;
        checklist.hasBlank525  = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
    }



    TEST_METHOD (GetRoutes_UthernetIIWithASerialCable_AllowsBootstrap)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasUthernet2 = true;
        checklist.hasBlank525  = true;

        Assert::IsTrue (HasRoute (LinkWizardRoutes::GetRoutes (checklist), Route::Bootstrap));
    }



    TEST_METHOD (GetRoutes_NoConnection_AllowsNoRoute)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasFloppyEmulator = true;
        checklist.hasDiskWriter     = true;
        checklist.hasAdtProDisk     = true;
        checklist.hasBlank525       = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
    }



    TEST_METHOD (GetRoutes_Apple3_HasNoBootstrapRoute)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::Apple3);

        checklist.hasNullModemCable = true;
        checklist.hasSosDisk        = true;
        checklist.hasBlank525       = true;
        checklist.hasAdtProDisk     = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::AdtPro });
    }



    TEST_METHOD (GetRoutes_Apple3WithoutItsSosDisk_AllowsNoRoute)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::Apple3);

        checklist.hasNullModemCable = true;
        checklist.hasBlank525       = true;
        checklist.hasAdtProDisk     = true;
        checklist.hasFloppyEmulator = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
    }



    TEST_METHOD (GetRoutes_Apple3WithASosDiskAndAFloppyEmulator_IsSaveToDevice)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::Apple3);

        checklist.hasNullModemCable = true;
        checklist.hasSosDisk        = true;
        checklist.hasFloppyEmulator = true;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::SaveToDevice });
    }



    TEST_METHOD (GetRoutes_EveryChecklistWithoutAConnection_AllowsNoRoute)
    {
        size_t  withoutConnection = 0;

        for (AppleModel model : kAllModels)
        {
            for (unsigned bits = 0; bits < (1u << kItemBits); bits++)
            {
                LinkWizardChecklist  checklist = MakeFromBits (model, bits);

                if (LinkWizardRoutes::GetMedium (checklist) == Medium::None)
                {
                    withoutConnection++;
                    Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist).empty());
                }
            }
        }

        Assert::IsTrue (withoutConnection > 0, L"the sweep had no checklist without a connection");
    }



    TEST_METHOD (GetRoutes_NoRouteRequiresAnUncheckedItem_ForEveryChecklist)
    {
        size_t  routesSeen = 0;

        for (AppleModel model : kAllModels)
        {
            for (unsigned bits = 0; bits < (1u << kItemBits); bits++)
            {
                LinkWizardChecklist  checklist = MakeFromBits (model, bits);
                std::vector<Route>   routes    = LinkWizardRoutes::GetRoutes (checklist);
                bool                 hasDisk   = LinkWizardRoutes::IsPresent (checklist, Item::Blank525) || LinkWizardRoutes::IsPresent (checklist, Item::Blank35);

                for (Route route : routes)
                {
                    routesSeen++;

                    if (model == AppleModel::Apple3)
                    {
                        Assert::IsTrue (LinkWizardRoutes::IsPresent (checklist, Item::SosDisk));
                        Assert::IsTrue (route != Route::Bootstrap);
                    }

                    switch (route)
                    {
                        case Route::SaveToDevice:
                            Assert::IsTrue (LinkWizardRoutes::IsPresent (checklist, Item::FloppyEmulator)
                                         || LinkWizardRoutes::IsPresent (checklist, Item::StorageCard));
                            break;

                        case Route::SaveForDiskWriter:
                            Assert::IsTrue (LinkWizardRoutes::IsPresent (checklist, Item::DiskWriter));
                            Assert::IsTrue (hasDisk);
                            break;

                        case Route::AdtPro:
                            Assert::IsTrue (LinkWizardRoutes::IsPresent (checklist, Item::AdtProDisk));
                            Assert::IsTrue (LinkWizardRoutes::GetAdtProMedium (checklist) != Medium::None);
                            Assert::IsTrue (hasDisk);
                            break;

                        case Route::Bootstrap:
                            Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) != Medium::None);
                            Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) != Medium::Uthernet2);
                            Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) != Medium::Uthernet);
                            Assert::IsTrue (hasDisk);
                            break;
                    }
                }
            }
        }

        Assert::IsTrue (routesSeen > 0, L"the sweep found no checklist with a route");
    }



    //  The one exception to LinkWizardRoute's order: the one-time setup ahead
    //  of ADTPro on a //c's port 1, swept on both ports.
    TEST_METHOD (GetRoutes_RoutesAreInFirstMatchOrderWithoutRepeats_ForEveryChecklist)
    {
        size_t  swapped = 0;

        for (AppleModel model : kAllModels)
        {
            for (int port = LinkWizardChecklist::kMinIIcPort; port <= LinkWizardChecklist::kMaxIIcPort; port++)
            {
                for (unsigned bits = 0; bits < (1u << kItemBits); bits++)
                {
                    LinkWizardChecklist  checklist = MakeFromBits (model, bits);
                    std::vector<Route>   routes;

                    checklist.iicPort = port;
                    routes            = LinkWizardRoutes::GetRoutes (checklist);

                    if (LinkWizardRoutes::PrefersSetupOverAdtPro (checklist) && HasRoute (routes, Route::AdtPro))
                    {
                        Assert::IsTrue (std::find (routes.begin(), routes.end(), Route::Bootstrap) < std::find (routes.begin(), routes.end(), Route::AdtPro));
                        std::iter_swap (std::find (routes.begin(), routes.end(), Route::Bootstrap), std::find (routes.begin(), routes.end(), Route::AdtPro));
                        swapped++;
                    }

                    Assert::IsTrue (std::is_sorted (routes.begin(), routes.end()));
                    Assert::IsTrue (std::adjacent_find (routes.begin(), routes.end()) == routes.end());
                }
            }
        }

        Assert::IsTrue (swapped > 0, L"the sweep found no //c port 1 checklist with both routes");
    }



    TEST_METHOD (PrefersSetupOverAdtPro_IsTrueOnlyForASerialCableOnAnApple2cPort1)
    {
        LinkWizardChecklist  checklist;

        Assert::IsTrue  (LinkWizardRoutes::PrefersSetupOverAdtPro (MakeAdtProIIc (AppleModel::AppleIIc,     LinkWizardChecklist::kMinIIcPort)));
        Assert::IsFalse (LinkWizardRoutes::PrefersSetupOverAdtPro (MakeAdtProIIc (AppleModel::AppleIIc,     LinkWizardChecklist::kMaxIIcPort)), L"port 2");
        Assert::IsFalse (LinkWizardRoutes::PrefersSetupOverAdtPro (MakeAdtProIIc (AppleModel::AppleIIcPlus, LinkWizardChecklist::kMinIIcPort)), L"the //c Plus");

        checklist               = MakeSerialIIe();
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        checklist.iicPort       = LinkWizardChecklist::kMinIIcPort;
        Assert::IsFalse (LinkWizardRoutes::PrefersSetupOverAdtPro (checklist), L"the //e");

        checklist               = MakeChecklist (AppleModel::AppleIIc);
        checklist.hasWifiModem  = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        checklist.iicPort       = LinkWizardChecklist::kMinIIcPort;
        Assert::IsFalse (LinkWizardRoutes::PrefersSetupOverAdtPro (checklist), L"a Wi-Fi modem");
    }



    //  A //c with a null-modem cable on `port`, ADTPro's disk and a blank disk.
    static LinkWizardChecklist MakeAdtProIIc (AppleModel model, int port)
    {
        LinkWizardChecklist  checklist = MakeChecklist (model);

        checklist.hasNullModemCable = true;
        checklist.hasAdtProDisk     = true;
        checklist.hasBlank525       = true;
        checklist.iicPort           = port;

        return checklist;
    }



    TEST_METHOD (GetRoutes_Apple2cPort1WithAdtPro_ListsTheSetupFirst)
    {
        Assert::IsTrue (LinkWizardRoutes::GetRoutes (MakeAdtProIIc (AppleModel::AppleIIc, LinkWizardChecklist::kMinIIcPort)) == std::vector<Route> { Route::Bootstrap, Route::AdtPro });
    }



    TEST_METHOD (GetRoutes_Apple2cPort2WithAdtPro_ListsAdtProFirst)
    {
        Assert::IsTrue (LinkWizardRoutes::GetRoutes (MakeAdtProIIc (AppleModel::AppleIIc, LinkWizardChecklist::kMaxIIcPort)) == std::vector<Route> { Route::AdtPro, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_Apple2cPlusPort1WithAdtPro_ListsAdtProFirst)
    {
        Assert::IsTrue (LinkWizardRoutes::GetRoutes (MakeAdtProIIc (AppleModel::AppleIIcPlus, LinkWizardChecklist::kMinIIcPort)) == std::vector<Route> { Route::AdtPro, Route::Bootstrap });
    }



    TEST_METHOD (GetRoutes_Apple2eWithAdtPro_ListsAdtProFirst)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        checklist.iicPort       = LinkWizardChecklist::kMinIIcPort;

        Assert::IsTrue (LinkWizardRoutes::GetRoutes (checklist) == std::vector<Route> { Route::AdtPro, Route::Bootstrap });
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Missing
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (GetMissing_ARouteIsAllowed_IsEmpty)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();

        checklist.hasBlank525 = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist).empty());
    }



    TEST_METHOD (GetMissing_NothingChecked_ListsAConnectionADeviceAndADisk)
    {
        std::vector<Missing>  missingItems = { Missing::Connection, Missing::ImageDevice, Missing::DiskForModel };

        Assert::IsTrue (LinkWizardRoutes::GetMissing (MakeChecklist (AppleModel::AppleIIe)) == missingItems);
    }



    TEST_METHOD (GetMissing_AnUthernetIIAlone_ListsTheAdtProDiskADeviceAndADisk)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::AppleIIe);
        std::vector<Missing>  missingItems = { Missing::AdtProDisk, Missing::ImageDevice, Missing::DiskForModel };

        checklist.hasUthernet2 = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_AnUthernetIIWithAnAdtProDisk_ListsOnlyTheDisk)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::AppleIIe);
        std::vector<Missing>  missingItems = { Missing::DiskForModel };

        checklist.hasUthernet2  = true;
        checklist.hasAdtProDisk = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_AnUthernetIIWithADisk_ListsTheAdtProDiskAndADevice)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::AppleIIe);
        std::vector<Missing>  missingItems = { Missing::AdtProDisk, Missing::ImageDevice };

        checklist.hasUthernet2 = true;
        checklist.hasBlank525  = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_OnlyDisksTheModelDoesNotRead_ListsTheDiskForTheModel)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::AppleII);
        std::vector<Missing>  missingItems = { Missing::DiskForModel };

        checklist.hasSuperSerialCard = true;
        checklist.hasNullModemCable  = true;
        checklist.hasBlank35         = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_Apple3WithoutItsSosDisk_ListsTheSosDisk)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::Apple3);
        std::vector<Missing>  missingItems = { Missing::AdtProDisk, Missing::ImageDevice, Missing::SosDisk };

        checklist.hasNullModemCable = true;
        checklist.hasBlank525       = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_AFloppyEmulatorWithoutAConnection_ListsOnlyTheConnection)
    {
        LinkWizardChecklist   checklist    = MakeChecklist (AppleModel::AppleIIe);
        std::vector<Missing>  missingItems = { Missing::Connection };

        checklist.hasFloppyEmulator = true;

        Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist) == missingItems);
    }



    TEST_METHOD (GetMissing_IsEmptyExactlyWhenARouteIsAllowed_ForEveryChecklist)
    {
        size_t  withoutRoute = 0;
        size_t  withRoute    = 0;

        for (AppleModel model : kAllModels)
        {
            for (unsigned bits = 0; bits < (1u << kItemBits); bits++)
            {
                LinkWizardChecklist  checklist = MakeFromBits (model, bits);

                if (LinkWizardRoutes::GetRoutes (checklist).empty())
                {
                    withoutRoute++;
                    Assert::IsFalse (LinkWizardRoutes::GetMissing (checklist).empty());
                }
                else
                {
                    withRoute++;
                    Assert::IsTrue (LinkWizardRoutes::GetMissing (checklist).empty());
                }
            }
        }

        Assert::IsTrue (withoutRoute > 0, L"the sweep had no checklist without a route");
        Assert::IsTrue (withRoute > 0,    L"the sweep had no checklist with a route");
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Disk size and kind
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (GetDiskSize_AppleIIcPlusWithOnly35Disks_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIcPlus);

        checklist.hasBlank35 = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveForDiskWriter) == LinkDiskChoices::Size::Disk35);
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::AdtPro)            == LinkDiskChoices::Size::Disk35);
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::Bootstrap)         == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (GetDiskSize_Both525And35Disks_Is140K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIgs);

        checklist.hasBlank35  = true;
        checklist.hasBlank525 = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::Bootstrap) == LinkDiskChoices::Size::Disk525);
    }



    TEST_METHOD (GetDiskSize_Only525Disks_Is140K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIgs);

        checklist.hasBlank525 = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::Bootstrap) == LinkDiskChoices::Size::Disk525);
    }



    TEST_METHOD (GetDiskSize_AppleIIeWithOnly35Disks_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasBlank35 = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveForDiskWriter) == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (GetDiskSize_A35DiskOnAnAppleII_IsIgnoredAndIs140K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleII);

        checklist.hasBlank35 = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveForDiskWriter) == LinkDiskChoices::Size::Disk525);
    }



    TEST_METHOD (GetDiskSize_Apple3_Is140KOnEveryRoute)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::Apple3);

        checklist.hasBlank35 = true;

        for (Route route : { Route::SaveToDevice, Route::SaveForDiskWriter, Route::AdtPro, Route::Bootstrap })
        {
            Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, route) == LinkDiskChoices::Size::Disk525);
        }
    }



    TEST_METHOD (GetDiskSize_FloppyEmulatorOnAnAppleIIgs_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIgs);

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (GetDiskSize_FloppyEmulatorOnAnAppleIIcPlus_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIcPlus);

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (GetDiskSize_FloppyEmulatorOnTheOtherModels_Is140K)
    {
        for (AppleModel model : { AppleModel::AppleII, AppleModel::AppleIIe, AppleModel::AppleIIc, AppleModel::Apple3 })
        {
            LinkWizardChecklist  checklist = MakeChecklist (model);

            checklist.hasBlank35 = true;

            Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk525);
        }
    }



    TEST_METHOD (GetDiskSize_StorageCardAloneOnAnAppleIIe_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasStorageCard = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (GetDiskSize_FloppyEmulatorAndStorageCardOnAnAppleIIe_Is140K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasFloppyEmulator = true;
        checklist.hasStorageCard    = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk525);
    }



    TEST_METHOD (GetDiskSize_StorageCardOnAnAppleIIgs_Is800K)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIgs);

        checklist.hasStorageCard = true;

        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, Route::SaveToDevice) == LinkDiskChoices::Size::Disk35);
    }



    TEST_METHOD (UsesStorageCard_IsTrueOnlyWithoutAFloppyEmulator)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        Assert::IsFalse (LinkWizardRoutes::UsesStorageCard (checklist));

        checklist.hasStorageCard = true;
        Assert::IsTrue (LinkWizardRoutes::UsesStorageCard (checklist));

        checklist.hasFloppyEmulator = true;
        Assert::IsFalse (LinkWizardRoutes::UsesStorageCard (checklist));
    }



    TEST_METHOD (GetDiskKind_Apple3_IsTheSosDisk)
    {
        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (MakeChecklist (AppleModel::Apple3)) == LinkDiskChoices::Kind::Apple3Boot);
    }



    TEST_METHOD (GetDiskKind_EveryOtherModel_IsTheAppleIIBootDisk)
    {
        for (AppleModel model : { AppleModel::AppleII, AppleModel::AppleIIe, AppleModel::AppleIIc, AppleModel::AppleIIcPlus, AppleModel::AppleIIgs })
        {
            Assert::IsTrue (LinkWizardRoutes::GetDiskKind (MakeChecklist (model)) == LinkDiskChoices::Kind::AppleIIBoot);
        }
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Steps and pages
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (GetPageSequence_SaveRoutes_AreSaveBootFinish)
    {
        std::vector<Page>  pages    = { Page::Save, Page::Boot, Page::Finish };

        Assert::IsTrue (LinkWizardRoutes::GetPageSequence (Route::SaveToDevice)      == pages);
        Assert::IsTrue (LinkWizardRoutes::GetPageSequence (Route::SaveForDiskWriter) == pages);
    }



    TEST_METHOD (GetPageSequence_AdtPro_IsAdtProBootFinish)
    {
        std::vector<Page>  pages    = { Page::AdtPro, Page::Boot, Page::Finish };

        Assert::IsTrue (LinkWizardRoutes::GetPageSequence (Route::AdtPro) == pages);
    }



    TEST_METHOD (GetPageSequence_Bootstrap_IsSetupWriteBootFinish)
    {
        std::vector<Page>  pages    = { Page::Setup, Page::Write, Page::Boot, Page::Finish };

        Assert::IsTrue (LinkWizardRoutes::GetPageSequence (Route::Bootstrap) == pages);
    }



    TEST_METHOD (GetSteps_EveryRoute_StartsWithTheCommonSteps)
    {
        std::vector<std::wstring>  common = { L"Get started", L"What you have", L"Connection", L"How to connect" };

        for (Route route : { Route::SaveToDevice, Route::SaveForDiskWriter, Route::AdtPro, Route::Bootstrap })
        {
            std::vector<std::wstring>  steps = LinkWizardRoutes::GetSteps (route);

            Assert::IsTrue (steps.size() > common.size());
            Assert::IsTrue (std::equal (common.begin(), common.end(), steps.begin()));
        }
    }



    TEST_METHOD (GetSteps_EveryRoute_HasOneStepForEachPageAfterTheRoutePage)
    {
        size_t  commonSteps = 4;

        for (Route route : { Route::SaveToDevice, Route::SaveForDiskWriter, Route::AdtPro, Route::Bootstrap })
        {
            Assert::AreEqual (commonSteps + LinkWizardRoutes::GetPageSequence (route).size(), LinkWizardRoutes::GetSteps (route).size());
        }
    }



    TEST_METHOD (GetSteps_Bootstrap_ListsStartWriteBootAndDone)
    {
        std::vector<std::wstring>  steps = LinkWizardRoutes::GetSteps (Route::Bootstrap);

        Assert::AreEqual ((size_t) 8, steps.size());
        Assert::AreEqual (std::wstring (L"Start CassoLink"), steps[4]);
        Assert::AreEqual (std::wstring (L"Write the disk"),  steps[5]);
        Assert::AreEqual (std::wstring (L"Boot the disk"),   steps[6]);
        Assert::AreEqual (std::wstring (L"Done"),            steps[7]);
    }



    TEST_METHOD (GetSteps_EveryLabel_IsInSentenceCase)
    {
        for (Route route : { Route::SaveToDevice, Route::SaveForDiskWriter, Route::AdtPro, Route::Bootstrap })
        {
            for (const std::wstring & label : LinkWizardRoutes::GetSteps (route))
            {
                bool  hasProperNoun = label.find (L"CassoLink") != std::wstring::npos || label.find (L"ADTPro") != std::wstring::npos;

                Assert::IsFalse (label.empty());

                for (size_t i = 1; i < label.size(); i++)
                {
                    bool  isWordStart = label[i - 1] == L' ';
                    bool  isUpper     = label[i] >= L'A' && label[i] <= L'Z';

                    Assert::IsFalse (isWordStart && isUpper && !hasProperNoun);
                }
            }
        }
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Settings
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (ConnectionFields_DefaultSpeed_Is115200)
    {
        Assert::AreEqual ((DWORD) 115200, CassoExplorerLinkChoices::kSpeeds[LinkWizardConnectionFields::kDefaultSpeedIndex]);
    }



    TEST_METHOD (MakeSettings_SerialCable_IsASerialLinkOnTheChosenPort)
    {
        CassoLinkSettings  settings = LinkWizardRoutes::MakeSettings (MakeSerialIIe(), MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::Serial);
        Assert::AreEqual (std::string ("COM3"), settings.port);
        Assert::AreEqual ((DWORD) 115200, settings.baud);
        Assert::AreEqual (CassoLinkSettings::MakeName (settings), settings.name);
    }



    TEST_METHOD (MakeSettings_Apple3AboveItsFastestSpeed_Is115200)
    {
        LinkWizardChecklist         checklist = MakeChecklist (AppleModel::Apple3);
        LinkWizardConnectionFields  fields    = MakeFields();

        checklist.hasNullModemCable = true;

        fields.speedIndex = CassoExplorerLinkChoices::GetSpeedIndex (115200);
        Assert::AreEqual ((DWORD) 115200, LinkWizardRoutes::MakeSettings (checklist, fields).baud);

        fields.speedIndex = CassoExplorerLinkChoices::GetSpeedIndex (9600);
        Assert::AreEqual ((DWORD) 9600, LinkWizardRoutes::MakeSettings (checklist, fields).baud);
    }



    TEST_METHOD (GetSpeedIndex_Apple3AboveItsFastestSpeed_Is115200)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::Apple3);
        int                  index115k = CassoExplorerLinkChoices::GetSpeedIndex (115200);
        int                  index9600 = CassoExplorerLinkChoices::GetSpeedIndex (9600);

        Assert::AreEqual (index115k, LinkWizardRoutes::GetSpeedIndex (checklist, index115k));
        Assert::AreEqual (index9600, LinkWizardRoutes::GetSpeedIndex (checklist, index9600));
        Assert::AreEqual (index115k, LinkWizardRoutes::GetSpeedIndex (MakeChecklist (AppleModel::AppleIIe), index115k));
    }



    TEST_METHOD (MakeSettings_AnyPort_SearchesThePorts)
    {
        LinkWizardConnectionFields  fields = MakeFields();
        CassoLinkSettings           settings;

        fields.comPortIndex = 0;
        settings            = LinkWizardRoutes::MakeSettings (MakeSerialIIe(), fields);

        Assert::IsTrue (settings.port.empty());
    }



    TEST_METHOD (MakeSettings_WifiModem_ListensOnTheModemPort)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);
        CassoLinkSettings    settings;

        checklist.hasSuperSerialCard = true;
        checklist.hasWifiModem       = true;
        settings                     = LinkWizardRoutes::MakeSettings (checklist, MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::WifiModem);
        Assert::AreEqual (std::string ("0.0.0.0:6400"), settings.address);
    }



    TEST_METHOD (MakeSettings_AudioCable_IsACassetteLinkWithTheChosenDevices)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);
        CassoLinkSettings    settings;

        checklist.hasAudioCable = true;
        settings                = LinkWizardRoutes::MakeSettings (checklist, MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::Cassette);
        Assert::AreEqual (std::wstring (L"out-id"), settings.cassetteAudio.output);
        Assert::AreEqual (std::wstring (L"in-id"),  settings.cassetteAudio.input);
    }



    TEST_METHOD (MakeSettings_UthernetII_IsAnUthernetLinkAtTheAddress)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);
        CassoLinkSettings    settings;

        checklist.hasUthernet2 = true;
        settings               = LinkWizardRoutes::MakeSettings (checklist, MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::Uthernet);
        Assert::AreEqual (std::string ("192.168.1.20:6502"), settings.address);
        Assert::AreEqual (std::string ("Uthernet II at 192.168.1.20:6502"), settings.name);
    }



    TEST_METHOD (MakeSettings_UthernetII_WithDhcp_HasNoAddress)
    {
        LinkWizardChecklist         checklist = MakeChecklist (AppleModel::AppleIIe);
        LinkWizardConnectionFields  fields    = MakeFields();
        CassoLinkSettings           settings;

        checklist.hasUthernet2  = true;
        checklist.hasAdtProDisk = true;
        fields.isDhcp           = true;
        settings                = LinkWizardRoutes::MakeSettings (checklist, fields);

        Assert::IsTrue (settings.transport == LinkTransport::Uthernet);
        Assert::IsTrue (settings.address.empty());
        Assert::IsTrue (LinkWizardRoutes::MakeAdtProSettings (checklist, fields).address.empty());

        fields.isDhcp = false;
        Assert::AreEqual (std::string ("192.168.1.20:6502"), LinkWizardRoutes::MakeSettings (checklist, fields).address);
    }



    TEST_METHOD (MakeSettings_Uthernet_WithDhcp_IsASearchWithNoAddress)
    {
        LinkWizardChecklist         checklist = MakeChecklist (AppleModel::AppleIIe);
        LinkWizardConnectionFields  fields    = MakeFields();
        CassoLinkSettings           settings;

        checklist.hasUthernet = true;
        fields.isDhcp         = true;
        settings              = LinkWizardRoutes::MakeSettings (checklist, fields);

        Assert::IsTrue (settings.transport == LinkTransport::Udp);
        Assert::IsTrue (settings.address.empty());
        Assert::IsTrue (settings.IsSearch());

        fields.isDhcp = false;
        Assert::AreEqual (std::string ("192.168.1.20:6502"), LinkWizardRoutes::MakeSettings (checklist, fields).address);
    }



    TEST_METHOD (UsesDhcp_WithNoChoice_IsTrueOnlyWithNoAddress)
    {
        LinkWizardConnectionFields  fields;

        Assert::IsTrue (fields.UsesDhcp());

        fields.address = L"192.168.1.20:6502";
        Assert::IsFalse (fields.UsesDhcp());
    }



    TEST_METHOD (MakeSettings_Uthernet_IsAUdpLinkAtTheAddress)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);
        CassoLinkSettings    settings;

        checklist.hasUthernet = true;
        settings              = LinkWizardRoutes::MakeSettings (checklist, MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::Udp);
        Assert::AreEqual (std::string ("192.168.1.20:6502"), settings.address);
    }



    TEST_METHOD (MakeSettings_NoConnection_IsDefaultSettings)
    {
        Assert::IsTrue (LinkWizardRoutes::MakeSettings (MakeChecklist (AppleModel::AppleIIe), MakeFields()) == CassoLinkSettings());
    }



    TEST_METHOD (MakeAdtProSettings_SerialCable_IsAnAdtProServerOnTheComPort)
    {
        CassoLinkSettings  settings = LinkWizardRoutes::MakeAdtProSettings (MakeSerialIIe(), MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::AdtProServer);
        Assert::AreEqual (std::string ("COM3"), settings.port);
        Assert::AreEqual ((DWORD) 115200, settings.baud);
        Assert::IsTrue   (settings.IsComPort());
        Assert::IsTrue   (settings.name != LinkWizardRoutes::MakeSettings (MakeSerialIIe(), MakeFields()).name, L"a separate connection from the link after boot");
    }



    TEST_METHOD (MakeAdtProSettings_SerialCableOnAIIgs_Is115200)
    {
        LinkWizardChecklist  checklist = MakeSerialIIe();
        CassoLinkSettings    settings;

        checklist.model = AppleModel::AppleIIgs;
        LinkWizardRoutes::ApplyModel (checklist);
        settings = LinkWizardRoutes::MakeAdtProSettings (checklist, MakeFields());

        Assert::IsTrue   (settings.transport == LinkTransport::AdtProServer);
        Assert::AreEqual (LinkWizardRoutes::kAdtProHighBaud, settings.baud);
    }



    TEST_METHOD (MakeAdtProSettings_SerialAnyWithOneComPort_UsesThatPort)
    {
        LinkWizardConnectionFields  fields = MakeFields();

        fields.comPorts     = { L"COM7" };
        fields.comPortIndex = 0;

        Assert::AreEqual (std::string ("COM7"), LinkWizardRoutes::MakeAdtProSettings (MakeSerialIIe(), fields).port);
        Assert::IsTrue   (LinkWizardRoutes::HasAdtProPort (MakeSerialIIe(), fields));
    }



    TEST_METHOD (MakeAdtProSettings_SerialAnyWithTwoComPorts_HasNoPort)
    {
        LinkWizardConnectionFields  fields = MakeFields();

        fields.comPortIndex = 0;

        Assert::IsTrue  (LinkWizardRoutes::MakeAdtProSettings (MakeSerialIIe(), fields).port.empty());
        Assert::IsFalse (LinkWizardRoutes::HasAdtProPort (MakeSerialIIe(), fields));
    }



    TEST_METHOD (MakeAdtProSettings_SerialAnyWithNoComPorts_HasNoPort)
    {
        LinkWizardConnectionFields  fields = MakeFields();

        fields.comPorts.clear();
        fields.comPortIndex = 0;

        Assert::IsFalse (LinkWizardRoutes::HasAdtProPort (MakeSerialIIe(), fields));
    }



    TEST_METHOD (HasAdtProPort_ChosenPortOrAnotherMedium_IsTrue)
    {
        LinkWizardConnectionFields  fields    = MakeFields();
        LinkWizardChecklist         checklist = MakeChecklist (AppleModel::AppleIIe);

        Assert::IsTrue (LinkWizardRoutes::HasAdtProPort (MakeSerialIIe(), fields), L"a chosen port");

        fields.comPortIndex = 0;
        checklist.hasAudioCable = true;
        Assert::IsTrue (LinkWizardRoutes::HasAdtProPort (checklist, fields), L"an audio cable has no port");
    }



    TEST_METHOD (MakeAdtProSettings_AudioCable_IsTheSameAsMakeSettings)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasAudioCable = true;

        Assert::IsTrue (LinkWizardRoutes::MakeAdtProSettings (checklist, MakeFields()).transport == LinkTransport::Cassette);
        Assert::IsTrue (LinkWizardRoutes::MakeAdtProSettings (checklist, MakeFields()) == LinkWizardRoutes::MakeSettings (checklist, MakeFields()));
    }



    TEST_METHOD (GetMedium_WifiModemWithoutASerialPort_IsNone)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasWifiModem = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::None);
    }



    TEST_METHOD (GetMedium_WifiModemOnABuiltInPort_IsTheWifiModem)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIc);

        checklist.hasWifiModem = true;

        Assert::IsTrue (LinkWizardRoutes::GetMedium (checklist) == Medium::WifiModem);
    }



    TEST_METHOD (MakeAdtProSettings_Ethernet_IsAnAdtProServerOnEthernet)
    {
        for (int card = 0; card < 2; card++)
        {
            LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);
            CassoLinkSettings    settings;

            checklist.hasUthernet2 = card == 0;
            checklist.hasUthernet  = card == 1;
            settings               = LinkWizardRoutes::MakeAdtProSettings (checklist, MakeFields());

            Assert::IsTrue   (settings.transport == LinkTransport::AdtProUdp);
            Assert::IsTrue   (settings.address.empty(), L"no Apple address needed");
        }
    }



    TEST_METHOD (MakeAdtProSettings_WifiModemAlone_IsDefaultSettings)
    {
        LinkWizardChecklist  checklist = MakeChecklist (AppleModel::AppleIIe);

        checklist.hasWifiModem = true;

        Assert::IsTrue (LinkWizardRoutes::MakeAdtProSettings (checklist, MakeFields()) == CassoLinkSettings());
    }



    ////////////////////////////////////////////////////////////////////////////
    //  Bootstrap choices
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (MakeBootstrapChoices_SuperSerialCardInASlot_UsesThatSlot)
    {
        LinkWizardChecklist   checklist = MakeSerialIIe();
        LinkBootstrapChoices  choices;

        checklist.sscSlot = 5;
        choices           = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::SuperSerialCard);
        Assert::AreEqual (5, choices.slot);
    }



    TEST_METHOD (MakeBootstrapChoices_AppleIIcAndIIcPlus_UseSerialPort2)
    {
        for (AppleModel model : { AppleModel::AppleIIc, AppleModel::AppleIIcPlus })
        {
            LinkWizardChecklist   checklist = MakeChecklist (model);
            LinkBootstrapChoices  choices;

            checklist.hasNullModemCable = true;
            choices                     = LinkWizardRoutes::MakeBootstrapChoices (checklist);

            Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::AppleIIcSerial);
            Assert::AreEqual (2, choices.iicPort);
        }
    }



    TEST_METHOD (MakeBootstrapChoices_AppleIIcOnPort1_UsesPort1)
    {
        for (AppleModel model : { AppleModel::AppleIIc, AppleModel::AppleIIcPlus })
        {
            LinkWizardChecklist   checklist = MakeChecklist (model);
            LinkBootstrapChoices  choices;

            checklist.hasNullModemCable = true;
            checklist.iicPort           = 1;
            choices                     = LinkWizardRoutes::MakeBootstrapChoices (checklist);

            Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::AppleIIcSerial);
            Assert::AreEqual (1, choices.iicPort);
        }
    }



    TEST_METHOD (MakeBootstrapChoices_AppleIIgs_UsesTheModemPort)
    {
        LinkWizardChecklist   checklist = MakeChecklist (AppleModel::AppleIIgs);
        LinkBootstrapChoices  choices;

        checklist.hasNullModemCable = true;
        checklist.hasBlank35        = true;
        choices                     = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue (choices.port == LinkBootstrapChoices::Port::AppleIIgsModem);
        Assert::IsTrue (HasRoute (LinkWizardRoutes::GetRoutes (checklist), Route::Bootstrap));
    }



    TEST_METHOD (BootstrapSteps_AppleIIgsModemPort_AreIn2AndCtrlA14B)
    {
        LinkBootstrapChoices                   choices;
        std::vector<LinkBootstrapSteps::Step>  steps;

        choices.port = LinkBootstrapChoices::Port::AppleIIgsModem;
        choices.slot = 6;
        steps        = LinkBootstrapSteps::Build (choices, LinkBootstrapSteps::Cassette());

        Assert::AreEqual ((size_t) 3, steps.size());
        Assert::AreEqual (std::wstring (L"IN#2"), steps[0].command);
        Assert::AreEqual (std::wstring (L"14B"),  steps[1].command);
    }



    TEST_METHOD (BootstrapChoices_AppleIIgsModemPort_RoundTripsThroughJson)
    {
        LinkBootstrapChoices  choices;
        LinkBootstrapChoices  read;

        choices.port = LinkBootstrapChoices::Port::AppleIIgsModem;

        Assert::IsTrue (LinkBootstrapChoices::TryFromJson (choices.ToJson(), read));
        Assert::IsTrue (read == choices);
    }



    TEST_METHOD (MakeBootstrapChoices_WifiModemOnAnAppleIIc_UsesTheBuiltInPort)
    {
        LinkWizardChecklist   checklist = MakeChecklist (AppleModel::AppleIIc);
        LinkBootstrapChoices  choices;

        checklist.hasWifiModem = true;
        choices                = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::AppleIIcSerial);
        Assert::AreEqual (2, choices.iicPort);
    }



    TEST_METHOD (MakeBootstrapChoices_WifiModemOnAnAppleIIeWithACard_UsesTheCardsSlot)
    {
        LinkWizardChecklist   checklist = MakeChecklist (AppleModel::AppleIIe);
        LinkBootstrapChoices  choices;

        checklist.hasWifiModem       = true;
        checklist.hasSuperSerialCard = true;
        checklist.sscSlot            = 4;
        choices                      = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue   (choices.port == LinkBootstrapChoices::Port::SuperSerialCard);
        Assert::AreEqual (4, choices.slot);
    }



    TEST_METHOD (MakeBootstrapChoices_AudioCable_UsesTheCassettePort)
    {
        LinkWizardChecklist   checklist = MakeChecklist (AppleModel::AppleIIe);
        LinkBootstrapChoices  choices;

        checklist.hasAudioCable = true;
        choices                 = LinkWizardRoutes::MakeBootstrapChoices (checklist);

        Assert::IsTrue (choices.port == LinkBootstrapChoices::Port::Cassette);
    }



    TEST_METHOD (MakeBootstrapChoices_UthernetAndApple3_AreTheDefaults)
    {
        LinkWizardChecklist  uthernet = MakeChecklist (AppleModel::AppleIIe);
        LinkWizardChecklist  apple3   = MakeChecklist (AppleModel::Apple3);

        uthernet.hasUthernet2    = true;
        apple3.hasNullModemCable = true;

        Assert::IsTrue (LinkWizardRoutes::MakeBootstrapChoices (uthernet) == LinkBootstrapChoices());
        Assert::IsTrue (LinkWizardRoutes::MakeBootstrapChoices (apple3)   == LinkBootstrapChoices());
    }
};
