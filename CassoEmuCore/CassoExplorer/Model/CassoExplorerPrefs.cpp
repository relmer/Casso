#include "Pch.h"

#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "Config/GlobalUserPrefs.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"



static constexpr const char *  s_kpszKindHostFolder    = "hostFolder";
static constexpr const char *  s_kpszKindDiskImage     = "diskImage";
static constexpr const char *  s_kpszKindDiskDirectory = "diskDirectory";
static constexpr const char *  s_kpszKindRoot          = "root";
static constexpr const char *  s_kpszKindRecycleBin    = "recycleBin";
static constexpr const char *  s_kpszKindShellFolder   = "shellFolder";
static constexpr const char *  s_kpszKindAppleDrive    = "appleDrive";
static constexpr const char *  s_kpszKindPartition     = "partition";





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::GetFilePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerPrefs::GetFilePath (const std::wstring & baseDir)
{
    std::wstring  path = baseDir;



    if (!path.empty() && path.back() != L'\\' && path.back() != L'/')
    {
        path += L'\\';
    }

    return path + kFileName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::GetNavOptions
//
////////////////////////////////////////////////////////////////////////////////

std::array<std::pair<const char *, CassoExplorerPrefs::NavOption>, 5> CassoExplorerPrefs::GetNavOptions()
{
    return
    {{
        { "navShowThisPc",      &CassoExplorerPrefs::navShowThisPc      },
        { "navShowNetwork",     &CassoExplorerPrefs::navShowNetwork     },
        { "navShowLibraries",   &CassoExplorerPrefs::navShowLibraries   },
        { "navShowAllFolders",  &CassoExplorerPrefs::navShowAllFolders  },
        { "navExpandToCurrent", &CassoExplorerPrefs::navExpandToCurrent },
    }};
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::IsKnownTheme
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::IsKnownTheme (const std::string & theme)
{
    return theme == kThemeLight || theme == kThemeDark || theme == kThemeFollowSystem
        || theme == kThemeSkeuomorphic || theme == kThemeDarkModern || theme == kThemeRetroTerminal || theme == kThemePhosphor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::IsKnownHexGrouping
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::IsKnownHexGrouping (int grouping)
{
    return (grouping == 1) || (grouping == 2) || (grouping == 4) || (grouping == 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::IsMonitorName
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::IsMonitorName (const std::string & name)
{
    return std::ranges::find (kMonitorNames, name) != std::end (kMonitorNames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::MapCassoTheme
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerPrefs::MapCassoTheme (const std::string & activeTheme)
{
    if (activeTheme == kThemeSkeuomorphic || activeTheme == kThemeDarkModern || activeTheme == kThemeRetroTerminal || activeTheme == kThemePhosphor)
    {
        return activeTheme;
    }

    return kThemeFollowSystem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ReadCassoTheme
//
//  The emulator's `activeTheme` under `global` in UserPrefs.json, read and
//  nothing else: the file is the emulator's to write. A missing or
//  unreadable file maps to Follow system.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerPrefs::ReadCassoTheme (const std::wstring & baseDir, IFileSystem & fs)
{
    HRESULT            hr     = S_OK;
    std::string        content;
    std::string        theme;
    JsonValue          root;
    JsonParseError     parseError;
    const JsonValue *  global = nullptr;
    std::wstring       path   = GlobalUserPrefs::GetFilePath (baseDir);



    hr = fs.ReadAllText (path, content);

    if (SUCCEEDED (hr))
    {
        hr = JsonParser::Parse (content, root, parseError);
    }

    if (SUCCEEDED (hr) && root.HasObject ("global", global))
    {
        global->HasString ("activeTheme", theme);
    }

    return MapCassoTheme (theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::LocationToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::LocationToJson (const Location & location)
{
    std::vector<std::pair<std::string, JsonValue>>  fields;



    fields.emplace_back ("kind",  JsonValue (std::string (GetLocationKindName (location.kind))));
    fields.emplace_back ("path",  JsonValue (TextEncoding::WideToNarrow (location.path)));
    fields.emplace_back ("inner", JsonValue (location.innerPath));

    if (!location.label.empty())
    {
        fields.emplace_back ("label", JsonValue (TextEncoding::WideToNarrow (location.label)));
    }

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::TryLocationFromJson
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::TryLocationFromJson (const JsonValue & value, Location & outLocation)
{
    std::string  kind;
    std::string  path;
    std::string  inner;
    std::string  label;



    outLocation = Location();

    if (value.GetType() != JsonType::Object || !value.HasString ("kind", kind) || !value.HasString ("path", path) || path.empty())
    {
        return false;
    }

    value.HasString ("inner", inner);
    value.HasString ("label", label);

    outLocation.path      = TextEncoding::NarrowToWide (path);
    outLocation.innerPath = inner;
    outLocation.label     = TextEncoding::NarrowToWide (label);

    return TryGetLocationKind (kind, outLocation.kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::GetLocationKindName
//
//  A location with no kind is stored as a host folder, as it always was.
//
////////////////////////////////////////////////////////////////////////////////

const char * CassoExplorerPrefs::GetLocationKindName (Location::Kind kind)
{
    const char *  name = s_kpszKindHostFolder;



    switch (kind)
    {
        case Location::Kind::DiskImage:     name = s_kpszKindDiskImage;     break;
        case Location::Kind::DiskDirectory: name = s_kpszKindDiskDirectory; break;
        case Location::Kind::Root:          name = s_kpszKindRoot;          break;
        case Location::Kind::RecycleBin:    name = s_kpszKindRecycleBin;    break;
        case Location::Kind::ShellFolder:   name = s_kpszKindShellFolder;   break;
        case Location::Kind::AppleDrive:    name = s_kpszKindAppleDrive;    break;
        case Location::Kind::Partition:     name = s_kpszKindPartition;     break;
        default:                            break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::TryGetLocationKind
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::TryGetLocationKind (const std::string & name, Location::Kind & outKind)
{
    if (name == s_kpszKindDiskImage)          { outKind = Location::Kind::DiskImage; }
    else if (name == s_kpszKindDiskDirectory) { outKind = Location::Kind::DiskDirectory; }
    else if (name == s_kpszKindHostFolder)    { outKind = Location::Kind::HostFolder; }
    else if (name == s_kpszKindRoot)          { outKind = Location::Kind::Root; }
    else if (name == s_kpszKindRecycleBin)    { outKind = Location::Kind::RecycleBin; }
    else if (name == s_kpszKindShellFolder)   { outKind = Location::Kind::ShellFolder; }
    else if (name == s_kpszKindAppleDrive)    { outKind = Location::Kind::AppleDrive; }
    else if (name == s_kpszKindPartition)     { outKind = Location::Kind::Partition; }
    else                                      { return false; }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::OptionsToJson
//
//  The enums as their numbers.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::OptionsToJson (const DecodeOptions & options)
{
    std::vector<std::pair<std::string, JsonValue>>  fields;



    fields.emplace_back ("charset",          JsonValue ((double) options.charset));
    fields.emplace_back ("formulas",         JsonValue (options.formulas));
    fields.emplace_back ("pascalSource",     JsonValue (options.pascalSource));
    fields.emplace_back ("hiResMono",        JsonValue (options.hiResMono));
    fields.emplace_back ("doubleHiRes",      JsonValue ((double) options.doubleHiRes));
    fields.emplace_back ("basicColor",       JsonValue (options.basicColor));
    fields.emplace_back ("basicRawControls", JsonValue (options.basicRawControls));
    fields.emplace_back ("disassembly",      JsonValue ((double) options.disassembly));
    fields.emplace_back ("longRegisters",    JsonValue (options.longRegisters));
    fields.emplace_back ("followFlags",      JsonValue (options.followFlags));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ReadOptions
//
//  A number outside an enum's values is passed over.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerPrefs::ReadOptions (const JsonValue & value, DecodeOptions & outOptions)
{
    int  number = 0;



    if (value.HasInt ("charset", number) && number >= (int) Charset::Default && number <= (int) Charset::Iso8859_1)
    {
        outOptions.charset = (Charset) number;
    }

    if (value.HasInt ("doubleHiRes", number) && number >= (int) DoubleHiResForm::Auto && number <= (int) DoubleHiResForm::LatchedColor)
    {
        outOptions.doubleHiRes = (DoubleHiResForm) number;
    }

    if (value.HasInt ("disassembly", number) && number >= (int) DisassemblyCpu::None && number <= (int) DisassemblyCpu::Wdc65816)
    {
        outOptions.disassembly = (DisassemblyCpu) number;
    }

    value.HasBool ("formulas",         outOptions.formulas);
    value.HasBool ("pascalSource",     outOptions.pascalSource);
    value.HasBool ("hiResMono",        outOptions.hiResMono);
    value.HasBool ("basicColor",       outOptions.basicColor);
    value.HasBool ("basicRawControls", outOptions.basicRawControls);
    value.HasBool ("longRegisters",    outOptions.longRegisters);
    value.HasBool ("followFlags",      outOptions.followFlags);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::LinkToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::LinkToJson (const CassoLinkSettings & link)
{
    std::vector<std::pair<std::string, JsonValue>>  fields;



    fields.emplace_back ("name",              JsonValue (link.name));
    fields.emplace_back ("transport",         JsonValue (std::string (CassoLinkSettings::GetTransportName (link.transport))));
    fields.emplace_back ("port",              JsonValue (link.port));
    fields.emplace_back ("address",           JsonValue (link.address));
    fields.emplace_back ("baud",              JsonValue ((double) link.baud));
    fields.emplace_back ("bootstrapBaud",     JsonValue ((double) link.bootstrapBaud));
    fields.emplace_back ("hardwareHandshake", JsonValue (link.hardwareHandshake));

    if (!link.folder.empty())
    {
        fields.emplace_back ("folder",        JsonValue (TextEncoding::WideToNarrow (link.folder)));
    }

    if (!link.virtualDrives.drive1.empty() || !link.virtualDrives.drive2.empty())
    {
        std::vector<std::pair<std::string, JsonValue>>  drives;

        drives.emplace_back ("drive1", JsonValue (TextEncoding::WideToNarrow (link.virtualDrives.drive1)));
        drives.emplace_back ("drive2", JsonValue (TextEncoding::WideToNarrow (link.virtualDrives.drive2)));
        fields.emplace_back ("virtualDrives", JsonValue (std::move (drives)));
    }

    if (!link.cassetteAudio.output.empty() || !link.cassetteAudio.input.empty())
    {
        std::vector<std::pair<std::string, JsonValue>>  audio;

        audio.emplace_back ("output", JsonValue (TextEncoding::WideToNarrow (link.cassetteAudio.output)));
        audio.emplace_back ("input",  JsonValue (TextEncoding::WideToNarrow (link.cassetteAudio.input)));
        fields.emplace_back ("cassetteAudio", JsonValue (std::move (audio)));
    }

    if (link.verify != CassoLinkSettings::kVerifyDefault)
    {
        fields.emplace_back ("verify",        JsonValue ((double) link.verify));
    }

    if (link.use40)
    {
        fields.emplace_back ("use40",         JsonValue (true));
    }

    if (link.userDisconnected)
    {
        fields.emplace_back ("disconnected",  JsonValue (true));
    }

    if (!link.lastPort.empty())
    {
        fields.emplace_back ("lastPort",      JsonValue (link.lastPort));
    }

    if (link.lastUsed != 0)
    {
        fields.emplace_back ("lastUsed",      JsonValue ((double) link.lastUsed));
    }

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::TryLinkFromJson
//
//  A link is read only with one of the transports a user adds; anything
//  else left out takes its default. Its name is made from its settings, so
//  a name saved by an older build, or edited, is not used.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerPrefs::TryLinkFromJson (const JsonValue & value, CassoLinkSettings & outLink)
{
    std::string        transport;
    std::string        folder;
    int                baud   = 0;
    const JsonValue  * drives = nullptr;
    bool               usable = false;



    outLink = CassoLinkSettings();

    usable = value.GetType() == JsonType::Object
          && value.HasString ("transport", transport) && CassoLinkSettings::TryParseTransport (transport, outLink.transport)
          && CassoLinkSettings::IsSavable (outLink.transport);

    if (usable)
    {
        value.HasString ("port",    outLink.port);
        value.HasString ("address", outLink.address);
        value.HasBool   ("hardwareHandshake", outLink.hardwareHandshake);
        value.HasBool   ("use40", outLink.use40);
        value.HasInt    ("verify", outLink.verify);
        value.HasBool   ("disconnected", outLink.userDisconnected);
        value.HasString ("lastPort", outLink.lastPort);
        value.HasInt    ("lastUsed", outLink.lastUsed);

        if (value.HasInt ("baud", baud) && baud > 0)
        {
            outLink.baud = (DWORD) baud;
        }

        if (value.HasInt ("bootstrapBaud", baud) && baud > 0)
        {
            outLink.bootstrapBaud = (DWORD) baud;
        }

        if (value.HasString ("folder", folder))
        {
            outLink.folder = TextEncoding::NarrowToWide (folder);
        }

        if (value.HasObject ("virtualDrives", drives))
        {
            if (drives->HasString ("drive1", folder))
            {
                outLink.virtualDrives.drive1 = TextEncoding::NarrowToWide (folder);
            }

            if (drives->HasString ("drive2", folder))
            {
                outLink.virtualDrives.drive2 = TextEncoding::NarrowToWide (folder);
            }
        }

        if (value.HasObject ("cassetteAudio", drives))
        {
            if (drives->HasString ("output", folder))
            {
                outLink.cassetteAudio.output = TextEncoding::NarrowToWide (folder);
            }

            if (drives->HasString ("input", folder))
            {
                outLink.cassetteAudio.input = TextEncoding::NarrowToWide (folder);
            }
        }

        //  A Wi-Fi modem listens on the one port its boot disk dials.
        if (outLink.transport == LinkTransport::WifiModem)
        {
            outLink.address = std::format ("{}:{}", ByteStreamSettings::kAnyAddress, CassoLinkSettings::kModemPort);
        }

        outLink.name = CassoLinkSettings::MakeName (outLink);
    }

    return usable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::ToJson() const
{
    std::vector<std::pair<std::string, JsonValue>>  root;
    std::vector<std::pair<std::string, JsonValue>>  placementFields;
    std::vector<std::pair<std::string, JsonValue>>  fullSendFields;
    std::vector<std::pair<std::string, JsonValue>>  splitterFields;
    std::vector<JsonValue>                          tabValues;
    std::vector<JsonValue>                          typedValues;
    std::vector<JsonValue>                          searchValues;
    std::vector<JsonValue>                          propertyValues;
    std::vector<JsonValue>                          linkValues;
    std::vector<JsonValue>                          widthValues;
    std::vector<JsonValue>                          orderValues;
    std::vector<JsonValue>                          viewValues;
    std::vector<JsonValue>                          seenTopics;
    std::vector<std::pair<std::string, JsonValue>>  crtFields;



    for (const FolderViewEntry & entry : folderViews.GetEntries())
    {
        std::vector<std::pair<std::string, JsonValue>>  fields;

        fields.emplace_back ("key",             JsonValue (TextEncoding::WideToNarrow (entry.key)));
        fields.emplace_back ("view",            JsonValue ((double) (int) entry.view));

        if (entry.iconDip > 0)
        {
            fields.emplace_back ("iconDip", JsonValue ((double) entry.iconDip));
        }

        fields.emplace_back ("sortColumn",      JsonValue ((double) entry.sortColumn));
        fields.emplace_back ("sortDescending",  JsonValue (entry.sortDescending));
        fields.emplace_back ("groupBy",         JsonValue ((double) entry.groupBy));
        fields.emplace_back ("groupDescending", JsonValue (entry.groupDescending));

        if (!entry.columnWidthsDip.empty())
        {
            std::vector<JsonValue>  widths;

            for (int width : entry.columnWidthsDip)
            {
                widths.push_back (JsonValue ((double) width));
            }

            fields.emplace_back ("columnWidths", JsonValue (std::move (widths)));
        }

        if (!entry.columnOrder.empty())
        {
            fields.emplace_back ("columnOrder", MakeIntArray (entry.columnOrder));
        }

        if (!entry.addedColumnWidthsDip.empty())
        {
            fields.emplace_back ("addedColumnWidths", MakeIntArray (entry.addedColumnWidthsDip));
        }

        //  Present, even empty, only for a folder with a choice of its own.
        if (entry.columnsChosen)
        {
            fields.emplace_back ("hiddenColumns", MakeIntArray (entry.hiddenColumns));
            fields.emplace_back ("shownColumns",  MakeIntArray (entry.shownColumns));
        }

        viewValues.push_back (JsonValue (std::move (fields)));
    }

    for (const std::wstring & typed : typedPaths)
    {
        typedValues.push_back (JsonValue (TextEncoding::WideToNarrow (typed)));
    }

    for (const std::wstring & search : searchHistory)
    {
        searchValues.push_back (JsonValue (TextEncoding::WideToNarrow (search)));
    }

    for (const std::wstring & property : propertyColumns)
    {
        propertyValues.push_back (JsonValue (TextEncoding::WideToNarrow (property)));
    }

    for (const CassoLinkSettings & link : links)
    {
        linkValues.push_back (LinkToJson (link));
    }

    for (int width : columnWidthsDip)
    {
        widthValues.push_back (JsonValue ((double) width));
    }

    for (int column : columnOrder)
    {
        orderValues.push_back (JsonValue ((double) column));
    }

    placementFields.emplace_back ("x",         JsonValue ((double) placement.x));
    placementFields.emplace_back ("y",         JsonValue ((double) placement.y));
    placementFields.emplace_back ("w",         JsonValue ((double) placement.w));
    placementFields.emplace_back ("h",         JsonValue ((double) placement.h));
    placementFields.emplace_back ("maximized", JsonValue (placement.maximized));
    placementFields.emplace_back ("valid",     JsonValue (placement.valid));

    fullSendFields.emplace_back ("x",     JsonValue ((double) fullSendWindow.x));
    fullSendFields.emplace_back ("y",     JsonValue ((double) fullSendWindow.y));
    fullSendFields.emplace_back ("valid", JsonValue (fullSendWindow.valid));

    splitterFields.emplace_back ("treeDip",    JsonValue ((double) treeWidthDip));
    splitterFields.emplace_back ("previewDip", JsonValue ((double) previewWidthDip));

    for (const Location & tab : tabs)
    {
        tabValues.push_back (LocationToJson (tab));
    }

    root.emplace_back ("theme",          JsonValue (theme));
    root.emplace_back ("previewVisible", JsonValue (previewVisible));
    root.emplace_back ("navigationPane", JsonValue (navigationPane));
    root.emplace_back ("openJobsWindow", JsonValue (openJobsWindow));
    root.emplace_back ("searchSystemFiles", JsonValue (searchSystemFiles));
    root.emplace_back ("searchZipped",      JsonValue (searchZipped));
    root.emplace_back ("searchContents",    JsonValue (searchContents));
    root.emplace_back ("autoPreview",    JsonValue (autoPreview));
    root.emplace_back ("enterExpandsPreview", JsonValue (enterExpandsPreview));
    root.emplace_back ("autoThumbnails", JsonValue (autoThumbnails));
    root.emplace_back ("folderThumbnails", JsonValue (folderThumbnails));
    root.emplace_back ("rawCopyMenu",    JsonValue (rawCopyMenu));
    root.emplace_back ("copyOptions",    OptionsToJson (copyOptions));
    root.emplace_back ("hostNaming",     JsonValue (hostNaming));
    root.emplace_back ("fullSendFolder", JsonValue (TextEncoding::WideToUtf8 (fullSendFolder)));
    root.emplace_back ("fullSendExtension", JsonValue (fullSendExtension));
    root.emplace_back ("copyFolder", JsonValue (TextEncoding::WideToUtf8 (copyFolder)));
    root.emplace_back ("verifyReads", JsonValue (verifyReads));
    root.emplace_back ("verifyWrites", JsonValue (verifyWrites));
    root.emplace_back ("autoVerify", JsonValue (autoVerify));
    root.emplace_back ("protectReadErrors",   JsonValue (fullSendProtection.readErrors));
    root.emplace_back ("protectUnrecognized", JsonValue (fullSendProtection.unrecognized));
    root.emplace_back ("protectDiskCode",     JsonValue (fullSendProtection.diskCode));
    root.emplace_back ("protectOtherBoot",    JsonValue (fullSendProtection.otherBoot));
    root.emplace_back ("protectCaptureRaw",   JsonValue (fullSendProtection.captureRaw));
    root.emplace_back ("volumeWoz",           JsonValue (fullSendProtection.volumeWoz));
    root.emplace_back ("blocksAs2mg",         JsonValue (fullSendProtection.blocksAs2mg));
    root.emplace_back ("bootSoundPlace", JsonValue ((double) bootSoundPlace));

    root.emplace_back ("hexGrouping",    JsonValue ((double) hexGrouping));
    root.emplace_back ("cffaAdapter",    JsonValue ((double) cffaAdapter));
    root.emplace_back ("lineAddresses",  JsonValue (lineAddresses));
    root.emplace_back ("previewCrt",     JsonValue (previewCrt));
    root.emplace_back ("skipElevationNotice", JsonValue (skipElevationNotice));
    root.emplace_back ("autoWalkthroughs",    JsonValue (autoWalkthroughs));

    for (const std::string & topic : walkthroughsSeen)
    {
        seenTopics.push_back (JsonValue (topic));
    }

    root.emplace_back ("walkthroughsSeen", JsonValue (std::move (seenTopics)));
    root.emplace_back ("hexColumns",     JsonValue ((double) hexColumns));
    root.emplace_back ("hexShowValues",  JsonValue (hexShowValues));
    root.emplace_back ("hexFormat",      JsonValue (hexFormat));
    root.emplace_back ("treeCassoOpen",     JsonValue (treeCassoOpen));
    root.emplace_back ("treeCassoLinkOpen", JsonValue (treeCassoLinkOpen));

    //  An option the user never set is left out, so it keeps following
    //  File Explorer.
    for (const auto & [key, option] : GetNavOptions())
    {
        if (this->*option)
        {
            root.emplace_back (key, JsonValue (*(this->*option)));
        }
    }

    root.emplace_back ("previewZoom",    JsonValue ((double) previewZoom));
    root.emplace_back ("previewMonitor", JsonValue (previewMonitor));
    root.emplace_back ("previewCustomColor", JsonValue ((double) (previewCustomArgb & 0x00FFFFFFu)));

    for (const auto & [monitor, overrides] : crtOverrides)
    {
        if (!overrides.IsEmpty())
        {
            crtFields.emplace_back (monitor, GlobalUserPrefs::CrtOverridesToJson (overrides));
        }
    }

    root.emplace_back ("crtOverrides",   JsonValue (std::move (crtFields)));
    root.emplace_back ("placement",      JsonValue (std::move (placementFields)));
    root.emplace_back ("fullSendWindow", JsonValue (std::move (fullSendFields)));
    root.emplace_back ("splitters",      JsonValue (std::move (splitterFields)));
    root.emplace_back ("tabs",           JsonValue (std::move (tabValues)));
    root.emplace_back ("typedPaths",     JsonValue (std::move (typedValues)));
    root.emplace_back ("searchHistory",  JsonValue (std::move (searchValues)));
    root.emplace_back ("listColumnWidths", JsonValue (std::move (widthValues)));
    root.emplace_back ("listColumnOrder",  JsonValue (std::move (orderValues)));
    root.emplace_back ("listHiddenColumns", MakeIntArray (hiddenColumns));
    root.emplace_back ("listShownColumns", MakeIntArray (shownColumns));
    root.emplace_back ("listAddedColumnWidths", MakeIntArray (addedColumnWidthsDip));
    root.emplace_back ("listPropertyColumns", JsonValue (std::move (propertyValues)));
    root.emplace_back ("folderViews",      JsonValue (std::move (viewValues)));
    root.emplace_back ("links",            JsonValue (std::move (linkValues)));

    if (diskInspector.IsSaved())
    {
        root.emplace_back ("diskInspector", diskInspector.ToJson (false));
    }

    if (linkWizard != LinkWizardChecklist())
    {
        root.emplace_back ("linkWizard", linkWizard.ToJson());
    }

    std::vector<JsonValue>  seenValues;

    for (const auto & [folder, ticks] : linkFolderSeen)
    {
        std::vector<std::pair<std::string, JsonValue>>  seen;

        seen.emplace_back ("folder", JsonValue (TextEncoding::WideToUtf8 (folder)));
        seen.emplace_back ("ticks",  JsonValue (std::to_string (ticks)));
        seenValues.push_back (JsonValue (std::move (seen)));
    }

    root.emplace_back ("linkFolderSeen",   JsonValue (std::move (seenValues)));

    root.emplace_back ("linkProDosDisks", MakeDiskArray (linkProDosDisks));
    root.emplace_back ("linkSosDisks",    MakeDiskArray (linkSosDisks));

    std::vector<JsonValue>  bootstrapValues;

    for (const auto & [link, choices] : linkBootstraps)
    {
        std::vector<std::pair<std::string, JsonValue>>  bootstrap;

        bootstrap.emplace_back ("link",    JsonValue (link));
        bootstrap.emplace_back ("choices", choices.ToJson());
        bootstrapValues.push_back (JsonValue (std::move (bootstrap)));
    }

    root.emplace_back ("linkBootstraps", JsonValue (std::move (bootstrapValues)));

    std::vector<JsonValue>  choiceValues;

    for (const auto & [image, kind] : filesystemChoices.GetAll())
    {
        std::vector<std::pair<std::string, JsonValue>>  choice;

        choice.emplace_back ("image",      JsonValue (TextEncoding::WideToUtf8 (image)));
        choice.emplace_back ("filesystem", JsonValue (std::string (FilesystemChoices::GetWord (kind))));
        choiceValues.push_back (JsonValue (std::move (choice)));
    }

    root.emplace_back ("filesystemChoices", JsonValue (std::move (choiceValues)));

    return JsonValue (std::move (root));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::MakeIntArray
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::MakeIntArray (const std::vector<int> & values)
{
    std::vector<JsonValue>  elements;



    for (int value : values)
    {
        elements.push_back (JsonValue ((double) value));
    }

    return JsonValue (std::move (elements));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ReadIntArray
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> CassoExplorerPrefs::ReadIntArray (const JsonValue & object, const char * key)
{
    const JsonValue  * array = nullptr;
    std::vector<int>   values;



    if (!object.HasArray (key, array))
    {
        return values;
    }

    for (size_t i = 0; i < array->GetArraySize(); i++)
    {
        const JsonValue &  value = array->GetArrayElement (i);

        values.push_back ((value.GetType() == JsonType::Number) ? (int) value.GetNumber() : -1);
    }

    return values;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::RememberLinkProDosDisk
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerPrefs::RememberLinkProDosDisk (const std::wstring & disk)
{
    RememberDisk (linkProDosDisks, disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::RememberLinkSosDisk
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerPrefs::RememberLinkSosDisk (const std::wstring & disk)
{
    RememberDisk (linkSosDisks, disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::RememberDisk
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerPrefs::RememberDisk (std::vector<std::wstring> & disks, const std::wstring & disk)
{
    std::erase_if (disks, [&disk] (const std::wstring & listed) { return _wcsicmp (listed.c_str(), disk.c_str()) == 0; });

    disks.insert (disks.begin(), disk);

    if (disks.size() > kLinkProDosDiskMax)
    {
        disks.resize (kLinkProDosDiskMax);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::MakeDiskArray
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassoExplorerPrefs::MakeDiskArray (const std::vector<std::wstring> & disks)
{
    std::vector<JsonValue>  values;



    for (const std::wstring & disk : disks)
    {
        values.push_back (JsonValue (TextEncoding::WideToUtf8 (disk)));
    }

    return JsonValue (std::move (values));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ReadDiskArray
//
//  The disk paths under a key, newest first, up to kLinkProDosDiskMax.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerPrefs::ReadDiskArray (const JsonValue & root, const char * key, std::vector<std::wstring> & disks)
{
    const JsonValue  * array = nullptr;



    if (!root.HasArray (key, array))
    {
        return;
    }

    disks.clear();

    for (size_t i = 0; i < array->GetArraySize() && disks.size() < kLinkProDosDiskMax; i++)
    {
        const JsonValue &  value = array->GetArrayElement (i);

        if (value.GetType() == JsonType::String && !value.GetString().empty())
        {
            disks.push_back (TextEncoding::Utf8ToWide (value.GetString()));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::FromJson
//
//  Every field is optional and keeps its default when absent or malformed,
//  so a file written by a later build still loads.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::FromJson (const JsonValue & root)
{
    HRESULT            hr           = S_OK;
    bool               isObject     = root.GetType() == JsonType::Object;
    const JsonValue  * placed       = nullptr;
    const JsonValue  * splitters    = nullptr;
    const JsonValue  * tabArray     = nullptr;
    const JsonValue  * typedArray   = nullptr;
    const JsonValue  * searchArray  = nullptr;
    const JsonValue  * seenArray    = nullptr;
    const JsonValue  * diskArray    = nullptr;
    const JsonValue  * choiceArray  = nullptr;
    const JsonValue  * linkArray    = nullptr;
    const JsonValue  * options      = nullptr;
    const JsonValue  * widthArray   = nullptr;
    const JsonValue  * orderArray   = nullptr;
    const JsonValue  * viewArray    = nullptr;
    const JsonValue  * overridesObj = nullptr;
    const JsonValue  * inspectorObj = nullptr;
    const JsonValue  * wizardObj    = nullptr;
    std::string        text;
    size_t             i            = 0;
    int                grouping     = kDefaultHexGrouping;
    int                adapter      = 0;
    int                columns      = 0;
    int                zoom         = kDefaultPreviewZoom;
    int                view         = 0;
    int                color        = 0;



    CBREx (isObject, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (root.HasString ("theme", text) && IsKnownTheme (text))
    {
        theme = text;
    }

    root.HasBool ("previewVisible", previewVisible);
    root.HasBool ("navigationPane", navigationPane);
    root.HasBool ("openJobsWindow", openJobsWindow);
    root.HasBool ("searchSystemFiles", searchSystemFiles);
    root.HasBool ("searchZipped",      searchZipped);
    root.HasBool ("searchContents",    searchContents);
    root.HasBool ("autoPreview",    autoPreview);
    root.HasBool ("enterExpandsPreview", enterExpandsPreview);
    root.HasBool ("autoThumbnails", autoThumbnails);
    root.HasBool ("folderThumbnails", folderThumbnails);
    root.HasBool ("rawCopyMenu",    rawCopyMenu);

    if (root.HasObject ("copyOptions", options))
    {
        ReadOptions (*options, copyOptions);
    }

    root.HasBool ("lineAddresses",  lineAddresses);
    root.HasBool ("previewCrt",     previewCrt);
    root.HasBool ("skipElevationNotice", skipElevationNotice);
    root.HasBool ("autoWalkthroughs",    autoWalkthroughs);

    if (root.HasArray ("walkthroughsSeen", diskArray))
    {
        walkthroughsSeen.clear();

        for (size_t i = 0; i < diskArray->GetArraySize(); i++)
        {
            if (diskArray->GetArrayElement (i).GetType() == JsonType::String)
            {
                walkthroughsSeen.insert (diskArray->GetArrayElement (i).GetString());
            }
        }
    }

    root.HasBool ("hexShowValues",  hexShowValues);
    root.HasBool ("treeCassoOpen",     treeCassoOpen);
    root.HasBool ("treeCassoLinkOpen", treeCassoLinkOpen);
    for (const auto & [key, option] : GetNavOptions())
    {
        bool  value = false;

        if (root.HasBool (key, value))
        {
            this->*option = value;
        }
    }

    if (root.HasInt ("previewZoom", zoom) && zoom >= kMinPreviewZoom && zoom <= kMaxPreviewZoom)
    {
        previewZoom = zoom;
    }

    if (root.HasInt ("hexColumns", columns) && (columns == 0 || columns == 16 || IsKnownHexGrouping (columns)))
    {
        hexColumns = columns;
    }

    if (root.HasString ("previewMonitor", text) && (text.empty() || IsMonitorName (text)))
    {
        previewMonitor = text;
    }

    if (root.HasInt ("previewCustomColor", color))
    {
        previewCustomArgb = 0xFF000000u | ((uint32_t) color & 0x00FFFFFFu);
    }

    if (root.HasObject ("crtOverrides", overridesObj))
    {
        for (const auto & [monitor, value] : overridesObj->GetObjectEntries())
        {
            CrtOverrides  parsed;

            if (value.GetType() == JsonType::Object && IsMonitorName (monitor))
            {
                GlobalUserPrefs::CrtOverridesFromJson (value, parsed);
            }

            if (!parsed.IsEmpty())
            {
                crtOverrides[monitor] = parsed;
            }
        }
    }

    if (root.HasString ("hexFormat", text) && (text == kHexFormatHex || text == kHexFormatSigned || text == kHexFormatUnsigned))
    {
        hexFormat = text;
    }

    if (root.HasString ("fullSendFolder", text))
    {
        fullSendFolder = TextEncoding::Utf8ToWide (text);
    }

    if (root.HasString ("copyFolder", text))
    {
        copyFolder = TextEncoding::Utf8ToWide (text);
    }

    root.HasBool ("verifyReads", verifyReads);
    root.HasBool ("verifyWrites", verifyWrites);
    root.HasBool ("autoVerify", autoVerify);
    root.HasBool ("protectReadErrors",   fullSendProtection.readErrors);
    root.HasBool ("protectUnrecognized", fullSendProtection.unrecognized);
    root.HasBool ("protectDiskCode",     fullSendProtection.diskCode);
    root.HasBool ("protectOtherBoot",    fullSendProtection.otherBoot);
    root.HasBool ("protectCaptureRaw",   fullSendProtection.captureRaw);
    root.HasBool ("volumeWoz",           fullSendProtection.volumeWoz);
    root.HasBool ("blocksAs2mg",         fullSendProtection.blocksAs2mg);
    //  One of the places, and the PC for a number that isn't.
    {
        double  place = bootSoundPlace;

        root.HasNumber ("bootSoundPlace", place);
        bootSoundPlace = (place >= (double) kBootSoundPc && place <= (double) kBootSoundNeither) ? (int) place : (int) kBootSoundPc;
    }


    if (root.HasString ("fullSendExtension", text) && (text.empty() || text == ".dsk" || text == ".do" || text == ".po" || text == ".woz" || text == ".nib" || text == ".nb2" || text == ".app"))
    {
        fullSendExtension = text;
    }

    if (root.HasString ("hostNaming", text) && (text == kNamingDescriptive || text == kNamingCiderPress || text == kNamingAppleSingle))
    {
        hostNaming = text;
    }

    if (root.HasInt ("hexGrouping", grouping) && IsKnownHexGrouping (grouping))
    {
        hexGrouping = grouping;
    }

    if (root.HasInt ("cffaAdapter", adapter) && adapter >= 0 && adapter < kCffaAdapterCount)
    {
        cffaAdapter = adapter;
    }

    if (root.HasObject ("placement", placed))
    {
        placed->HasInt  ("x",         placement.x);
        placed->HasInt  ("y",         placement.y);
        placed->HasInt  ("w",         placement.w);
        placed->HasInt  ("h",         placement.h);
        placed->HasBool ("maximized", placement.maximized);
        placed->HasBool ("valid",     placement.valid);
    }

    if (root.HasObject ("fullSendWindow", placed))
    {
        placed->HasInt  ("x",     fullSendWindow.x);
        placed->HasInt  ("y",     fullSendWindow.y);
        placed->HasBool ("valid", fullSendWindow.valid);
    }

    if (root.HasObject ("splitters", splitters))
    {
        splitters->HasInt ("treeDip",    treeWidthDip);
        splitters->HasInt ("previewDip", previewWidthDip);
    }

    if (root.HasArray ("tabs", tabArray))
    {
        tabs.clear();

        for (i = 0; i < tabArray->GetArraySize(); i++)
        {
            Location  location;

            if (TryLocationFromJson (tabArray->GetArrayElement (i), location))
            {
                tabs.push_back (location);
            }
        }
    }

    if (root.HasArray ("links", linkArray))
    {
        links.clear();

        for (i = 0; i < linkArray->GetArraySize(); i++)
        {
            CassoLinkSettings  link;

            if (TryLinkFromJson (linkArray->GetArrayElement (i), link)
                && std::none_of (links.begin(), links.end(), [&link] (const CassoLinkSettings & other) { return other.name == link.name; }))
            {
                links.push_back (link);
            }
        }
    }

    if (root.HasObject ("diskInspector", inspectorObj))
    {
        diskInspector.FromJson (*inspectorObj);
    }

    if (root.HasObject ("linkWizard", wizardObj))
    {
        hr = linkWizard.FromJson (*wizardObj);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (root.HasArray ("linkFolderSeen", seenArray))
    {
        for (i = 0; i < seenArray->GetArraySize(); i++)
        {
            std::string  folder;
            std::string  ticks;

            if (seenArray->GetArrayElement (i).HasString ("folder", folder) && seenArray->GetArrayElement (i).HasString ("ticks", ticks))
            {
                linkFolderSeen[TextEncoding::Utf8ToWide (folder)] = _atoi64 (ticks.c_str());
            }
        }
    }

    ReadDiskArray (root, "linkProDosDisks", linkProDosDisks);
    ReadDiskArray (root, "linkSosDisks",    linkSosDisks);

    if (root.HasArray ("linkBootstraps", diskArray))
    {
        linkBootstraps.clear();

        for (i = 0; i < diskArray->GetArraySize(); i++)
        {
            const JsonValue      & value   = diskArray->GetArrayElement (i);
            const JsonValue      * fields  = nullptr;
            std::string            link;
            LinkBootstrapChoices   choices;

            if (value.HasString ("link", link) && value.HasObject ("choices", fields) && LinkBootstrapChoices::TryFromJson (*fields, choices))
            {
                linkBootstraps[link] = choices;
            }
        }
    }

    if (root.HasArray ("filesystemChoices", choiceArray))
    {
        for (i = 0; i < choiceArray->GetArraySize(); i++)
        {
            std::string  image;
            std::string  word;

            if (choiceArray->GetArrayElement (i).HasString ("image", image) && choiceArray->GetArrayElement (i).HasString ("filesystem", word))
            {
                filesystemChoices.SetChoice (TextEncoding::Utf8ToWide (image), FilesystemChoices::FromWord (word));
            }
        }
    }

    if (root.HasArray ("typedPaths", typedArray))
    {
        typedPaths.clear();

        for (i = 0; i < typedArray->GetArraySize(); i++)
        {
            const JsonValue &  value = typedArray->GetArrayElement (i);

            if (value.GetType() == JsonType::String)
            {
                typedPaths.push_back (TextEncoding::NarrowToWide (value.GetString()));
            }
        }
    }

    if (root.HasArray ("searchHistory", searchArray))
    {
        searchHistory.clear();

        for (i = 0; i < searchArray->GetArraySize(); i++)
        {
            const JsonValue &  value = searchArray->GetArrayElement (i);

            if (value.GetType() == JsonType::String)
            {
                searchHistory.push_back (TextEncoding::NarrowToWide (value.GetString()));
            }
        }
    }

    if (root.HasArray ("listColumnWidths", widthArray))
    {
        columnWidthsDip.clear();

        for (i = 0; i < widthArray->GetArraySize(); i++)
        {
            const JsonValue &  value = widthArray->GetArrayElement (i);

            //  A hand-edited width of zero or less means the column fits
            //  itself, which is what an absent entry means too.
            columnWidthsDip.push_back ((value.GetType() == JsonType::Number) ? (int) value.GetNumber() : 0);
        }
    }

    //  Checked by the list when applied: an order that does not name every
    //  column once is ignored there.
    if (root.HasArray ("listColumnOrder", orderArray))
    {
        columnOrder.clear();

        for (i = 0; i < orderArray->GetArraySize(); i++)
        {
            const JsonValue &  value = orderArray->GetArrayElement (i);

            columnOrder.push_back ((value.GetType() == JsonType::Number) ? (int) value.GetNumber() : -1);
        }
    }

    if (root.HasArray ("listHiddenColumns", orderArray))
    {
        hiddenColumns = ReadIntArray (root, "listHiddenColumns");
    }

    shownColumns         = ReadIntArray (root, "listShownColumns");
    addedColumnWidthsDip = ReadIntArray (root, "listAddedColumnWidths");

    if (root.HasArray ("listPropertyColumns", typedArray))
    {
        propertyColumns.clear();

        for (i = 0; i < typedArray->GetArraySize(); i++)
        {
            const JsonValue &  value = typedArray->GetArrayElement (i);

            if (value.GetType() == JsonType::String)
            {
                propertyColumns.push_back (TextEncoding::NarrowToWide (value.GetString()));
            }
        }
    }

    if (root.HasArray ("folderViews", viewArray))
    {
        std::vector<FolderViewEntry>  entries;

        for (i = 0; i < viewArray->GetArraySize(); i++)
        {
            const JsonValue &  value = viewArray->GetArrayElement (i);
            std::string        key;

            if (value.GetType() == JsonType::Object && value.HasString ("key", key) && value.HasInt ("view", view) && view >= 0 && view < kViewCount)
            {
                FolderViewEntry    entry;
                int                number = 0;
                bool               flag   = false;
                const JsonValue *  widths = nullptr;

                entry.key  = TextEncoding::NarrowToWide (key);
                entry.view = (DxuiListView::View) view;

                //  Each kept only when present, so a file from before them
                //  reads with the defaults.
                if (value.HasInt ("iconDip", number) && number > 0)           { entry.iconDip         = number; }
                if (value.HasInt ("sortColumn", number) && number >= 0)       { entry.sortColumn      = number; }
                if (value.HasBool ("sortDescending", flag))                   { entry.sortDescending  = flag;   }
                if (value.HasInt ("groupBy", number) && number >= 0)          { entry.groupBy         = number; }
                if (value.HasBool ("groupDescending", flag))                  { entry.groupDescending = flag;   }

                if (value.HasArray ("columnWidths", widths))
                {
                    for (size_t w = 0; w < widths->GetArraySize(); w++)
                    {
                        const JsonValue &  width = widths->GetArrayElement (w);

                        entry.columnWidthsDip.push_back ((width.GetType() == JsonType::Number) ? (std::max) (0, (int) width.GetNumber()) : 0);
                    }
                }

                entry.columnOrder   = ReadIntArray (value, "columnOrder");
                entry.columnsChosen = value.HasArray ("hiddenColumns", widths);
                entry.hiddenColumns = ReadIntArray (value, "hiddenColumns");
                entry.shownColumns  = ReadIntArray (value, "shownColumns");

                entry.addedColumnWidthsDip = ReadIntArray (value, "addedColumnWidths");

                entries.push_back (entry);
            }
        }

        folderViews.SetEntries (std::move (entries));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::Load (const std::wstring & baseDir, IFileSystem & fs)
{
    HRESULT       hr      = S_OK;
    std::wstring  path    = GetFilePath (baseDir);
    bool          present = fs.Exists (path);



    hr = LoadFile (path, fs);

    if (!present)
    {
        theme = ReadCassoTheme (baseDir, fs);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::LoadFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::LoadFile (const std::wstring & path, IFileSystem & fs)
{
    HRESULT         hr      = S_OK;
    bool            present = fs.Exists (path);
    std::string     content;
    JsonValue       root;
    JsonParseError  parseError;



    *this = CassoExplorerPrefs();

    BAIL_OUT_IF (!present, S_OK);

    hr = fs.ReadAllText (path, content);
    CHR (hr);

    hr = JsonParser::Parse (content, root, parseError);
    CHR (hr);

    hr = FromJson (root);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::Save
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::Save (const std::wstring & baseDir, IFileSystem & fs) const
{
    return SaveFile (GetFilePath (baseDir), fs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::SaveFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::SaveFile (const std::wstring & path, IFileSystem & fs) const
{
    HRESULT      hr = S_OK;
    std::string  text;



    hr = ToText (text);
    CHR (hr);

    hr = fs.WriteAllText (path, text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerPrefs::ToText
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerPrefs::ToText (std::string & outText) const
{
    JsonWriter::Options  options;



    return JsonWriter::Write (ToJson(), options, outText);
}
