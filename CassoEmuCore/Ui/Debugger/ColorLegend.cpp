#include "Pch.h"

#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"
#include "Ui/Debugger/HeatStrip.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetEntries
//
//  Each pane's lines together, in the order its info button lists them.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<ColorLegend::Entry> & ColorLegend::GetEntries()
{
    static const std::vector<Entry>  kEntries =
    {
        { Pane::Disassembly,    Meaning::PcMarker,          Swatch::Marker  },
        { Pane::Disassembly,    Meaning::PcRow,             Swatch::Row     },
        { Pane::Disassembly,    Meaning::NavigatedRow,      Swatch::Row     },
        { Pane::Disassembly,    Meaning::TargetRow,         Swatch::Row     },
        { Pane::Disassembly,    Meaning::BranchTaken,       Swatch::Line    },
        { Pane::Disassembly,    Meaning::BranchNotTaken,    Swatch::Line    },
        { Pane::Disassembly,    Meaning::BreakpointEnabled, Swatch::Dot     },
        { Pane::Disassembly,    Meaning::BreakpointDisabled,Swatch::Ring    },
        { Pane::Disassembly,    Meaning::BreakpointHover,   Swatch::Dot     },
        { Pane::Disassembly,    Meaning::Changed,           Swatch::Text    },
        { Pane::Disassembly,    Meaning::Annotation,        Swatch::Text    },
        { Pane::Disassembly,    Meaning::Result,            Swatch::Text    },
        { Pane::PCode,          Meaning::PcMarker,          Swatch::Marker  },
        { Pane::PCode,          Meaning::PcRow,             Swatch::Row     },
        { Pane::PCode,          Meaning::JumpTarget,        Swatch::Row     },
        { Pane::PCode,          Meaning::JumpTaken,         Swatch::Line    },
        { Pane::PCode,          Meaning::JumpNotTaken,      Swatch::Line    },
        { Pane::PCode,          Meaning::BreakpointEnabled, Swatch::Dot     },
        { Pane::PCode,          Meaning::BreakpointDisabled,Swatch::Ring    },
        { Pane::PCode,          Meaning::BreakpointHover,   Swatch::Dot     },
        { Pane::PCode,          Meaning::Annotation,        Swatch::Text    },
        { Pane::PCode,          Meaning::Result,            Swatch::Text    },
        { Pane::Source,         Meaning::PcRow,             Swatch::Row     },
        { Pane::Source,         Meaning::BreakpointEnabled, Swatch::Dot     },
        { Pane::Source,         Meaning::BreakpointDisabled,Swatch::Ring    },
        { Pane::Source,         Meaning::Result,            Swatch::Text    },
        { Pane::Registers,      Meaning::Changed,           Swatch::Text    },
        { Pane::Watch,          Meaning::Changed,           Swatch::Text    },
        { Pane::Watch,          Meaning::DisabledWatch,     Swatch::Text    },
        { Pane::Stack,          Meaning::Changed,           Swatch::Text    },
        { Pane::CallStack,      Meaning::UnverifiedFrame,   Swatch::Text    },
        { Pane::CallStack,      Meaning::LastReturn,        Swatch::Text    },
        { Pane::Memory,         Meaning::Changed,           Swatch::Text    },
        { Pane::Memory,         Meaning::RomByte,           Swatch::Text    },
        { Pane::Memory,         Meaning::IoByte,            Swatch::Text    },
        { Pane::Memory,         Meaning::MemoryUnread,      Swatch::Text    },
        { Pane::Memory,         Meaning::LcBank1Box,        Swatch::Outline },
        { Pane::Memory,         Meaning::LcBank2Box,        Swatch::Outline },
        { Pane::Memory,         Meaning::AuxBox,            Swatch::Outline },
        { Pane::MemoryMap,      Meaning::MapMain,           Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapAux,            Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapLcBank1,        Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapLcBank2,        Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapRom,            Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapSlotRom,        Swatch::Fill    },
        { Pane::MemoryMap,      Meaning::MapIo,             Swatch::Fill    },
        { Pane::BankedMemoryMap, Meaning::MapSystemBank,    Swatch::Fill    },
        { Pane::BankedMemoryMap, Meaning::MapBank,          Swatch::Fill    },
        { Pane::BankedMemoryMap, Meaning::MapRom,           Swatch::Fill    },
        { Pane::BankedMemoryMap, Meaning::MapIo,            Swatch::Fill    },
        { Pane::BankedMemoryMap, Meaning::MapProtectedRam,  Swatch::Fill    },
        { Pane::HeatMap,        Meaning::HeatCode,          Swatch::Ramp    },
        { Pane::HeatMap,        Meaning::HeatRead,          Swatch::Ramp    },
        { Pane::HeatMap,        Meaning::HeatWrite,         Swatch::Ramp    },
        { Pane::HeatMap,        Meaning::HeatUnwritten,     Swatch::Ramp    },
        { Pane::HeatMap,        Meaning::HeatSymbol,        Swatch::Fill    },
        { Pane::HeatMap,        Meaning::HeatPc,            Swatch::Outline },
        { Pane::HeatMap,        Meaning::HeatStack,         Swatch::Outline },
        { Pane::HeatMap,        Meaning::HeatBreakpoint,    Swatch::Outline },
        { Pane::HeatMap,        Meaning::HeatReadWatch,     Swatch::Outline },
        { Pane::HeatMap,        Meaning::HeatWriteWatch,    Swatch::Outline },
        { Pane::HeatMapBlend,   Meaning::HeatCode,          Swatch::Ramp    },
        { Pane::HeatMapBlend,   Meaning::HeatRead,          Swatch::Ramp    },
        { Pane::HeatMapBlend,   Meaning::HeatWrite,         Swatch::Ramp    },
        { Pane::HeatMapBlend,   Meaning::HeatSelfModifying, Swatch::Ramp    },
        { Pane::HeatMapBlend,   Meaning::HeatUnwritten,     Swatch::Ramp    },
        { Pane::HeatMapBlend,   Meaning::HeatSymbol,        Swatch::Fill    },
        { Pane::HeatMapBlend,   Meaning::HeatPc,            Swatch::Outline },
        { Pane::HeatMapBlend,   Meaning::HeatStack,         Swatch::Outline },
        { Pane::HeatMapBlend,   Meaning::HeatBreakpoint,    Swatch::Outline },
        { Pane::HeatMapBlend,   Meaning::HeatReadWatch,     Swatch::Outline },
        { Pane::HeatMapBlend,   Meaning::HeatWriteWatch,    Swatch::Outline },
        { Pane::HeatMapCode,    Meaning::HeatCode,          Swatch::Ramp    },
        { Pane::HeatMapCode,    Meaning::HeatSymbol,        Swatch::Fill    },
        { Pane::HeatMapCode,    Meaning::HeatPc,            Swatch::Outline },
        { Pane::HeatMapCode,    Meaning::HeatStack,         Swatch::Outline },
        { Pane::HeatMapCode,    Meaning::HeatBreakpoint,    Swatch::Outline },
        { Pane::HeatMapCode,    Meaning::HeatReadWatch,     Swatch::Outline },
        { Pane::HeatMapCode,    Meaning::HeatWriteWatch,    Swatch::Outline },
        { Pane::HeatMapData,    Meaning::HeatRead,          Swatch::Ramp    },
        { Pane::HeatMapData,    Meaning::HeatWrite,         Swatch::Ramp    },
        { Pane::HeatMapData,    Meaning::HeatUnwritten,     Swatch::Ramp    },
        { Pane::HeatMapData,    Meaning::HeatSymbol,        Swatch::Fill    },
        { Pane::HeatMapData,    Meaning::HeatPc,            Swatch::Outline },
        { Pane::HeatMapData,    Meaning::HeatStack,         Swatch::Outline },
        { Pane::HeatMapData,    Meaning::HeatBreakpoint,    Swatch::Outline },
        { Pane::HeatMapData,    Meaning::HeatReadWatch,     Swatch::Outline },
        { Pane::HeatMapData,    Meaning::HeatWriteWatch,    Swatch::Outline },
        { Pane::HeatMapChanged,Meaning::HeatChanged,       Swatch::Ramp    },
        { Pane::HeatMapChanged,Meaning::HeatSymbol,        Swatch::Fill    },
        { Pane::HeatMapChanged,Meaning::HeatPc,            Swatch::Outline },
        { Pane::HeatMapChanged,Meaning::HeatStack,         Swatch::Outline },
        { Pane::HeatMapChanged,Meaning::HeatBreakpoint,    Swatch::Outline },
        { Pane::HeatMapChanged,Meaning::HeatReadWatch,     Swatch::Outline },
        { Pane::HeatMapChanged,Meaning::HeatWriteWatch,    Swatch::Outline },
        { Pane::DiskHead,       Meaning::HeadMotorOff,      Swatch::Fill    },
        { Pane::DiskHead,       Meaning::HeadMoving,        Swatch::Fill    },
        { Pane::DiskHead,       Meaning::HeadSettled,       Swatch::Fill    },
        { Pane::DiskHead,       Meaning::LampLit,           Swatch::Fill    },
        { Pane::Breakpoints,    Meaning::BreakpointEnabled, Swatch::Dot     },
        { Pane::Breakpoints,    Meaning::BreakpointDisabled,Swatch::Ring    },
        { Pane::StatusBar,      Meaning::HistoryEmpty,      Swatch::Fill    },
        { Pane::StatusBar,      Meaning::HistoryFull,       Swatch::Fill    },
    };



    return kEntries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetEntriesFor
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ColorLegend::Entry> ColorLegend::GetEntriesFor (Pane pane)
{
    std::vector<Entry>  entries;



    for (const Entry & entry : GetEntries())
    {
        if (entry.pane == pane)
        {
            entries.push_back (entry);
        }
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetPaneTitle
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ColorLegend::GetPaneTitle (Pane pane)
{
    switch (pane)
    {
    case Pane::Disassembly: return L"Disassembly";
    case Pane::PCode:       return L"P-code";
    case Pane::Source:      return L"Source";
    case Pane::Registers:   return L"Registers";
    case Pane::Watch:       return L"Watch";
    case Pane::Stack:       return L"Stack";
    case Pane::CallStack:   return L"Call stack";
    case Pane::Memory:      return L"Memory";
    case Pane::MemoryMap:
    case Pane::BankedMemoryMap: return L"Memory map";
    case Pane::HeatMap:
    case Pane::HeatMapBlend:
    case Pane::HeatMapCode:
    case Pane::HeatMapData:
    case Pane::HeatMapChanged: return L"Heat map";
    case Pane::DiskHead:    return L"Disk head";
    case Pane::Breakpoints: return L"Breakpoints";
    case Pane::StatusBar:   return L"Status bar";
    case Pane::SoftStack:   return L"Soft stack";
    case Pane::SoftRegisters: return L"Imaginary registers";
    case Pane::Count:       break;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetPaneNote
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ColorLegend::GetPaneNote (Pane pane)
{
    const wchar_t  * note = nullptr;



    switch (pane)
    {
    case Pane::SoftStack:
        note = L"llvm-mos puts a function's locals on the soft stack only when the function can be reentered, such as a recursive "
               L"function. Other functions' locals have fixed addresses, so they have no frame here.";
        break;

    case Pane::SoftRegisters:
        note = L"llvm-mos treats bytes in zero page as extra registers, because the 6502 has only A, X, and Y. RC0 to RC31 are "
               L"single bytes, and RS0 to RS15 each pair two of them for a 16-bit pointer. Functions pass arguments and return "
               L"values in them, and RS0 is the soft stack pointer.";
        break;

    default:
        break;
    }

    return note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetHeatMapPane
//
//  Blend changes the colors only in the All view, where an address both run
//  as code and written takes the self-modifying color. The Code view draws
//  executes alone, Data reads and writes, and Changed the writes that stored
//  a different value.
//
////////////////////////////////////////////////////////////////////////////////

ColorLegend::Pane ColorLegend::GetHeatMapPane (HeatMapOptions::View view, bool isBlend)
{
    switch (view)
    {
    case HeatMapOptions::View::Code:    return Pane::HeatMapCode;
    case HeatMapOptions::View::Data:    return Pane::HeatMapData;
    case HeatMapOptions::View::Changed: return Pane::HeatMapChanged;
    case HeatMapOptions::View::All:     break;
    }

    return isBlend ? Pane::HeatMapBlend : Pane::HeatMap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ColorLegend::GetText (Meaning meaning)
{
    switch (meaning)
    {
    case Meaning::PcMarker:           return L"Next instruction to run (PC); drag it to set the next statement";
    case Meaning::PcRow:              return L"Next instruction to run (PC)";
    case Meaning::NavigatedRow:       return L"Line brought into view by Go to, the call stack, or a branch arrow";
    case Meaning::TargetRow:          return L"Where the branch at the PC goes";
    case Meaning::BranchTaken:        return L"Branch taken: the flags as they stand send the PC to the target";
    case Meaning::BranchNotTaken:     return L"Branch not taken: the flags as they stand fall through";
    case Meaning::JumpTarget:         return L"Where the next instruction jumps to";
    case Meaning::JumpTaken:          return L"Jump that will be taken";
    case Meaning::JumpNotTaken:       return L"Jump that won't be taken";
    case Meaning::BreakpointEnabled:  return L"Breakpoint";
    case Meaning::BreakpointDisabled: return L"Disabled breakpoint";
    case Meaning::BreakpointHover:    return L"Click to set a breakpoint here";
    case Meaning::Changed:            return L"Changed since the last stop";
    case Meaning::Annotation:         return L"What this instruction reads";
    case Meaning::Result:             return L"Result: what this instruction leaves behind";
    case Meaning::DisabledWatch:      return L"Disabled watch";
    case Meaning::UnverifiedFrame:    return L"Unverified frame: it may no longer be a live call";
    case Meaning::LastReturn:         return L"Last return: the call has returned and left the stack";
    case Meaning::RomByte:            return L"ROM, and the box around it";
    case Meaning::IoByte:             return L"I/O, and the box around it";
    case Meaning::LcBank1Box:         return L"Language Card bank 1 RAM";
    case Meaning::LcBank2Box:         return L"Language Card bank 2 RAM";
    case Meaning::AuxBox:             return L"Aux RAM";
    case Meaning::MapMain:            return L"Main RAM";
    case Meaning::MapAux:             return L"Aux RAM";
    case Meaning::MapLcBank1:         return L"Language Card bank 1";
    case Meaning::MapLcBank2:         return L"Language Card bank 2";
    case Meaning::MapRom:             return L"ROM";
    case Meaning::MapSlotRom:         return L"Slot ROM";
    case Meaning::MapIo:              return L"I/O";
    case Meaning::MapSystemBank:      return L"System bank";
    case Meaning::MapBank:            return L"Numbered bank, with its number";
    case Meaning::MapProtectedRam:    return L"Write-protected RAM: writes are ignored";
    case Meaning::HeatCode:           return L"Run as code";
    case Meaning::HeatRead:           return L"Read";
    case Meaning::HeatWrite:          return L"Written";
    case Meaning::HeatSelfModifying:  return L"Self-modifying: run as code and written, with Blend on";
    case Meaning::HeatSymbol:         return L"Has a symbol";
    case Meaning::HeatPc:             return L"PC";
    case Meaning::HeatStack:          return L"Stack pointer";
    case Meaning::HeatBreakpoint:     return L"Breakpoint";
    case Meaning::HeatReadWatch:      return L"Read data breakpoint, or the read half of a read and write one";
    case Meaning::HeatWriteWatch:     return L"Write data breakpoint, or the write half of a read and write one";
    case Meaning::HeadMotorOff:       return L"Head, with the motor off";
    case Meaning::HeadMoving:         return L"Head stepping to a track";
    case Meaning::HeadSettled:        return L"Head settled on its track";
    case Meaning::LampLit:            return L"Phase magnet or motor on";
    case Meaning::HistoryEmpty:       return L"History buffer empty";
    case Meaning::HistoryFull:        return L"History buffer full; the oldest history makes room";
    case Meaning::HeatUnwritten:      return L"Read before written: RAM read before anything wrote it since power-on";
    case Meaning::HeatChanged:        return L"Value changed: a write that stored a different value";
    case Meaning::MemoryUnread:       return L"Not read yet: shown when the window has read it";
    case Meaning::Count:              break;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ColorLegend::GetLabel (Meaning meaning)
{
    std::wstring  text  = GetText (meaning);
    size_t        colon = text.find (L':');



    return (colon == std::wstring::npos) ? text : text.substr (0, colon);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetArgb
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ColorLegend::GetArgb (Meaning meaning, const Palette & palette)
{
    switch (meaning)
    {
    case Meaning::PcMarker:           return palette.pcMarker;
    case Meaning::PcRow:              return palette.text.pcRow;
    case Meaning::NavigatedRow:       return palette.text.navigatedRow;
    case Meaning::TargetRow:          return palette.text.targetRow;
    case Meaning::BranchTaken:        return palette.pcMarker;
    case Meaning::BranchNotTaken:     return palette.disabled;
    case Meaning::JumpTarget:         return palette.text.targetRow;
    case Meaning::JumpTaken:          return palette.pcMarker;
    case Meaning::JumpNotTaken:       return palette.disabled;
    case Meaning::BreakpointEnabled:  return palette.breakpoint;
    case Meaning::BreakpointDisabled: return palette.breakpoint;
    case Meaning::BreakpointHover:    return palette.muted;
    case Meaning::Changed:            return palette.text.changed;
    case Meaning::Annotation:         return palette.text.annotation;
    case Meaning::Result:             return palette.text.result;
    case Meaning::DisabledWatch:      return palette.muted;
    case Meaning::UnverifiedFrame:    return palette.muted;
    case Meaning::LastReturn:         return palette.muted;
    case Meaning::RomByte:            return palette.text.rom;
    case Meaning::IoByte:             return palette.text.io;
    case Meaning::LcBank1Box:         return palette.text.mapLcBank1;
    case Meaning::LcBank2Box:         return palette.text.mapLcBank2;
    case Meaning::AuxBox:             return palette.text.mapAux;
    case Meaning::MapMain:            return palette.text.mapMain;
    case Meaning::MapAux:             return palette.text.mapAux;
    case Meaning::MapLcBank1:         return palette.text.mapLcBank1;
    case Meaning::MapLcBank2:         return palette.text.mapLcBank2;
    case Meaning::MapRom:             return palette.text.mapRom;
    case Meaning::MapSlotRom:         return palette.text.mapSlotRom;
    case Meaning::MapIo:              return palette.text.mapIo;
    case Meaning::MapSystemBank:      return MemoryMapBar::GetSourceColor (MemorySource::SystemBank);
    case Meaning::MapBank:            return MemoryMapBar::GetSourceColor (MemorySource::Bank);
    case Meaning::MapProtectedRam:    return MemoryMapBar::GetSourceColor (MemorySource::ProtectedRam);
    case Meaning::HeatCode:
    case Meaning::HeatRead:
    case Meaning::HeatWrite:          return GetRampStops (meaning, palette).back();
    case Meaning::HeatSelfModifying:  return palette.text.heatSelfModifying;
    case Meaning::HeatSymbol:         return DxuiColor::Mix (palette.text.heatCold | 0xFF000000u, palette.text.syntax.symbol | 0xFF000000u, HeatMapCells::kSymbolTint);
    case Meaning::HeatPc:             return palette.pcMarker;
    case Meaning::HeatStack:          return palette.text.heatStack;
    case Meaning::HeatBreakpoint:     return palette.breakpoint;
    case Meaning::HeatReadWatch:      return palette.text.heatReadWatch;
    case Meaning::HeatWriteWatch:     return palette.text.heatWriteWatch;
    case Meaning::HeadMotorOff:       return palette.muted;
    case Meaning::HeadMoving:         return palette.flash;
    case Meaning::HeadSettled:        return palette.accent;
    case Meaning::LampLit:            return palette.accent;
    case Meaning::HistoryEmpty:       return palette.meterEmpty;
    case Meaning::HistoryFull:        return palette.meterFull;
    case Meaning::HeatUnwritten:      return palette.text.heatUnwritten;
    case Meaning::HeatChanged:        return palette.text.heatChanged;
    case Meaning::MemoryUnread:       return palette.text.muted;
    case Meaning::Count:              break;
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetBranchTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ColorLegend::GetBranchTip (const std::string & instruction, bool isTaken)
{
    return std::format (L"This {} {}", GetTransferNoun (instruction), isTaken ? L"will be taken" : L"won't be taken");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetTakenBranchTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ColorLegend::GetTakenBranchTip (const std::string & instruction)
{
    return std::format (L"This {} was taken", GetTransferNoun (instruction));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetTransferNoun
//
//  "jump" for JMP, "call" for JSR, and "branch" for the rest, including an
//  instruction not known because its line is out of view.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ColorLegend::GetTransferNoun (const std::string & instruction)
{
    std::string  mnemonic;



    for (char ch : instruction)
    {
        if (ch == ' ' || ch == '\t')
        {
            if (!mnemonic.empty())
            {
                break;
            }

            continue;
        }

        mnemonic += (char) std::toupper ((unsigned char) ch);
    }

    if (mnemonic == "JMP")
    {
        return L"jump";
    }

    return (mnemonic == "JSR") ? L"call" : L"branch";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetHistoryMeterTip
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ColorLegend::GetHistoryMeterTip()
{
    return L"History buffer used: green while empty, blending to blue as it fills";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::MakeSwatchIcon
//
//  Each pixel's coverage of the shape, worked out from its distance to the
//  shape's edge, is its alpha: a dot and a ring are measured from the
//  center, a square, its outline and a line from their sides. A Ramp is the
//  square, its color mixed across from `fromArgb` to `argb`.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiIconImage> ColorLegend::MakeSwatchIcon (Swatch swatch, uint32_t argb, uint32_t fromArgb)
{
    constexpr float  kRadius  = 20.0f;
    constexpr float  kRing    = 5.0f;
    constexpr float  kHalfBar = 4.0f;
    constexpr float  kEdge    = 0.5f;
    constexpr float  kOpaque  = 255.0f;
    auto             image    = std::make_shared<DxuiIconImage>();
    float            half     = (float) kSwatchPx * 0.5f;



    image->width  = kSwatchPx;
    image->height = kSwatchPx;
    image->bgraPremul.assign ((size_t) (kSwatchPx * kSwatchPx), 0u);

    for (int y = 0; y < kSwatchPx; y++)
    {
        for (int x = 0; x < kSwatchPx; x++)
        {
            float     dx    = x + kEdge - half;
            float     dy    = y + kEdge - half;
            float     round = std::hypot (dx, dy);
            float     box   = (std::max) (std::fabs (dx), std::fabs (dy));
            float     a     = 0.0f;
            uint32_t  color = (swatch == Swatch::Ramp) ? DxuiColor::Mix (fromArgb, argb, std::clamp ((dx + kRadius) / (2.0f * kRadius), 0.0f, 1.0f)) : argb;
            auto      ch    = [&a] (uint32_t c) { return (uint32_t) std::lround ((float) (c & 0xFF) * a); };

            switch (swatch)
            {
            case Swatch::Dot:     a = std::clamp (kRadius - round + kEdge, 0.0f, 1.0f); break;
            case Swatch::Ring:    a = std::clamp (kRadius - round + kEdge, 0.0f, 1.0f) - std::clamp (kRadius - kRing - round + kEdge, 0.0f, 1.0f); break;
            case Swatch::Outline: a = std::clamp (kRadius - box + kEdge, 0.0f, 1.0f) - std::clamp (kRadius - kRing - box + kEdge, 0.0f, 1.0f); break;
            case Swatch::Line:    a = std::clamp (kHalfBar - std::fabs (dy) + kEdge, 0.0f, 1.0f) * std::clamp (kRadius - std::fabs (dx) + kEdge, 0.0f, 1.0f); break;
            default:              a = std::clamp (kRadius - box + kEdge, 0.0f, 1.0f); break;
            }

            image->bgraPremul[(size_t) (y * kSwatchPx + x)] = ((uint32_t) std::lround (a * kOpaque) << 24) |
                                                              (ch (color >> 16) << 16) | (ch (color >> 8) << 8) | ch (color);
        }
    }

    return image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetFaintest
//
//  As the heat map draws the least touched address: the color mixed from
//  the cold gray by HeatMapCells::kFaintest, or kUnwrittenFaintest for a
//  read before written.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ColorLegend::GetFaintest (Meaning meaning, uint32_t argb, const Palette & palette)
{
    float  floor = (meaning == Meaning::HeatUnwritten) ? HeatMapCells::kUnwrittenFaintest : HeatMapCells::kFaintest;



    return DxuiColor::Mix (palette.text.heatCold | 0xFF000000u, argb | 0xFF000000u, floor) | 0xFF000000u;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetRampStops
//
//  The heat column's scale for code, an operand, a read and a write, as the
//  heat map draws those cells; none for the other meanings, whose Ramp runs
//  from GetFaintest to GetArgb.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> ColorLegend::GetRampStops (Meaning meaning, const Palette & palette)
{
    std::vector<uint32_t>  stops;
    HeatStrip::Kind        kind  = HeatStrip::Kind::Run;



    switch (meaning)
    {
    case Meaning::HeatCode:  kind = HeatStrip::Kind::Run;   break;
    case Meaning::HeatRead:  kind = HeatStrip::Kind::Read;  break;
    case Meaning::HeatWrite: kind = HeatStrip::Kind::Write; break;
    default:                 return stops;
    }

    for (uint32_t stop : HeatStrip::GetScaleStops (kind))
    {
        stops.push_back (stop);
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::JoinLines
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ColorLegend::JoinLines (const std::vector<std::wstring> & lines)
{
    std::wstring  joined;



    for (const std::wstring & line : lines)
    {
        if (line.empty())
        {
            continue;
        }

        joined += joined.empty() ? line : L"\n" + line;
    }

    return joined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorLegend::GetColorName
//
//  The hue's name from where it falls on the wheel, by the bounds below,
//  in degrees; a color with little saturation is gray, or black or white at
//  its ends.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ColorLegend::GetColorName (uint32_t argb)
{
    static constexpr float  kGraySaturation = 0.15f;
    static constexpr float  kBlackValue     = 0.2f;
    static constexpr float  kWhiteValue     = 0.9f;
    static constexpr float  kDarkValue      = 0.6f;
    static constexpr std::pair<float, const wchar_t *>  kHues[] =
    {
        {  15.0f, L"red"    },
        {  40.0f, L"orange" },
        {  70.0f, L"yellow" },
        { 165.0f, L"green"  },
        { 195.0f, L"teal"   },
        { 250.0f, L"blue"   },
        { 290.0f, L"purple" },
        { 335.0f, L"pink"   },
        { 360.0f, L"red"    },
    };
    float          hue        = 0.0f;
    float          saturation = 0.0f;
    float          value      = 0.0f;
    std::wstring   name       = L"red";



    DxuiColor::ToHsv (argb, hue, saturation, value);

    if (saturation < kGraySaturation)
    {
        return (value < kBlackValue) ? L"Black" : (value > kWhiteValue) ? L"White" : L"Gray";
    }

    for (const auto & [bound, each] : kHues)
    {
        if (hue < bound)
        {
            name = each;
            break;
        }
    }

    if (value < kDarkValue)
    {
        return L"Dark " + name;
    }

    name[0] = (wchar_t) towupper (name[0]);
    return name;
}
