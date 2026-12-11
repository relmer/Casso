#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleModel
//
//  The Apple models the CassoLink wizard's checklist offers.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleModel
{
    AppleII,        // Apple II and II Plus
    AppleIIe,
    AppleIIc,
    AppleIIcPlus,
    AppleIIgs,
    Apple3,
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist
//
//  What the user has: the Apple model, the connections, and the disks and
//  tools. A field the model hides is saved, so choosing the model again
//  restores it. Saved as CassoExplorerPrefs::linkWizard.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkWizardChecklist
{
    static constexpr int  kMinSlot             = 1;
    static constexpr int  kMaxSlot             = 7;
    static constexpr int  kDefaultSscSlot      = 2;
    static constexpr int  kDefaultUthernetSlot = 3;
    static constexpr int  kMinIIcPort          = 1;
    static constexpr int  kMaxIIcPort          = 2;
    static constexpr int  kDefaultIIcPort      = 2;

    AppleModel    model              = AppleModel::AppleIIe;

    bool          hasSuperSerialCard = false;
    int           sscSlot            = kDefaultSscSlot;
    bool          hasBuiltInSerial   = false;
    int           iicPort            = kDefaultIIcPort;
    bool          hasNullModemCable  = false;
    bool          hasWifiModem       = false;
    bool          hasAudioCable      = false;
    bool          hasUthernet2       = false;
    int           uthernet2Slot      = kDefaultUthernetSlot;
    bool          hasUthernet        = false;
    int           uthernetSlot       = kDefaultUthernetSlot;

    bool          hasAdtProDisk      = false;
    bool          hasBlank525        = false;
    bool          hasBlank35         = false;
    bool          hasFloppyEmulator  = false;
    bool          hasStorageCard     = false;
    bool          hasDiskWriter      = false;
    bool          hasSosDisk         = false;
    std::wstring  sosDiskPath;

    JsonValue  ToJson   () const;

    //  Reads each field present with the right type. A slot outside 1 to 7,
    //  a //c port other than 1 or 2, and an unknown model read as the default. E_INVALIDARG when the value
    //  is not an object.
    HRESULT    FromJson (const JsonValue & root);

    //  The model's key in the file, and the model for a key; false for a key
    //  that is not a model key.
    static const char *  GetModelKey (AppleModel model);
    static bool          TryGetModel (const std::string & key, AppleModel & outModel);

    bool  operator== (const LinkWizardChecklist &) const = default;

private:
    static void  ReadBool (const JsonValue & root, const char * key, bool & inOut);
    static void  ReadSlot (const JsonValue & root, const char * key, int  & inOut, int defaultSlot);
    static void  ReadPort (const JsonValue & root, const char * key, int  & inOut, int defaultPort);
};
