#include "Pch.h"

#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"
#include "Debugger/RegisterChangeSpec.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Devices/Floppy35/Floppy35Event.h"
#include "Devices/Network/W5100Registers.h"





struct NumberName
{
    Byte          number = 0;
    const char  * name   = "";
};


static constexpr NumberName  s_kProDosCalls[] =
{
    { 0x40, "ALLOC_INTERRUPT"   },
    { 0x41, "DEALLOC_INTERRUPT" },
    { 0x65, "QUIT"              },
    { 0x80, "READ_BLOCK"        },
    { 0x81, "WRITE_BLOCK"       },
    { 0x82, "GET_TIME"          },
    { 0xC0, "CREATE"            },
    { 0xC1, "DESTROY"           },
    { 0xC2, "RENAME"            },
    { 0xC3, "SET_FILE_INFO"     },
    { 0xC4, "GET_FILE_INFO"     },
    { 0xC5, "ON_LINE"           },
    { 0xC6, "SET_PREFIX"        },
    { 0xC7, "GET_PREFIX"        },
    { 0xC8, "OPEN"              },
    { 0xC9, "NEWLINE"           },
    { 0xCA, "READ"              },
    { 0xCB, "WRITE"             },
    { 0xCC, "CLOSE"             },
    { 0xCD, "FLUSH"             },
    { 0xCE, "SET_MARK"          },
    { 0xCF, "GET_MARK"          },
    { 0xD0, "SET_EOF"           },
    { 0xD1, "GET_EOF"           },
    { 0xD2, "SET_BUF"           },
    { 0xD3, "GET_BUF"           },
};


static constexpr NumberName  s_kProDosErrors[] =
{
    { 0x01, "bad call number"           },
    { 0x04, "bad parameter count"       },
    { 0x25, "interrupt table full"      },
    { 0x27, "I/O error"                 },
    { 0x28, "no device connected"       },
    { 0x2B, "write protected"           },
    { 0x2E, "disk switched"             },
    { 0x2F, "device offline"            },
    { 0x40, "invalid path"              },
    { 0x42, "too many files open"       },
    { 0x43, "invalid reference number"  },
    { 0x44, "directory not found"       },
    { 0x45, "volume not found"          },
    { 0x46, "file not found"            },
    { 0x47, "duplicate file name"       },
    { 0x48, "volume full"               },
    { 0x49, "volume directory full"     },
    { 0x4A, "incompatible file format"  },
    { 0x4B, "unsupported storage type"  },
    { 0x4C, "end of file"               },
    { 0x4D, "position out of range"     },
    { 0x4E, "file locked"               },
    { 0x50, "file is open"              },
    { 0x51, "damaged directory"         },
    { 0x52, "not a ProDOS disk"         },
    { 0x53, "invalid parameter"         },
    { 0x55, "too many volumes"          },
    { 0x56, "bad buffer address"        },
    { 0x57, "duplicate volume"          },
    { 0x5A, "damaged volume bitmap"     },
};


static constexpr NumberName  s_kDosCalls[] =
{
    { 0x01, "OPEN"     },
    { 0x02, "CLOSE"    },
    { 0x03, "READ"     },
    { 0x04, "WRITE"    },
    { 0x05, "DELETE"   },
    { 0x06, "CATALOG"  },
    { 0x07, "LOCK"     },
    { 0x08, "UNLOCK"   },
    { 0x09, "RENAME"   },
    { 0x0A, "POSITION" },
    { 0x0B, "INIT"     },
    { 0x0C, "VERIFY"   },
};


static constexpr NumberName  s_kDosErrors[] =
{
    { 0x01, "language not available" },
    { 0x02, "bad call number"        },
    { 0x03, "bad subcall number"     },
    { 0x04, "write protected"        },
    { 0x05, "end of data"            },
    { 0x06, "file not found"         },
    { 0x07, "volume mismatch"        },
    { 0x08, "I/O error"              },
    { 0x09, "disk full"              },
    { 0x0A, "file locked"            },
};


static constexpr NumberName  s_kSectorCalls[] =
{
    { 0x00, "Seek"   },
    { 0x01, "Read"   },
    { 0x02, "Write"  },
    { 0x04, "Format" },
};


