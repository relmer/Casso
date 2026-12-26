#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/MachineLoan.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/LinkAnnouncement.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/Win32NetworkAdapters.h"
#include "BlockLinkRig.h"
#include "CassoLinkNetworkRig.h"
#include "FakeNetworkCards.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkNetworkTests
//
//  The link over UDP on a //e with an original Uthernet's CS8900A or a
//  LANceGS's LAN91C96 in slot 3, on a fake network. The universal disk's
//  first stage finds the card, and the network shim sets it up, with an
//  address from DHCP or the header's, and broadcasts its announcement. The
//  program then reads a disk or a hard disk's blocks over it. Casso
//  Explorer's wizard connects to it with no address typed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkNetworkTests)
{
public:

    using Rig  = CassoLinkNetworkRig;
    using Chip = CassoLinkNetworkRig::Chip;

    static constexpr Byte          kTrack       = 17;
    static constexpr const char *  kDhcpHost    = "10.0.0.2";
    static constexpr const char *  kDhcpAddress = "10.0.0.2:6502";
    static constexpr Word          kSaltAt      = 0x6000;   // memory the universal disk salts its MAC address with



    //  The universal stage finds the card, the shim sets it up for the
    //  header's address and broadcasts it, and the program reads a track.
    //  With asAppleWin, the fake CS8900A has AppleWin's differences from the
    //  datasheet (FakeCs8900a::SetAsAppleWin).
    static void  ReadsADisk (Chip chip, const char * name, bool asAppleWin = false)
    {
        Rig               rig (chip, false);
        LinkAnnouncement  announced;
        std::string       screen;



        if (asAppleWin)
        {
            static_cast<FakeCs8900a *> (rig.card.get())->SetAsAppleWin();
        }

        rig.peer.SetHold (true);
        rig.RunUntil ([&rig] () { return !rig.peer.GetAnnouncements().empty(); }, L"an announcement");
        screen = rig.ScreenText();

        Assert::IsTrue (screen.find (std::format ("{}, SLOT 3, 10.0.0.2:6502", name)) != std::string::npos, TextEncoding::NarrowToWide (screen).c_str());
        Assert::IsTrue (LinkAnnouncement::Parse (rig.peer.GetAnnouncements().front(), announced), L"the announcement parses");
        Assert::IsTrue (rig.card->GetAddress() == announced.mac, L"the card's individual address");
        Assert::IsTrue (std::equal (rig.network.mac.begin(), rig.network.mac.begin() + 3, announced.mac.begin()), L"the first three bytes as built");
        Assert::IsTrue (announced.udp, L"for UDP");
        Assert::AreEqual (std::string ("10.0.0.2:6502"), announced.GetAddressText());

        rig.peer.Connect();
        AssertSucceeded (rig.host->PromptReady());
        Assert::IsTrue (rig.ReadTrack (kTrack) == rig.ImageTrack (kTrack), L"drive 2's catalog over UDP");
        Assert::IsTrue (rig.ScreenText().find (std::format ("{}, slot 3", chip == Chip::Cs8900a ? "Uthernet" : "LANceGS")) != std::string::npos,
                        TextEncoding::NarrowToWide (rig.ScreenText()).c_str());
    }



    TEST_METHOD (AnUthernet_ReadsADiskOverUdp)
    {
        ReadsADisk (Chip::Cs8900a, "UTHERNET");
    }



    TEST_METHOD (ALanceGs_ReadsADiskOverUdp)
    {
        ReadsADisk (Chip::Lan91c96, "LANCEGS");
    }



    //  On AppleWin's CS8900A, the universal disk took the card for an
    //  Uthernet II, and the Load program packet was dropped when a page came
    //  right behind it.
    TEST_METHOD (AnUthernetAsAppleWinHasIt_ReadsADiskOverUdp)
    {
        ReadsADisk (Chip::Cs8900a, "UTHERNET", true);
    }



    //  With no address in the header, the shim takes one from DHCP, and the
    //  announcement has it. A track is read at that address.
    static void  TakesItsAddressFromDhcp (Chip chip)
    {
        Rig               rig (chip, true);
        LinkAnnouncement  announced;



        rig.RunToTheShim();

        Assert::AreEqual (1, rig.peer.GetDhcpAcks(), L"one ACK");
        Assert::IsFalse (rig.peer.GetAnnouncements().empty(), L"an announcement");
        Assert::IsTrue (LinkAnnouncement::Parse (rig.peer.GetAnnouncements().back(), announced));
        Assert::AreEqual (std::string ("10.0.0.2:6502"), announced.GetAddressText());

        AssertSucceeded (rig.host->PromptReady());
        Assert::IsTrue (rig.ReadTrack (kTrack) == rig.ImageTrack (kTrack), L"drive 2's catalog at the offered address");
    }



    TEST_METHOD (AnUthernet_TakesItsAddressFromDhcp)
    {
        TakesItsAddressFromDhcp (Chip::Cs8900a);
    }



    TEST_METHOD (ALanceGs_TakesItsAddressFromDhcp)
    {
        TakesItsAddressFromDhcp (Chip::Lan91c96);
    }



    //  The card's MAC address after a boot of the universal disk built from
    //  `options`, with `salt` in memory. The card, each frame sent, each DHCP
    //  message and the announcement must have the same one, and it must be
    //  locally administered and unicast.
    static std::array<Byte, 6>  BootForMac (Chip chip, const LinkShimOptions & options, Byte salt)
    {
        static constexpr Byte  kLocalAndGroupBits = 0x03;
        static constexpr Byte  kLocalUnicast      = 0x02;

        Rig                  rig (chip, options);
        LinkAnnouncement     announced;
        std::array<Byte, 6>  mac   = {};
        auto                 isMac = [&mac] (const std::array<Byte, 6> & other) { return other == mac; };



        rig.machine->GetMemoryBus().WriteByte (kSaltAt, salt);
        rig.RunUntil ([&rig] () { return !rig.peer.GetAnnouncements().empty(); }, L"an announcement");
        mac = rig.card->GetAddress();

        Assert::IsTrue  (LinkAnnouncement::Parse (rig.peer.GetAnnouncements().front(), announced), L"the announcement parses");
        Assert::IsTrue  (announced.mac == mac, L"the announcement has the card's MAC address");
        Assert::IsFalse (rig.peer.GetDhcpClientMacs().empty(), L"DHCP messages");
        Assert::IsTrue  (std::ranges::all_of (rig.peer.GetDhcpClientMacs(), isMac), L"each DHCP message has it");
        Assert::IsTrue  (std::ranges::all_of (rig.peer.GetSourceMacs(), isMac), L"each frame is from it");
        Assert::AreEqual<int> (kLocalUnicast, mac[0] & kLocalAndGroupBits, L"locally administered and unicast");

        return mac;
    }



    //  Two Apples booted from copies of one disk with no address must have
    //  two MAC addresses, or both get the same address from DHCP.
    static void  HasADifferentMacOnEachApple (Chip chip)
    {
        LinkShimOptions      options;
        std::array<Byte, 6>  first  = BootForMac (chip, options, 0x11);
        std::array<Byte, 6>  second = BootForMac (chip, options, 0x22);



        Assert::IsTrue (first != second, L"two Apples whose memory differs have two MAC addresses");
    }



    TEST_METHOD (AnUthernet_HasADifferentMacOnEachApple)
    {
        HasADifferentMacOnEachApple (Chip::Cs8900a);
    }



    TEST_METHOD (ALanceGs_HasADifferentMacOnEachApple)
    {
        HasADifferentMacOnEachApple (Chip::Lan91c96);
    }



    //  Opens the UDP line to the rig's Apple at its address from DHCP. The
    //  machine runs in the line's reads, on the session's thread.
    class UdpFactory : public IByteStreamFactory
    {
    public:
        explicit UdpFactory (Rig & rig) : m_rig (rig) {}

        HRESULT   ListComPorts (std::vector<std::wstring> &) override                                               { return E_NOTIMPL; }
        HRESULT   OpenComPort  (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
        HRESULT   ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override                   { return E_NOTIMPL; }
        HRESULT   ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override             { return E_NOTIMPL; }
        uint64_t  GetTickMs    () override                                                                          { return (uint64_t) ((double) m_rig.machine->GetCpu()->GetTotalCycles() / CassoLinkHost::kCpuCyclesPerMs); }

        void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> &, std::stop_token, DWORD, const std::function<bool()> &) override
        {
            std::this_thread::yield();
        }

        HRESULT  OpenUdp (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            HRESULT  hr      = S_OK;
            bool     isApple = host == kDhcpHost && port == LinkNetworkConfig().port;



            CBREx (isApple, HRESULT_FROM_WIN32 (ERROR_HOST_UNREACHABLE));

            MachineLoan::ClaimForThisThread (*m_rig.machine);
            outStream = std::make_unique<SteppedByteStream> (*m_rig.machine, m_rig.peer.GetPcEnd());
            m_rig.peer.Connect();

        Error:
            return hr;
        }

    private:
        Rig  & m_rig;
    };



    //  The settings of the connection called `name`, or defaults for none.
    static CassoLinkSettings  FindSettings (const CassoLinkConnections & links, const std::string & name)
    {
        CassoLinkSettings  found;



        for (const CassoLinkSettings & settings : links.GetLinks())
        {
            if (settings.name == name)
            {
                found = settings;
            }
        }

        return found;
    }



    //  The wizard's connection for the card with no address typed: its boot
    //  disk gets an address by DHCP and broadcasts it, the wizard's search
    //  becomes a UDP connection to that address, and drive 2's catalog is
    //  read over it.
    static void  ConnectsTheWizardWithNoAddress (Chip chip, const char * name)
    {
        static constexpr auto  kListingLimit = std::chrono::seconds (30);

        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        CassoLinkSettings           search;
        CassoLinkSettings           connected;
        LinkAnnouncement            announced;
        VolumeListing               expected;
        VolumeListing               listing;
        VolumeKind                  kind      = VolumeKind::Unknown;
        HRESULT                     result    = E_PENDING;
        std::string                 message;
        std::string                 screen;
        bool                        isListed  = false;



        checklist.hasUthernet = true;
        search                = LinkWizardRoutes::MakeSettings (checklist, fields);

        Assert::IsTrue (search.transport == LinkTransport::Udp, L"the wizard's connection is over UDP");
        Assert::IsTrue (search.IsSearch(),                      L"and has no address");

        Rig         rig (chip, CassoLinkShimBuilder::MakeShimOptions (L"CASSO", search));
        UdpFactory  factory (rig);

        rig.RunUntil ([&rig] () { return !rig.peer.GetAnnouncements().empty(); }, L"an announcement");
        screen = rig.ScreenText();

        Assert::IsTrue   (screen.find (std::format ("{}, SLOT 3, {}", name, kDhcpAddress)) != std::string::npos, TextEncoding::NarrowToWide (screen).c_str());
        Assert::AreEqual (1, rig.peer.GetDhcpAcks(), L"the address is from DHCP");
        Assert::IsTrue   (LinkAnnouncement::Parse (rig.peer.GetAnnouncements().front(), announced), L"the announcement parses");
        Assert::IsTrue   (announced.udp, L"for UDP");
        Assert::AreEqual (std::string (kDhcpAddress), announced.GetAddressText());

        AssertSucceeded (Dos33Volume (rig.disk).Enumerate (expected));
        Assert::IsFalse (expected.entries.empty(), L"the fixture has files");

        {
            MachineLoan           loan  (*rig.machine);
            CassoLinkConnections  links (factory, rig.folder, rig.io);
            auto                  until = std::chrono::steady_clock::now() + kListingLimit;

            links.SetWizardLink (&search);
            Assert::IsFalse (links.IsStarted (search.name), L"no connection before the announcement");

            links.SetAnnounced ({ announced });
            connected = FindSettings (links, search.name);

            Assert::IsTrue   (connected.transport == LinkTransport::Udp, L"the wizard's connection is over UDP");
            Assert::AreEqual (std::string (kDhcpAddress), connected.address);
            Assert::IsTrue   (links.IsStarted (search.name), L"and is started");

            while (!isListed && std::chrono::steady_clock::now() < until)
            {
                isListed = links.TryGetListing (search.name, 2, std::string(), listing, kind, result, message);
                std::this_thread::yield();
            }
        }

        Assert::IsTrue   (isListed, L"drive 2's catalog arrives");
        AssertSucceeded  (result, TextEncoding::NarrowToWide (message).c_str());
        Assert::AreEqual (expected.entries.size(), listing.entries.size(), L"drive 2's files");

        for (size_t i = 0; i < expected.entries.size(); i++)
        {
            Assert::AreEqual (expected.entries[i].name, listing.entries[i].name);
        }
    }



    TEST_METHOD (TheWizardsUthernet_WithNoAddress_ConnectsAtItsAddressFromDhcp)
    {
        ConnectsTheWizardWithNoAddress (Chip::Cs8900a, "UTHERNET");
    }



    TEST_METHOD (TheWizardsLanceGs_WithNoAddress_ConnectsAtItsAddressFromDhcp)
    {
        ConnectsTheWizardWithNoAddress (Chip::Lan91c96, "LANCEGS");
    }



    //  The boot disk for the wizard's static IP address: that address is in
    //  the announcement, no DHCP message is sent, and a track is read at the
    //  address. The DHCP server offers a different one.
    static void  UsesTheWizardsStaticAddress (Chip chip, const char * name)
    {
        static constexpr const char *  kStaticAddress = "10.0.0.9:6502";

        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        LinkShimOptions             options;
        LinkAnnouncement            announced;
        std::string                 screen;



        checklist.hasUthernet = true;
        fields.isDhcp         = false;
        fields.address        = TextEncoding::NarrowToWide (kStaticAddress);
        options.chip          = LinkChip::Network;

        AssertSucceeded (CassoLinkShimBuilder::MakeNetworkConfig (LinkWizardRoutes::MakeSettings (checklist, fields), {}, options.network));

        Rig  rig (chip, options);

        rig.RunUntil ([&rig] () { return !rig.peer.GetAnnouncements().empty(); }, L"an announcement");
        screen = rig.ScreenText();

        Assert::IsTrue   (screen.find (std::format ("{}, SLOT 3, {}", name, kStaticAddress)) != std::string::npos, TextEncoding::NarrowToWide (screen).c_str());
        Assert::IsTrue   (rig.peer.GetDhcpClientMacs().empty(), L"no DHCP message");
        Assert::IsTrue   (LinkAnnouncement::Parse (rig.peer.GetAnnouncements().front(), announced), L"the announcement parses");
        Assert::AreEqual (std::string (kStaticAddress), announced.GetAddressText());

        rig.stream = std::make_shared<SteppedByteStream> (*rig.machine, rig.peer.GetPcEnd());
        rig.host   = std::make_unique<CassoLinkHost> (rig.stream, rig.folder, [] () { return std::array<Byte, 4> {}; });

        rig.peer.Connect();
        AssertSucceeded (rig.host->PromptReady());
        Assert::IsTrue (rig.ReadTrack (kTrack) == rig.ImageTrack (kTrack), L"drive 2's catalog at the static address");
    }



    TEST_METHOD (TheWizardsUthernet_UsesItsStaticAddress)
    {
        UsesTheWizardsStaticAddress (Chip::Cs8900a, "UTHERNET");
    }



    TEST_METHOD (TheWizardsLanceGs_UsesItsStaticAddress)
    {
        UsesTheWizardsStaticAddress (Chip::Lan91c96, "LANCEGS");
    }



    //  A hard disk's volume, its free blocks random when `random` is set,
    //  read over UDP with each block's CRC when `crc` is set and compared with
    //  the image. The runs read are the boot block and the volume directory,
    //  then free blocks on both sides of block 256, where the block number's
    //  second byte changes. Each is longer than the module's RUNMAX, so the
    //  module reads and sends it in two parts. After each frame the module's
    //  block pointer is compared with a block's place in the datagram, to
    //  check that blocks are sent from there.
    static void  ReadsABlockDevice (Chip chip, bool random, bool crc)
    {
        static constexpr uint32_t  kFirstBlocks[] = { 0, 246 };
        static constexpr Byte      kRun           = 20;
        static constexpr int       kBlockAt       = 8;   // past Block plain's envelope and block number

        std::vector<Byte>                      volume  = BlockLinkRig::MakeVolume ("NETBLOCKS", random, BlockLinkRig::kBlocks20MB);
        Rig                                    rig (chip, volume);
        CassoLinkBlockDevice                   device;
        std::unordered_map<std::string, Word>  symbols;
        uint64_t                               inPlace = 0;
        Word                                   pointer = 0;
        Word                                   place   = 0;



        rig.host->SetBlockCrc (crc);
        device = BlockLinkRig::ListOne (*rig.host, LinkChip::Network);

        AssertSucceeded (LinkProgram::GetBlockModuleSymbols (LinkChip::Network, symbols));
        Assert::IsTrue (symbols.contains ("bptr") && symbols.contains ("p_TXDATA"), L"the module's symbols");

        pointer = symbols["bptr"];
        place   = (Word) (symbols["p_TXDATA"] + kBlockAt);

        rig.stream->SetStepHook ([&] ()
        {
            Word  at = (Word) (rig.machine->GetCpu()->ReadByte (pointer) | (rig.machine->GetCpu()->ReadByte ((Word) (pointer + 1)) << 8));

            inPlace += (at == place) ? 1 : 0;
        });

        for (uint32_t first : kFirstBlocks)
        {
            rig.ReadsAsTheVolume (device, volume, first, kRun);
        }

        rig.stream->SetStepHook (nullptr);

        Assert::IsTrue (inPlace > 0, L"the blocks are sent from their place in the datagram");
    }



    TEST_METHOD (AnUthernet_ReadsABlockDevice_WithNoCrc)
    {
        ReadsABlockDevice (Chip::Cs8900a, true, false);
    }



    TEST_METHOD (AnUthernet_ReadsABlockDevice_WithItsCrc)
    {
        ReadsABlockDevice (Chip::Cs8900a, true, true);
    }



    TEST_METHOD (AnUthernet_ReadsAnEmptyBlockDevice)
    {
        ReadsABlockDevice (Chip::Cs8900a, false, false);
    }



    TEST_METHOD (ALanceGs_ReadsABlockDevice_WithNoCrc)
    {
        ReadsABlockDevice (Chip::Lan91c96, true, false);
    }



    //  An ARP request for the Apple's address gets a reply with its MAC
    //  address, while the program runs.
    TEST_METHOD (ALanceGs_SendsAnArpReplyForItsAddress)
    {
        Rig  rig (Chip::Lan91c96, false);



        rig.RunToTheShim();
        AssertSucceeded (rig.host->PromptReady());

        rig.peer.SendArpRequest();
        Assert::IsTrue (rig.ReadTrack (kTrack) == rig.ImageTrack (kTrack));

        Assert::AreEqual<size_t> (1, rig.peer.GetArpReplies().size(), L"one reply");
        Assert::IsTrue (std::equal (rig.card->GetAddress().begin(), rig.card->GetAddress().end(), rig.peer.GetArpReplies().front().begin() + 22), L"the sender's MAC address");
        Assert::IsTrue (std::equal (FakeNetworkPeer::kAppleIp.begin(), FakeNetworkPeer::kAppleIp.end(), rig.peer.GetArpReplies().front().begin() + 28), L"the sender's address");
    }
};