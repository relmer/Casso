#pragma once

#include "Pch.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  AssetKind / AssetDecode
//
////////////////////////////////////////////////////////////////////////////////

enum class AssetKind
{
    Rom,
    Disk
};

enum class AssetDecode
{
    None,
    Woz     // a WOZ image, converted to a 143,360-byte DOS-order image
};





////////////////////////////////////////////////////////////////////////////////
//
//  AssetSource
//
//  One place an asset can be downloaded from. `zipEntry`, when set, is the
//  path of the entry to extract from the downloaded zip. `sha256`, when set,
//  replaces the asset's hash for this source, for a backup that is not
//  byte-identical to the primary.
//
////////////////////////////////////////////////////////////////////////////////

struct AssetSource
{
    std::string  label;
    std::string  url;
    std::string  zipEntry;
    AssetDecode  decode = AssetDecode::None;
    std::string  sha256;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AssetSpec
//
//  One ROM or disk Casso downloads. `dir` is the folder under the asset base
//  for a ROM a machine or card reads; it is empty for a file in the disk
//  folder. The first source is the primary and the rest are backups, in the
//  order of download attempts.
//
////////////////////////////////////////////////////////////////////////////////

struct AssetSpec
{
    std::string               id;
    AssetKind                 kind = AssetKind::Rom;
    std::string               machine;
    std::string               file;
    std::string               dir;
    size_t                    size = 0;
    std::string               label;
    std::string               description;
    std::string               sha256;
    std::string               supersededSha256;
    std::vector<AssetSource>  sources;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog
//
//  Every ROM and disk Casso downloads, from Resources/AssetCatalog.json,
//  which is compiled in. scripts/FetchRoms.ps1 and scripts/TestRemoteAssets.ps1
//  read the same file.
//
////////////////////////////////////////////////////////////////////////////////

class AssetCatalog
{
public:
    static HRESULT                         Parse             (const std::string       & jsonText,
                                                              std::vector<AssetSpec>  & outAssets,
                                                              std::string             & outError);
    static const std::vector<AssetSpec>  & GetAssets         ();
    static std::string_view                GetEmbeddedJson   ();
    static const AssetSpec               * FindById          (std::string_view id);

    //  The ROM row for a machine's file, or the shared device row with that
    //  file name when the machine doesn't have a row.
    static const AssetSpec               * FindRom           (std::string_view machine, std::string_view file);
    static const std::string             & GetExpectedSha256 (const AssetSpec & asset, const AssetSource & source);

private:
    static HRESULT                         ParseAsset        (const JsonValue       & value,
                                                              AssetSpec             & outAsset,
                                                              std::string           & outError);
    static HRESULT                         ParseSource       (const JsonValue       & value,
                                                              AssetSource           & outSource,
                                                              std::string           & outError);
    static bool                            IsSha256Hex       (const std::string & text);
};