static constexpr NumberName  s_kSectorErrors[] =
{
    { 0x08, "initialization error" },
    { 0x10, "write protected"      },
    { 0x20, "volume mismatch"      },
    { 0x40, "drive error"          },
    { 0x80, "read error"           },
};


struct MapBitName
{
    uint16_t      bit  = 0;
    const char  * name = "";
};


static constexpr MapBitName  s_kMapBits[] =
{
    { IoEventLog::kMap80Store,   "80STORE"                  },
    { IoEventLog::kMapRamRd,     "RAMRD"                    },
    { IoEventLog::kMapRamWrt,    "RAMWRT"                   },
    { IoEventLog::kMapIntCxRom,  "INTCXROM"                 },
    { IoEventLog::kMapAltZp,     "ALTZP"                    },
    { IoEventLog::kMapSlotC3Rom, "SLOTC3ROM"                },
    { IoEventLog::kMapAuxText,   "Auxiliary text page"      },
    { IoEventLog::kMapAuxHires,  "Auxiliary hi-res page"    },
    { IoEventLog::kMapLcRead,    "Language card RAM reads"  },
    { IoEventLog::kMapLcWrite,   "Language card RAM writes" },
    { IoEventLog::kMapLcBank2,   "Language card bank 2"     },
    { IoEventLog::kMapAltRom,    "Alternate ROM bank"       },
};


struct RegisterName
{
    Word          first = 0;
    Word          bytes = 1;
    const char  * name  = "";
};


static constexpr RegisterName  s_kCommonRegisters[] =
{
    { W5100Registers::kMr,     1, "MR"     },
    { W5100Registers::kGar,    4, "GAR"    },
    { W5100Registers::kSubr,   4, "SUBR"   },
    { W5100Registers::kShar,   6, "SHAR"   },
    { W5100Registers::kSipr,   4, "SIPR"   },
    { W5100Registers::kIr,     1, "IR"     },
    { W5100Registers::kImr,    1, "IMR"    },
    { W5100Registers::kRtr,    2, "RTR"    },
    { W5100Registers::kRcr,    1, "RCR"    },
    { W5100Registers::kRmsr,   1, "RMSR"   },
    { W5100Registers::kTmsr,   1, "TMSR"   },
    { W5100Registers::kPatr,   2, "PATR"   },
    { W5100Registers::kPtimer, 1, "PTIMER" },
    { W5100Registers::kPmagic, 1, "PMAGIC" },
    { W5100Registers::kUipr,   4, "UIPR"   },
    { W5100Registers::kUport,  2, "UPORT"  },
};


static constexpr RegisterName  s_kSocketRegisters[] =
{
    { W5100Registers::kSnMr,    1, "MR"     },
    { W5100Registers::kSnCr,    1, "CR"     },
    { W5100Registers::kSnIr,    1, "IR"     },
    { W5100Registers::kSnSr,    1, "SR"     },
    { W5100Registers::kSnPort,  2, "PORT"   },
    { W5100Registers::kSnDhar,  6, "DHAR"   },
    { W5100Registers::kSnDipr,  4, "DIPR"   },
    { W5100Registers::kSnDport, 2, "DPORT"  },
    { W5100Registers::kSnMssr,  2, "MSSR"   },
    { W5100Registers::kSnProto, 1, "PROTO"  },
    { W5100Registers::kSnTos,   1, "TOS"    },
    { W5100Registers::kSnTtl,   1, "TTL"    },
    { W5100Registers::kSnTxFsr, 2, "TX_FSR" },
    { W5100Registers::kSnTxRd,  2, "TX_RD"  },
    { W5100Registers::kSnTxWr,  2, "TX_WR"  },
    { W5100Registers::kSnRxRsr, 2, "RX_RSR" },
    { W5100Registers::kSnRxRd,  2, "RX_RD"  },
};





////////////////////////////////////////////////////////////////////////////////
//
//  FindName
//
//  The name of a number in a table, or empty.
//
////////////////////////////////////////////////////////////////////////////////

