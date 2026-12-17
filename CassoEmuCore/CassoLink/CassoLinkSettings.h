#pragma once

#include "Pch.h"

#include "Seams/ByteStreamSettings.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSettings
//
//  One link, as CassoExplorerPrefs.json stores it. The port is a COM port's
//  name, or empty to search the ports for the Apple. The address is
//  host:port for the TCP transports; for Emulated it is Casso's own serial
//  port on 127.0.0.1, and for Uthernet the Apple's own address and the port
//  its shim listens on, or empty to list the Apples whose announcements
//  arrive. A Wi-Fi modem listens on kModemPort. An ADTPro
//  server is on its COM port, or with none on its address, and serves the
//  folder; an ADTPro server over Ethernet listens on UDP port kAdtProUdpPort
//  and has no address. The Apple's port or slot is not set: the Apple side finds it.
//
////////////////////////////////////////////////////////////////////////////////

//  The images the CassoLink ProDOS disk's virtual drives 1 and 2 read and
//  write, each a path or empty.
struct VirtualDriveSettings
{
    std::wstring  drive1;
    std::wstring  drive2;

    bool  operator== (const VirtualDriveSettings &) const = default;
};

//  The sound devices of a cassette link: the output cabled to the Apple's
//  cassette input and the input cabled to its cassette output, each an
//  endpoint id, or empty for Windows' default.
struct CassetteAudioSettings
{
    std::wstring  output;
    std::wstring  input;

    bool  operator== (const CassetteAudioSettings &) const = default;
};

struct CassoLinkSettings
{
    std::string    name;
    LinkTransport  transport         = LinkTransport::Serial;
    std::string    port;
    std::string    address;
    DWORD          baud              = kDefaultBaud;
    DWORD          bootstrapBaud     = kDefaultBootstrapBaud;
    bool           bootstrapScc      = false;    // the loader for a IIgs's modem port; not saved
    bool           hardwareHandshake = false;
    bool           use40             = false;    // 40 columns on the Apple even where it has 80
    int            verify            = kVerifyDefault;
    std::wstring   folder;

    //  The CassoLink ProDOS disk's drives, for a serial connection.
    VirtualDriveSettings  virtualDrives;

    //  The sound devices, for a cassette link.
    CassetteAudioSettings  cassetteAudio;

    //  Whether the user disconnected it, which outlasts a restart; the port an
    //  any-port connection last connected to an Apple on; and when it was last
    //  chosen, higher being more recent, for which starts first at launch.
    bool           userDisconnected  = false;
    std::string    lastPort;
    int            lastUsed          = 0;

    static constexpr int       kVerifyDefault        = 0;    // Verified transfers as Casso Explorer's options have them
    static constexpr int       kVerifyOn             = 1;
    static constexpr int       kVerifyOff            = 2;
    static constexpr DWORD     kDefaultBaud          = 115200;
    static constexpr DWORD     kDefaultBootstrapBaud = 9600;
    static constexpr uint16_t  kModemPort            = 6400;
    static constexpr uint16_t  kAdtProUdpPort        = 6502;

    //  The transport's name in the file, and back; false for a name that is
    //  none of them.
    static const char *  GetTransportName  (LinkTransport transport);
    static bool          TryParseTransport (const std::string & name, LinkTransport & outTransport);

    //  The connection's name, made from its settings: "Serial (any
    //  port)" or the COM port, "TCP" and the address, "Wi-Fi modem on port
    //  6400", "Uthernet II at" and the address or "Uthernet II (any
    //  address)", "ADTPro server on" the COM
    //  port or "at" the address, "ADTPro server over Ethernet", "Cassette
    //  ports (audio)", and for a running Casso,
    //  "Casso on port" and its TCP port. Two connections with the same settings have the same
    //  name.
    static std::string   MakeName          (const CassoLinkSettings & settings);

    //  Whether the connection is over a COM port: a Serial one, or an ADTPro
    //  server with a COM port.
    bool                 IsComPort         () const;

    //  Whether the connection is an ADTPro-compatible server, on a COM port,
    //  a TCP address, or Ethernet.
    bool                 IsAdtProServer    () const;
    static bool          IsAdtProServer    (LinkTransport transport);

    //  Whether the connection is over Ethernet: an Uthernet II, or an original
    //  Uthernet or LANceGS over UDP.
    bool                 IsEthernet        () const;

    //  Whether the connection is an Uthernet II with no address, which lists
    //  each Apple whose announcement arrives instead of connecting to one.
    bool                 IsSearch          () const;

    //  Whether the Apple at the other end can be started from this PC, by
    //  typing the loader or by playing it into the cassette input: a link
    //  over a serial card. Not an Uthernet II, which has no serial line, or
    //  an ADTPro server of any kind, whose Apple runs ADTPro's own client.
    bool                 CanBootstrap      () const;

    //  Whether a user can save the connection: every transport but a running
    //  Casso's, which is listed only while that Casso runs.
    static bool          IsSavable         (LinkTransport transport);

    //  Whether the two connect the same way: equal in every setting but
    //  userDisconnected, lastPort, and lastUsed.
    bool                 IsSameConnection  (const CassoLinkSettings & other) const;

    bool  operator== (const CassoLinkSettings & other) const = default;
};
