#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::GetReadyChip
//
//  The chip a Ready's shim version byte indicates by its flags.
//
////////////////////////////////////////////////////////////////////////////////

LinkChip CassoLinkHost::GetReadyChip (Byte flags)
{
    LinkChip  chip = LinkChip::Acia;



    if ((flags & LinkProgram::kNetworkReadyFlags) == LinkProgram::kNetworkReadyFlags)
    {
        chip = LinkChip::Network;
    }
    else if ((flags & LinkProgram::kW5100ReadyFlag) != 0)
    {
        chip = LinkChip::W5100;
    }
    else if ((flags & LinkProgram::kCassetteReadyFlag) != 0)
    {
        chip = LinkChip::Cassette;
    }
    else if ((flags & LinkProgram::kSosReadyFlag) != 0)
    {
        chip = LinkChip::Sos;
    }

    return chip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::UpdateStreamRules
//
//  A Ready turns the rules on or off by its version and chip, and a Virtual
//  block request, from the CassoLink ProDOS disk's driver, turns them off.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::UpdateStreamRules (const CassoLinkPacket & packet)
{
    Word  version = 0;
    bool  hasThem = false;



    if (packet.command == CassoLinkCodec::kVirtualBlock)
    {
        EndStreamRules();
    }
    else if (packet.command == CassoLinkCodec::kReady && IsWholeReady (packet))
    {
        version = (Word) (packet.payload[0] | (packet.payload[1] << 8));
        hasThem = version == LinkProgram::kProgramVersion && version >= m_streamRulesVersion && GetReadyChip (packet.payload[2]) != LinkChip::Cassette;

        if (hasThem)
        {
            m_streamRules = true;
        }
        else
        {
            EndStreamRules();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EndStreamRules
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::EndStreamRules()
{
    m_streamRules = false;
}
