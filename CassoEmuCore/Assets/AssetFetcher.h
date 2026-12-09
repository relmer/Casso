#pragma once

#include "Pch.h"

class IHttpClient;
struct AssetSource;
struct AssetSpec;





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher
//
//  Downloads a catalog asset, going through its sources in order until one
//  serves bytes of the right size and SHA-256.
//
////////////////////////////////////////////////////////////////////////////////

class AssetFetcher
{
public:
    //  Progress and cancel are optional, as in HttpRequest. `outSource` is the
    //  index of the source that served the bytes. `currentSource`, when given,
    //  is set to each source's index before its download starts, so a dialog
    //  can display where the file is coming from.
    static HRESULT  Fetch           (IHttpClient                 & http,
                                     const AssetSpec             & asset,
                                     std::vector<Byte>           & outBytes,
                                     size_t                      & outSource,
                                     std::string                 & outError,
                                     std::atomic<std::uint64_t>  * progressBytes   = nullptr,
                                     std::atomic<bool>           * cancelRequested = nullptr,
                                     std::atomic<size_t>         * currentSource   = nullptr);

    static HRESULT  SplitUrl        (const std::string  & url,
                                     std::wstring       & outHost,
                                     std::wstring       & outPath);

    //  The zip entry and decode the source specifies, applied to its download.
    static HRESULT  ApplyTransform  (const AssetSource  & source,
                                     std::vector<Byte>  & ioBytes,
                                     std::string        & outError);

    //  Whether the bytes are the asset as this source should deliver it.
    static HRESULT  CheckBytes      (const AssetSpec          & asset,
                                     const AssetSource        & source,
                                     const std::vector<Byte>  & bytes,
                                     std::string              & outError);

    static std::string  ComputeSha256Hex (std::span<const Byte> bytes);

private:
    static HRESULT  FetchSource     (IHttpClient                 & http,
                                     const AssetSpec             & asset,
                                     const AssetSource           & source,
                                     std::vector<Byte>           & outBytes,
                                     std::string                 & outError,
                                     std::atomic<std::uint64_t>  * progressBytes,
                                     std::atomic<bool>           * cancelRequested);
};
