#include "Pch.h"

#include "CassoLink/CassoLinkPacketText.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::Describe
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::Describe (Byte command, std::span<const Byte> payload)
{
    size_t  size = payload.size();



    switch (command)
    {
        case CassoLinkCodec::kReady:
            if (size >= 11)
            {
                return std::format ("Ready: program version {}, drive map {}, program CRC {:04X}", payload[0] | (payload[1] << 8), payload[3], payload[9] | (payload[10] << 8));
            }

            return (size >= 4) ? std::format ("Ready: program version {}, drive map {}", payload[0] | (payload[1] << 8), payload[3]) : std::string ("Ready");

        case CassoLinkCodec::kIdle:
            return "Idle";

        case CassoLinkCodec::kLoadProgram:
            return (size >= 1) ? std::format ("Load program: {} pages", payload[0]) : std::string ("Load program");

        case CassoLinkCodec::kReadSectors:
            return (size >= 3) ? std::format ("Read sectors: drive {}{}, track {}, {}", payload[0] & ~CassoLinkHost::kQuietDrive, GetQuietText (payload[0]), payload[1], GetSectors (payload)) : std::string ("Read sectors");

        case CassoLinkCodec::kWriteSectors:
            return (size >= 3) ? std::format ("Write sectors: drive {}, track {}, {}", payload[0], payload[1], GetSectors (payload)) : std::string ("Write sectors");

        case CassoLinkCodec::kReadCrcs:
            return (size >= 3) ? std::format ("Read sector checksums: drive {}{}, track {}, {}", payload[0] & ~CassoLinkHost::kQuietDrive, GetQuietText (payload[0]), payload[1], GetSectors (payload)) : std::string ("Read sector checksums");

        case CassoLinkCodec::kSectorData:
            return (size >= 2) ? std::format ("Sector data: track {}, sector {}", payload[0], payload[1]) : std::string ("Sector data");

        case CassoLinkCodec::kSectorNibbles:
            return (size >= 2) ? std::format ("Sector nibbles: track {}, sector {}", payload[0], payload[1]) : std::string ("Sector nibbles");

        case CassoLinkCodec::kSectorBlank:
            return (size >= 3) ? std::format ("Blank sector: track {}, sector {}, value ${:02X}", payload[0], payload[1], payload[2]) : std::string ("Blank sector");

        case CassoLinkCodec::kSectorCrcs:
            return std::format ("Sector checksums: {} bytes", size);

        case CassoLinkCodec::kFault:
            return (size >= 1) ? std::format ("Fault: kind {}", payload[0]) : std::string ("Fault");

        case CassoLinkCodec::kKrunch:
            return (size >= 3) ? std::format ("Krunch: drive {}, directory CRC {:04X}", payload[0], payload[1] | (payload[2] << 8)) : std::string ("Krunch");

        case CassoLinkCodec::kKrunchProgress:
            return (size >= 2) ? std::format ("Krunch progress: {}%, {} files moved", payload[0], payload[1]) : std::string ("Krunch progress");

        //  Casso's and ADTPro's have the kind first, and differ after it.
        case CassoLinkCodec::kAcknowledge:
            if (size >= 1 && (payload[0] == CassoLinkCodec::kAck || payload[0] == CassoLinkCodec::kNak))
            {
                return (size >= 3) ? std::format ("Acknowledge: {}, block {}, {} bytes", payload[0] == CassoLinkCodec::kAck ? "ACK" : "NAK", payload[1] | (payload[2] << 8), size)
                                   : std::format ("Acknowledge: {}, {} bytes", payload[0] == CassoLinkCodec::kAck ? "ACK" : "NAK", size);
            }

            return std::format ("Acknowledge, {} bytes", size);

        case CassoLinkCodec::kStatus:
            //  The drive byte has the disk's write-protect in bit 6 and a
            //  13-sector disk in bit 5.
            return (size >= 5) ? std::format ("Status: drive {}{}{}, track {}, {} sectors done, {}", payload[1] & ~(CassoLinkCodec::kStatusWriteProtected | CassoLinkCodec::kStatusThirteenSector),
                                              (payload[1] & CassoLinkCodec::kStatusWriteProtected) != 0 ? " (write-protected)" : "",
                                              (payload[1] & CassoLinkCodec::kStatusThirteenSector) != 0 ? " (13-sector)" : "",
                                              payload[2], payload[3], GetErrorText (payload[4]))
                               : std::string ("Status");

        case CassoLinkCodec::kFormatTrack:
            return (size >= 3) ? std::format ("Format track: drive {}, track {}, volume {}", payload[0], payload[1], payload[2]) : std::string ("Format track");

        case CassoLinkCodec::kWriteTrack:
            return (size >= 2) ? std::format ("Write track: drive {}, track {}", payload[0], payload[1]) : std::string ("Write track");

        case CassoLinkCodec::kTimeDrive:
            return (size >= 3) ? std::format ("Time drive: drive {}, track {}, {} revolutions", payload[0], payload[1], payload[2]) : std::string ("Time drive");

        case CassoLinkCodec::kMeasureTrack:
            return (size >= 2) ? std::format ("Measure track: drive {}, track {}", payload[0], payload[1]) : std::string ("Measure track");

        case CassoLinkCodec::kTrackMeasure:
            return (size >= 5) ? std::format ("Track measure: {} nibbles from the step, {} in a turn, volume {}", payload[0] | (payload[1] << 8), payload[2] | (payload[3] << 8), payload[4])
                               : std::string ("Track measure");

        case CassoLinkCodec::kSetSpeed:
            return (size >= 1) ? std::format ("Set speed: control {:02X}", payload[0]) : std::string ("Set speed");

        case CassoLinkCodec::kSetColumns:
            return (size >= 1) ? std::format ("Set columns: {}", payload[0] != 0 ? 80 : 40) : std::string ("Set columns");

        case CassoLinkCodec::kCancel:
            return "Cancel";

        case CassoLinkCodec::kExit:
            return "Exit";

        case CassoLinkCodec::kHello:
            return "Hello";

        case CassoLinkCodec::kLabel:
            return "Label: " + GetText (payload);

        case CassoLinkCodec::kDriveNote:
            return (size >= 1) ? std::format ("Drive note for D{}: {}", payload[0], GetText (payload.subspan (1))) : std::string ("Drive note");

        case CassoLinkCodec::kDriveTestSpeed:
            return (size >= 1) ? std::format ("Drive test speed: drive {}", payload[0]) : std::string ("Drive test speed");

        case CassoLinkCodec::kDriveTestSpeedReading:
            return (size >= 4) ? std::format ("Drive test speed reading: {} revolutions, {} cycles", payload[0], payload[1] | (payload[2] << 8) | (payload[3] << 16)) : std::string ("Drive test speed reading");

        case CassoLinkCodec::kDriveTestVerify:
            if (size >= 6)
            {
                return std::format ("Drive test verify: drive {}, tracks {} to {}, pass {}, pattern ${:02X}, flags ${:02X}", payload[0], payload[1], payload[2], payload[3], payload[4], payload[5]);
            }

            return (size >= 5) ? std::format ("Drive test verify: drive {}, tracks {} to {}, pass {}, pattern ${:02X}", payload[0], payload[1], payload[2], payload[3], payload[4]) : std::string ("Drive test verify");

        case CassoLinkCodec::kDriveTestTrack:
            return (size >= 1) ? std::format ("Drive test track: track {}, {} bytes", payload[0], size - 1) : std::string ("Drive test track");

        case CassoLinkCodec::kDriveTestScan:
            return (size >= 3) ? std::format ("Drive test scan: drive {}, positions {} to {}", payload[0], payload[1], payload[2]) : std::string ("Drive test scan");

        case CassoLinkCodec::kDriveTestScanReading:
            return (size >= 1) ? std::format ("Drive test scan reading: from position {}, {} bytes", payload[0], size - 1) : std::string ("Drive test scan reading");

        case CassoLinkCodec::kStepTestStep:
            return (size >= 4) ? std::format ("Step test: drive {}, stage {}, positions {} to {}", payload[0], payload[1], payload[2], payload[3]) : std::string ("Step test");

        case CassoLinkCodec::kStepTestStepReading:
            return (size >= 1) ? std::format ("Step test reading: position {}, {} bytes", payload[0], size - 1) : std::string ("Step test reading");

        case CassoLinkCodec::kStepTestAlign:
            return (size >= 1) ? std::format ("Alignment test: drive {}", payload[0]) : std::string ("Alignment test");

        case CassoLinkCodec::kStepTestAlignReading:
            return (size >= 1) ? std::format ("Alignment test reading: track {}, {} bytes", payload[0], size - 1) : std::string ("Alignment test reading");

        case CassoLinkCodec::kDiskScanRead:
            return (size >= 4) ? std::format ("Disk scan: drive {}, tracks {} to {}, {} retries", payload[0], payload[1], payload[2], payload[3]) : std::string ("Disk scan");

        case CassoLinkCodec::kDiskScanTrack:
            return (size >= 1) ? std::format ("Disk scan track: track {}, {} bytes", payload[0], size - 1) : std::string ("Disk scan track");

        case CassoLinkCodec::kDriveTestCheck:
            return (size >= 1) ? std::format ("Disk check: drive {}", payload[0]) : std::string ("Disk check");

        case CassoLinkCodec::kDriveTestCheckReply:
            return (size >= 1) ? std::format ("Disk check reply: flags ${:02X}, {} bytes", payload[0], size) : std::string ("Disk check reply");

        case CassoLinkCodec::kDriveTestGo:
            return (size >= 1) ? std::format ("Disk check go-ahead: command ${:02X}, {} bytes", payload[0], size - 1) : std::string ("Disk check go-ahead");

        case CassoLinkCodec::kDriveTestPhase:
            if (size >= 3)
            {
                return std::format ("Drive test phase: track {}, phase {}, sector {}", payload[0], payload[1], payload[2]);
            }

            return (size >= 2) ? std::format ("Drive test phase: track {}, phase {}", payload[0], payload[1]) : std::string ("Drive test phase");

        case CassoLinkCodec::kDriveTestResults:
            return "Drive test results";

        case CassoLinkCodec::kDriveTestPage:
            return (size >= 1) ? std::format ("Drive test page {}, {} bytes", payload[0], size) : std::string ("Drive test page");

        case CassoLinkCodec::kLog:
            return (size >= 2) ? std::format ("History line at {:02}:{:02}: {}", payload[0], payload[1], GetText (payload.subspan (2))) : std::string ("History line");

        case CassoLinkCodec::kSessionScreen:
            if (size >= 2 && payload[0] == 0)
            {
                return "Full Send screen cleared";
            }

            return (size >= 2) ? std::format ("Full Send screen, tone {}: {}", payload[1], GetText (payload.subspan (2))) : std::string ("Full Send screen");

        case CassoLinkCodec::kWaitForKey:
            if (size == 1)
            {
                return "Key: " + GetKeyName (payload[0]);
            }

            return (size >= 1) ? std::format ("Wait for {}: {}", payload[0] == CassoLinkCodec::kWaitTyped ? "any key" : "a session key", GetText (payload.subspan (1))) : std::string ("Wait for a key");

        default:
            return std::format ("Command {:02X}, {} bytes", command, size);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::GetKeyName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::GetKeyName (Byte key)
{
    switch (key)
    {
        case CassoLinkCodec::kKeyNone:   return "none";
        case CassoLinkCodec::kKeySpace:  return "Space";
        case CassoLinkCodec::kKeyReturn: return "Return";
        case CassoLinkCodec::kKeyEscape: return "Esc";
        case CassoLinkCodec::kKeyLeft:   return "Left arrow";
        case CassoLinkCodec::kKeyDelete: return "Delete";
        default:                         break;
    }

    if ((key & 0x7F) > ' ' && (key & 0x7F) < 0x7F)
    {
        return std::string (1, (char) (key & 0x7F));
    }

    return std::format ("code {:02X}", key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::GetErrorText
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::GetErrorText (Byte error)
{
    switch (error)
    {
        case CassoLinkHost::kErrorNone:           return "no error";
        case CassoLinkHost::kErrorWriteProtected: return "write-protected";
        case CassoLinkHost::kErrorNotFound:       return "sector not found";
        case CassoLinkHost::kErrorData:           return "bad data checksum";
        case CassoLinkHost::kErrorVerify:         return "read back differently";
        case CassoLinkHost::kErrorLink:           return "link error";
        case CassoLinkHost::kErrorDrive:          return "no disk in the drive";
        case CassoLinkHost::kErrorChanged:        return "the directory differs from the one checked";
        default:                                  return std::format ("error {:02X}", error);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::GetQuietText
//
//  A request's drive marked as a check the PC reports itself.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::GetQuietText (Byte drive)
{
    return ((drive & CassoLinkHost::kQuietDrive) != 0) ? std::string (" (check)") : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::GetSectors
//
//  A request's sector list: its count at payload[2] and the sectors after.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::GetSectors (std::span<const Byte> payload)
{
    size_t       count = payload[2];
    std::string  text  = (count == 1) ? "sector " : "sectors ";



    for (size_t at = 0; at < count && 3 + at < payload.size(); at++)
    {
        text += std::format ("{}{}", (at == 0) ? "" : ", ", payload[3 + at]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacketText::GetText
//
//  The text in quotes; each line after the first follows a slash.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkPacketText::GetText (std::span<const Byte> text)
{
    std::string  line = "\"";
    bool         gap  = false;



    for (Byte b : text)
    {
        char  ch = (char) (b & 0x7F);

        if (ch == 0)
        {
            gap = true;
            continue;
        }

        if (gap && line.size() > 1)
        {
            line += " / ";
        }

        gap   = false;
        line += (ch >= ' ' && ch < 0x7F) ? ch : '?';
    }

    return line + "\"";
}