static std::string FindName (std::span<const NumberName> names, Byte number)
{
    for (const NumberName & each : names)
    {
        if (each.number == number)
        {
            return each.name;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText lookups
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::GetProDosCall  (Byte call)  { return FindName (s_kProDosCalls,   call);  }
std::string DeviceEventText::GetProDosError (Byte error) { return FindName (s_kProDosErrors,  error); }
std::string DeviceEventText::GetDosCall     (Byte call)  { return FindName (s_kDosCalls,      call);  }
std::string DeviceEventText::GetDosError    (Byte error) { return FindName (s_kDosErrors,     error); }
std::string DeviceEventText::GetSectorCall  (Byte call)  { return FindName (s_kSectorCalls,   call);  }
std::string DeviceEventText::GetSectorError (Byte error) { return FindName (s_kSectorErrors,  error); }





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::Format
//
//  What an entry's Event column lists.
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::Format (const IoEvent & entry, std::span<const Byte> bytes)
{
    constexpr Byte  kHighBit        = 0x80;
    constexpr Byte  kFirstPrintable = 0x21;
    constexpr Byte  kLastPrintable  = 0x7E;
    std::string     name            = std::string (bytes.begin(), bytes.end());
    Byte            ascii           = static_cast<Byte> (entry.value & ~kHighBit);



    switch (entry.kind)
    {
    case IoEventKind::NetworkRegister:
        return std::format ("{} = ${:02X}", GetNetworkRegister (entry.block), entry.value);

    case IoEventKind::NetworkCommand:
        return FormatCommand (entry);

    case IoEventKind::NetworkDhcp:
        return FormatDhcp (entry);

    case IoEventKind::BlockDrive:
        return FormatBlockDrive (entry);

    case IoEventKind::Floppy35:
        return FormatFloppy35 (entry);

    case IoEventKind::ProDosCall:
        return FormatProDosCall (entry, name);

    case IoEventKind::ProDosError:
        return FormatFailure (FormatNumber (GetProDosCall (entry.command), "Call", entry.command), entry.value, GetProDosError (entry.value));

    case IoEventKind::DosFileCall:
        return FormatDosCall (entry, name);

    case IoEventKind::DosFileError:
        return FormatFailure (FormatNumber (GetDosCall (entry.command), "Call", entry.command), entry.value, GetDosError (entry.value));

    case IoEventKind::DosSectorCall:
        return std::format ("{} track {}, sector {}, drive {}", FormatNumber (GetSectorCall (entry.command), "Command", entry.command), entry.reg, entry.lines, entry.chip);

    case IoEventKind::DosSectorError:
        return FormatFailure (FormatNumber (GetSectorCall (entry.command), "Command", entry.command), entry.value, GetSectorError (entry.value));

    case IoEventKind::DosReturn:
        return FormatReturn (entry);

    case IoEventKind::MemorySwitch:
        return FormatMapBits (entry.turnedOn, entry.turnedOff);

    case IoEventKind::Apple3Register:
        switch (static_cast<ChangedRegister> (entry.chip))
        {
        case ChangedRegister::Environment: return std::format ("Environment ${:02X} to ${:02X}", entry.reg, entry.value);
        case ChangedRegister::ZeroPage:    return std::format ("Zero page ${:02X} to ${:02X}",   entry.reg, entry.value);
        default:                           return std::format ("Bank {} to {}",                  entry.reg, entry.value);
        }

    case IoEventKind::InterruptOn:
        return "Requested an interrupt" + (GetMovement (entry).empty() ? std::string() : ", " + GetMovement (entry));

    case IoEventKind::InterruptOff:
        return "Ended the request";

    case IoEventKind::InterruptTaken:
        return FormatTaken (entry);

    case IoEventKind::PrinterByte:
        return (ascii >= kFirstPrintable && ascii <= kLastPrintable) ? std::format ("Wrote ${:02X}, {}", entry.value, static_cast<char> (ascii))
                                                                     : std::format ("Wrote ${:02X}", entry.value);

    case IoEventKind::MouseMoved:
        switch (entry.value)
        {
        case IoEventLog::kMouseRight: return "Moved right";
        case IoEventLog::kMouseLeft:  return "Moved left";
        case IoEventLog::kMouseDown:  return "Moved down";
        default:                      return "Moved up";
        }

    case IoEventKind::MouseInterrupts:
        return std::format ("{} interrupts {}", (entry.reg == 0) ? "Movement" : "VBL", (entry.value != 0) ? "on" : "off");

    case IoEventKind::TapeOut:
        return std::format ("Output {}", (entry.value != 0) ? "high" : "low");

    case IoEventKind::TapeIn:
        return std::format ("Input {}", (entry.value != 0) ? "high" : "low");

    case IoEventKind::ClockRead:
        return "Read " + name;

    default:
        return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::GetMovement
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::GetMovement (const IoEvent & entry)
{
    static constexpr std::array<std::pair<Byte, const char *>, 4>  kDirections =
    { {
        { IoEventLog::kMouseLeft,  "left"  },
        { IoEventLog::kMouseRight, "right" },
        { IoEventLog::kMouseUp,    "up"    },
        { IoEventLog::kMouseDown,  "down"  },
    } };
    std::string  text;



    if (entry.kind != IoEventKind::InterruptOn || static_cast<IrqDevice> (entry.chip) != IrqDevice::MouseMovement)
    {
        return text;
    }

    for (const auto & [direction, name] : kDirections)
    {
        if (((entry.value >> direction) & 1) != 0)
        {
            text += (text.empty() ? "moved " : " and ") + std::string (name);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::GetHandler
//
////////////////////////////////////////////////////////////////////////////////

Word DeviceEventText::GetHandler (const IoEvent & entry)
{
    return (entry.turnedOff != 0) ? entry.turnedOff : entry.turnedOn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatTaken
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatTaken (const IoEvent & entry)
{
    std::string  text = std::format ("Took an {} at ${:04X}", (entry.value != 0) ? "NMI" : "IRQ", entry.address);



    return (GetHandler (entry) != 0) ? text + std::format (", handler ${:04X}", GetHandler (entry)) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::GetSource
//
//  What the Source column lists; the slot has a column too.
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::GetSource (const IoEvent & entry)
{
    IoEvent  call;



    switch (entry.kind)
    {
    case IoEventKind::BlockDrive:
        switch (static_cast<BlockDeviceKind> (entry.control))
        {
        case BlockDeviceKind::Scsi:    return std::format ("SCSI ID {}", entry.chip);
        case BlockDeviceKind::ProFile: return "ProFile";
        case BlockDeviceKind::Sider:   return std::format ("Sider drive {}", entry.chip + 1);
        default:                       return std::format ("SmartPort unit {}", entry.chip);
        }

    case IoEventKind::Floppy35:
        return std::format ("3.5-inch drive {}", entry.chip + 1);

    case IoEventKind::ProDosCall:
    case IoEventKind::ProDosError:
        return "ProDOS";

    case IoEventKind::DosFileCall:
    case IoEventKind::DosFileError:
        return "DOS 3.3";

    case IoEventKind::DosSectorCall:
    case IoEventKind::DosSectorError:
        return "RWTS";

    case IoEventKind::DosData:
    case IoEventKind::DosReturn:
        call.kind = static_cast<IoEventKind> (entry.control);
        return (call.kind != IoEventKind::DosData && call.kind != IoEventKind::DosReturn) ? GetSource (call) : std::string();

    case IoEventKind::InterruptOn:
    case IoEventKind::InterruptOff:
        switch (static_cast<IrqDevice> (entry.chip))
        {
        case IrqDevice::Serial:        return (entry.slot > 0) ? "Serial card" : (entry.reg > 0) ? std::format ("Serial port {}", entry.reg) : "Serial port";
        case IrqDevice::Mockingboard:  return std::format ("Mockingboard 6522 {}", entry.reg);
        case IrqDevice::MouseMovement: return "Mouse movement";
        case IrqDevice::MouseVbl:      return "Mouse VBL";
        case IrqDevice::Network:       return "Uthernet II";
        case IrqDevice::SystemVia:     return (entry.reg == 1) ? "VIA D" : "VIA E";
        default:                       return "Unknown";
        }

    case IoEventKind::InterruptTaken:
        return "CPU";

    case IoEventKind::PrinterByte:
        return "Printer";

    case IoEventKind::MouseMoved:
    case IoEventKind::MouseInterrupts:
        return "Mouse";

    case IoEventKind::TapeOut:
    case IoEventKind::TapeIn:
        return "Cassette";

    case IoEventKind::ClockRead:
        return (entry.chip == IoEventLog::kThunderClock) ? "ThunderClock" : "No-Slot Clock";

    default:
        return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::HasAddress
//
//  Whether the entry is for an access or a call at an address.
//
////////////////////////////////////////////////////////////////////////////////

bool DeviceEventText::HasAddress (const IoEvent & entry)
{
    return entry.address != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::HasInstruction
//
//  An interrupt request comes from a timer or a line and not from the
//  program, so it has no instruction. A replay puts a tape's level back
//  ahead of the instruction that reads it, so that entry has no
//  instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool DeviceEventText::HasInstruction (const IoEvent & entry)
{
    switch (entry.kind)
    {
    case IoEventKind::MemorySwitch:
    case IoEventKind::InterruptOff:
    case IoEventKind::PrinterByte:
    case IoEventKind::MouseInterrupts:
    case IoEventKind::TapeOut:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::GetNetworkRegister
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::GetNetworkRegister (uint32_t address)
{
    bool                           isSocket = address >= W5100Registers::kSocketBase && address < W5100Registers::kSocketEnd;
    uint32_t                       offset   = isSocket ? (address - W5100Registers::kSocketBase) % W5100Registers::kSocketStride : address;
    std::string                    prefix   = isSocket ? std::format ("S{}_", (address - W5100Registers::kSocketBase) / W5100Registers::kSocketStride) : std::string();
    std::span<const RegisterName>  names    = isSocket ? std::span<const RegisterName> (s_kSocketRegisters) : std::span<const RegisterName> (s_kCommonRegisters);



    for (const RegisterName & each : names)
    {
        if (offset >= each.first && offset < static_cast<uint32_t> (each.first + each.bytes))
        {
            return prefix + each.name + ((each.bytes > 1) ? std::format ("{}", offset - each.first) : std::string());
        }
    }

    return std::format ("${:04X}", address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatBlockDrive
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatBlockDrive (const IoEvent & entry)
{
    static constexpr const char *  kOps[]   = { "Status", "Read", "Write", "Format", "Control", "Initialize", "Spin up", "Seek", "Attach", "Eject" };
    BlockDeviceOp                  op       = static_cast<BlockDeviceOp> (entry.reg);
    bool                           hasBlock = op == BlockDeviceOp::Read || op == BlockDeviceOp::Write || op == BlockDeviceOp::Seek;
    std::string                    text     = (entry.reg < std::size (kOps)) ? kOps[entry.reg] : "Unknown";



    if (hasBlock && entry.length > 1)
    {
        text += std::format (" blocks {}-{}", entry.block, entry.block + entry.length - 1);
    }
    else if (hasBlock)
    {
        text += std::format (" block {}", entry.block);
    }

    if (entry.value != 0)
    {
        text += std::format (", error ${:02X}", entry.value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::GetFloppyBlock
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DeviceEventText::GetFloppyBlock (int track, int side, int sector)
{
    constexpr int  kZoneTracks   = 16;
    constexpr int  kOuterSectors = 12;
    constexpr int  kSides        = 2;
    int            block         = 0;



    for (int i = 0; i < track; i++)
    {
        block += kSides * (kOuterSectors - i / kZoneTracks);
    }

    return (uint32_t) (block + side * (kOuterSectors - track / kZoneTracks) + sector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatFloppy35
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatFloppy35 (const IoEvent & entry)
{
    std::string  place = std::format ("block {} (track {}, side {}, sector {})", GetFloppyBlock (entry.value, entry.lines, entry.command), entry.value, entry.lines, entry.command);



    switch (static_cast<Floppy35Op> (entry.reg))
    {
    case Floppy35Op::MotorOn:     return "Motor on";
    case Floppy35Op::MotorOff:    return "Motor off";
    case Floppy35Op::Step:        return std::format ("Step to track {}", entry.value);
    case Floppy35Op::Side:        return std::format ("Select side {}", entry.lines);
    case Floppy35Op::Eject:       return "Eject";
    case Floppy35Op::Insert:      return "Insert";
    case Floppy35Op::AddressMark: return "Passed " + place;
    case Floppy35Op::DataRead:    return "Read " + place;
    case Floppy35Op::DataWrite:   return "Write " + place;
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatProDosCall
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatProDosCall (const IoEvent & entry, const std::string & path)
{
    std::string  text = FormatNumber (GetProDosCall (entry.command), "Call", entry.command);



    switch (entry.command)
    {
    case 0x80:
    case 0x81:
        return std::format ("{} {}, unit ${:02X}", text, entry.block, entry.reg);

    case 0xC5:
        return std::format ("{} unit ${:02X}", text, entry.reg);

    case 0xCA:
    case 0xCB:
        return std::format ("{} file {}, {} bytes", text, entry.reg, entry.block);

    case 0xCE:
    case 0xD0:
        return std::format ("{} file {}, {}", text, entry.reg, entry.block);

    case 0xC9:
    case 0xCC:
    case 0xCD:
    case 0xCF:
    case 0xD1:
    case 0xD2:
    case 0xD3:
        return std::format ("{} file {}", text, entry.reg);

    default:
        return path.empty() ? text : text + " " + path;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatDosCall
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatDosCall (const IoEvent & entry, const std::string & name)
{
    std::string  text = FormatNumber (GetDosCall (entry.command), "Call", entry.command);



    if (!name.empty())
    {
        text += " " + name;
    }

    if (entry.block > 0)
    {
        text += std::format (" {} bytes", entry.block);
    }

    if (entry.chip > 0)
    {
        text += std::format (", drive {}", entry.chip);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatReturn
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatReturn (const IoEvent & entry)
{
    switch (static_cast<IoEventKind> (entry.control))
    {
    case IoEventKind::ProDosCall:  return FormatNumber (GetProDosCall (entry.command), "Call",    entry.command) + " done";
    case IoEventKind::DosFileCall: return FormatNumber (GetDosCall    (entry.command), "Call",    entry.command) + " done";
    default:                       return FormatNumber (GetSectorCall (entry.command), "Command", entry.command) + " done";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatMapBits
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatMapBits (uint16_t turnedOn, uint16_t turnedOff)
{
    std::string  text;
    std::string  name;



    for (const MapBitName & each : s_kMapBits)
    {
        if (((turnedOn | turnedOff) & each.bit) == 0)
        {
            continue;
        }

        name = each.name;

        //  A switch's name is all capitals; the others are phrases, with a
        //  capital only at the start of the row.
        if (!text.empty() && std::islower (static_cast<unsigned char> (name[1])))
        {
            name[0] = static_cast<char> (std::tolower (static_cast<unsigned char> (name[0])));
        }

        text += std::format ("{}{} {}", text.empty() ? "" : ", ", name, ((turnedOn & each.bit) != 0) ? "on" : "off");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatCommand
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatCommand (const IoEvent & entry)
{
    const char  * protocol = "socket";



    switch (entry.reg)
    {
    case W5100Registers::kProtocolTcp:    protocol = "TCP";    break;
    case W5100Registers::kProtocolUdp:    protocol = "UDP";    break;
    case W5100Registers::kProtocolIpRaw:  protocol = "IP";     break;
    case W5100Registers::kProtocolMacRaw: protocol = "MACRAW"; break;
    default:                                                   break;
    }

    switch (entry.value)
    {
    case W5100Registers::kCmdOpen:       return std::format ("Open {}, port {}", protocol, entry.length);
    case W5100Registers::kCmdListen:     return std::format ("Listen on port {}", entry.length);
    case W5100Registers::kCmdConnect:    return std::format ("Connect to {}:{}", FormatIp (entry.block), entry.length);
    case W5100Registers::kCmdDisconnect: return "Disconnect";
    case W5100Registers::kCmdClose:      return "Close";
    default:                             return std::format ("Command ${:02X}", entry.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatDhcp
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatDhcp (const IoEvent & entry)
{
    static constexpr const char *  kTypes[] = { "message", "discover", "offer", "request", "decline", "acknowledge", "refuse", "release", "inform" };
    std::string                    text     = std::format ("DHCP {}", (entry.value < std::size (kTypes)) ? kTypes[entry.value] : kTypes[0]);



    return (entry.block != 0) ? text + ", " + FormatIp (entry.block) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatIp
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceEventText::FormatIp (uint32_t address)
{
    return std::format ("{}.{}.{}.{}", (address >> 24) & 0xFF, (address >> 16) & 0xFF, (address >> 8) & 0xFF, address & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatNumber
//
////////////////////////////////////////////////////////////////////////////////
std::string DeviceEventText::FormatNumber (const std::string & name, const char * kind, Byte number)
{
    return name.empty() ? std::format ("{} ${:02X}", kind, number) : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceEventText::FormatFailure
//
////////////////////////////////////////////////////////////////////////////////
std::string DeviceEventText::FormatFailure (const std::string & call, Byte error, const std::string & meaning)
{
    return std::format ("{} failed: ${:02X}{}{}", call, error, meaning.empty() ? "" : ", ", meaning);
}
