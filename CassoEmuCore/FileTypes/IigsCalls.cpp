#include "Pch.h"

#include "FileTypes/IigsCalls.h"





//  Each tool set's name, as the Tool Locator lists them.
static constexpr std::pair<Byte, const char *>  s_kToolSets[] =
{
    { 0x01, "Tool Locator" },       { 0x02, "Memory Manager" },     { 0x03, "Miscellaneous Tools" },
    { 0x04, "QuickDraw II" },       { 0x05, "Desk Manager" },       { 0x06, "Event Manager" },
    { 0x07, "Scheduler" },          { 0x08, "Sound Manager" },      { 0x09, "ADB Tool Set" },
    { 0x0A, "SANE" },               { 0x0B, "Integer Math" },       { 0x0C, "Text Tools" },
    { 0x0E, "Window Manager" },     { 0x0F, "Menu Manager" },       { 0x10, "Control Manager" },
    { 0x11, "Loader" },             { 0x12, "QuickDraw Auxiliary" },{ 0x13, "Print Manager" },
    { 0x14, "LineEdit" },           { 0x15, "Dialog Manager" },     { 0x16, "Scrap Manager" },
    { 0x17, "Standard File" },      { 0x19, "Note Synthesizer" },   { 0x1A, "Note Sequencer" },
    { 0x1B, "Font Manager" },       { 0x1C, "List Manager" },       { 0x1D, "ACE" },
    { 0x1E, "Resource Manager" },   { 0x20, "MIDI Tools" },         { 0x21, "Video Overlay" },
    { 0x22, "TextEdit" },           { 0x23, "MIDI Synth" },
};


//  The prefix of each tool set's BootInit, StartUp, ShutDown, Version,
//  Reset and Status calls, functions $01 to $06.
static constexpr std::pair<Byte, const char *>  s_kToolPrefixes[] =
{
    { 0x01, "TL" },        { 0x02, "MM" },        { 0x03, "MT" },        { 0x04, "QD" },
    { 0x05, "Desk" },      { 0x06, "EM" },        { 0x07, "Sch" },       { 0x08, "Sound" },
    { 0x09, "ADB" },       { 0x0A, "SANE" },      { 0x0B, "IM" },        { 0x0C, "Text" },
    { 0x0E, "Wind" },      { 0x0F, "Menu" },      { 0x10, "Ctl" },       { 0x11, "Loader" },
    { 0x12, "QDAux" },     { 0x13, "PM" },        { 0x14, "LE" },        { 0x15, "Dialog" },
    { 0x16, "Scrap" },     { 0x17, "SF" },        { 0x19, "NS" },        { 0x1A, "Seq" },
    { 0x1B, "FM" },        { 0x1C, "List" },      { 0x1D, "ACE" },       { 0x1E, "Resource" },
    { 0x20, "Midi" },      { 0x21, "VD" },        { 0x22, "TE" },        { 0x23, "MS" },
};


static constexpr const char *  s_kStandardCalls[] =
{
    "BootInit", "StartUp", "ShutDown", "Version", "Reset", "Status",
};


//  Calls past the standard six, by the value loaded into X: the function
//  number in the high byte, the tool set in the low byte.
static constexpr std::pair<Word, const char *>  s_kToolCalls[] =
{
    //  Tool Locator
    { 0x0901, "GetTSPtr" },         { 0x0A01, "SetTSPtr" },         { 0x0B01, "GetFuncPtr" },
    { 0x0C01, "GetWAP" },           { 0x0D01, "SetWAP" },           { 0x0E01, "LoadTools" },
    { 0x0F01, "LoadOneTool" },      { 0x1001, "UnloadOneTool" },    { 0x1101, "TLMountVolume" },
    { 0x1201, "TLTextMountVolume" },{ 0x1301, "SaveTextState" },    { 0x1401, "RestoreTextState" },
    { 0x1501, "MessageCenter" },    { 0x1601, "SetDefaultTPT" },    { 0x1701, "MessageByName" },
    { 0x1801, "StartUpTools" },     { 0x1901, "ShutDownTools" },

    //  Memory Manager
    { 0x0902, "NewHandle" },        { 0x0A02, "ReAllocHandle" },    { 0x0B02, "RestoreHandle" },
    { 0x1002, "DisposeHandle" },    { 0x1102, "DisposeAll" },       { 0x1202, "PurgeHandle" },
    { 0x1302, "PurgeAll" },         { 0x1802, "GetHandleSize" },    { 0x1902, "SetHandleSize" },
    { 0x1A02, "FindHandle" },       { 0x1B02, "FreeMem" },          { 0x1C02, "MaxBlock" },
    { 0x1D02, "TotalMem" },         { 0x1E02, "CheckHandle" },      { 0x1F02, "CompactMem" },
    { 0x2002, "HLock" },            { 0x2102, "HLockAll" },         { 0x2202, "HUnlock" },
    { 0x2302, "HUnlockAll" },       { 0x2402, "SetPurge" },         { 0x2502, "SetPurgeAll" },
    { 0x2802, "PtrToHand" },        { 0x2902, "HandToPtr" },        { 0x2A02, "HandToHand" },
    { 0x2B02, "BlockMove" },        { 0x2F02, "RealFreeMem" },

    //  Miscellaneous Tools
    { 0x0903, "WriteBRam" },        { 0x0A03, "ReadBRam" },         { 0x0B03, "WriteBParam" },
    { 0x0C03, "ReadBParam" },       { 0x0D03, "ReadTimeHex" },      { 0x0E03, "WriteTimeHex" },
    { 0x0F03, "ReadAsciiTime" },    { 0x1003, "SetVector" },        { 0x1103, "GetVector" },
    { 0x1203, "SetHeartBeat" },     { 0x1303, "DelHeartBeat" },     { 0x1403, "ClrHeartBeat" },
    { 0x1503, "SysFailMgr" },       { 0x1603, "GetAddr" },          { 0x1703, "ReadMouse" },
    { 0x1803, "InitMouse" },        { 0x1903, "SetMouse" },         { 0x1A03, "HomeMouse" },
    { 0x1B03, "ClearMouse" },       { 0x1C03, "ClampMouse" },       { 0x1D03, "GetMouseClamp" },
    { 0x1E03, "PosMouse" },         { 0x1F03, "ServeMouse" },       { 0x2003, "GetNewID" },
    { 0x2103, "DeleteID" },         { 0x2203, "StatusID" },         { 0x2303, "IntSource" },
    { 0x2403, "FWEntry" },          { 0x2503, "GetTick" },          { 0x2603, "PackBytes" },
    { 0x2703, "UnPackBytes" },      { 0x2803, "Munger" },           { 0x2903, "GetIRQEnable" },
    { 0x2A03, "SetAbsClamp" },      { 0x2B03, "GetAbsClamp" },      { 0x2C03, "SysBeep" },

    //  QuickDraw II
    { 0x1B04, "SetPort" },          { 0x1C04, "GetPort" },          { 0x3A04, "MoveTo" },
    { 0x3B04, "Move" },             { 0x3C04, "LineTo" },           { 0x3D04, "Line" },
    { 0x8E04, "SetCursor" },        { 0x9004, "HideCursor" },       { 0x9104, "ShowCursor" },
    { 0x9204, "ObscureCursor" },    { 0xA004, "SetForeColor" },     { 0xA104, "GetForeColor" },
    { 0xA204, "SetBackColor" },     { 0xA304, "GetBackColor" },     { 0xA404, "DrawChar" },
    { 0xA504, "DrawString" },       { 0xA604, "DrawCString" },      { 0xA704, "DrawText" },

    //  Event Manager
    { 0x0A06, "GetNextEvent" },     { 0x0B06, "EventAvail" },       { 0x0C06, "GetMouse" },
    { 0x0D06, "Button" },           { 0x0E06, "StillDown" },        { 0x0F06, "WaitMouseUp" },
    { 0x1006, "TickCount" },        { 0x1106, "GetDblTime" },       { 0x1206, "GetCaretTime" },
    { 0x1306, "SetSwitch" },        { 0x1406, "PostEvent" },        { 0x1506, "FlushEvents" },

    //  Integer Math
    { 0x090B, "Multiply" },         { 0x0A0B, "SDivide" },          { 0x0B0B, "UDivide" },
    { 0x0C0B, "LongMul" },          { 0x0D0B, "LongDivide" },       { 0x0E0B, "FixRatio" },
    { 0x0F0B, "FixMul" },           { 0x100B, "FracMul" },          { 0x110B, "FixDiv" },
    { 0x120B, "FracDiv" },          { 0x130B, "FixRound" },         { 0x140B, "FracSqrt" },
    { 0x150B, "FracCos" },          { 0x160B, "FracSin" },          { 0x170B, "FixATan2" },
    { 0x180B, "HiWord" },           { 0x190B, "LoWord" },           { 0x1A0B, "Long2Fix" },
    { 0x1B0B, "Fix2Long" },         { 0x1C0B, "Fix2Frac" },         { 0x1D0B, "Frac2Fix" },
    { 0x1E0B, "Fix2X" },            { 0x1F0B, "Frac2X" },           { 0x200B, "X2Fix" },
    { 0x210B, "X2Frac" },           { 0x220B, "Int2Hex" },          { 0x230B, "Long2Hex" },
    { 0x240B, "Hex2Int" },          { 0x250B, "Hex2Long" },         { 0x260B, "Int2Dec" },
    { 0x270B, "Long2Dec" },         { 0x280B, "Dec2Int" },          { 0x290B, "Dec2Long" },
    { 0x2A0B, "HexIt" },

    //  Text Tools
    { 0x090C, "SetInGlobals" },     { 0x0A0C, "SetOutGlobals" },    { 0x0B0C, "SetErrGlobals" },
    { 0x0C0C, "GetInGlobals" },     { 0x0D0C, "GetOutGlobals" },    { 0x0E0C, "GetErrGlobals" },
    { 0x0F0C, "SetInputDevice" },   { 0x100C, "SetOutputDevice" },  { 0x110C, "SetErrorDevice" },
    { 0x120C, "GetInputDevice" },   { 0x130C, "GetOutputDevice" },  { 0x140C, "GetErrorDevice" },
    { 0x150C, "InitTextDev" },      { 0x160C, "CtlTextDev" },       { 0x170C, "StatusTextDev" },
    { 0x180C, "WriteChar" },        { 0x190C, "ErrWriteChar" },     { 0x1A0C, "WriteLine" },
    { 0x1B0C, "ErrWriteLine" },     { 0x1C0C, "WriteString" },      { 0x1D0C, "ErrWriteString" },
    { 0x1E0C, "TextWriteBlock" },   { 0x1F0C, "ErrWriteBlock" },    { 0x200C, "WriteCString" },
    { 0x210C, "ErrWriteCString" },  { 0x220C, "ReadChar" },         { 0x230C, "TextReadBlock" },
    { 0x240C, "ReadLine" },

    //  Window Manager
    { 0x090E, "NewWindow" },        { 0x0B0E, "CloseWindow" },      { 0x1D0E, "TaskMaster" },

    //  Menu Manager
    { 0x090F, "MenuKey" },          { 0x0D0F, "InsertMenu" },       { 0x0E0F, "DeleteMenu" },
    { 0x130F, "FixMenuBar" },       { 0x150F, "NewMenuBar" },       { 0x2A0F, "DrawMenuBar" },
    { 0x2D0F, "NewMenu" },

    //  Loader
    { 0x0911, "InitialLoad" },      { 0x0A11, "Restart" },          { 0x0B11, "LoadSegNum" },
    { 0x0C11, "UnloadSegNum" },     { 0x0D11, "LoadSegName" },      { 0x0E11, "UnloadSeg" },
    { 0x0F11, "GetLoadSegInfo" },   { 0x1011, "GetUserID" },        { 0x1111, "LGetPathname" },
    { 0x1211, "UserShutDown" },     { 0x1311, "RenamePathname" },   { 0x2011, "InitialLoad2" },
    { 0x2111, "GetUserID2" },       { 0x2211, "LGetPathname2" },

    //  Dialog Manager
    { 0x0C15, "CloseDialog" },      { 0x0F15, "ModalDialog" },      { 0x1715, "Alert" },
    { 0x1815, "StopAlert" },        { 0x1915, "NoteAlert" },        { 0x1A15, "CautionAlert" },

    //  Standard File
    { 0x0917, "SFGetFile" },        { 0x0A17, "SFPutFile" },        { 0x0B17, "SFPGetFile" },
    { 0x0C17, "SFPPutFile" },       { 0x0D17, "SFAllCaps" },        { 0x0E17, "SFGetFile2" },
    { 0x0F17, "SFPutFile2" },
};


//  ProDOS 16 calls, $00xx. A GS/OS call is $2000 plus the same number.
static constexpr std::pair<Byte, const char *>  s_kProDos16Calls[] =
{
    { 0x01, "CREATE" },             { 0x02, "DESTROY" },            { 0x04, "CHANGE_PATH" },
    { 0x05, "SET_FILE_INFO" },      { 0x06, "GET_FILE_INFO" },      { 0x08, "VOLUME" },
    { 0x09, "SET_PREFIX" },         { 0x0A, "GET_PREFIX" },         { 0x0B, "CLEAR_BACKUP_BIT" },
    { 0x10, "OPEN" },               { 0x11, "NEWLINE" },            { 0x12, "READ" },
    { 0x13, "WRITE" },              { 0x14, "CLOSE" },              { 0x15, "FLUSH" },
    { 0x16, "SET_MARK" },           { 0x17, "GET_MARK" },           { 0x18, "SET_EOF" },
    { 0x19, "GET_EOF" },            { 0x1A, "SET_LEVEL" },          { 0x1B, "GET_LEVEL" },
    { 0x1C, "GET_DIR_ENTRY" },      { 0x20, "GET_DEV_NUM" },        { 0x21, "GET_LAST_DEV" },
    { 0x22, "READ_BLOCK" },         { 0x23, "WRITE_BLOCK" },        { 0x24, "FORMAT" },
    { 0x25, "ERASE_DISK" },         { 0x27, "GET_NAME" },           { 0x28, "GET_BOOT_VOL" },
    { 0x29, "QUIT" },               { 0x2A, "GET_VERSION" },        { 0x2C, "D_INFO" },
    { 0x31, "ALLOC_INTERRUPT" },    { 0x32, "DEALLOC_INTERRUPT" },
};


static constexpr std::pair<Byte, const char *>  s_kGsOsCalls[] =
{
    { 0x01, "Create" },             { 0x02, "Destroy" },            { 0x03, "OSShutdown" },
    { 0x04, "ChangePath" },         { 0x05, "SetFileInfo" },        { 0x06, "GetFileInfo" },
    { 0x08, "Volume" },             { 0x09, "SetPrefix" },          { 0x0A, "GetPrefix" },
    { 0x0B, "ClearBackup" },        { 0x0C, "SetSysPrefs" },        { 0x0D, "Null" },
    { 0x0E, "ExpandPath" },         { 0x0F, "GetSysPrefs" },        { 0x10, "Open" },
    { 0x11, "NewLine" },            { 0x12, "Read" },               { 0x13, "Write" },
    { 0x14, "Close" },              { 0x15, "Flush" },              { 0x16, "SetMark" },
    { 0x17, "GetMark" },            { 0x18, "SetEOF" },             { 0x19, "GetEOF" },
    { 0x1A, "SetLevel" },           { 0x1B, "GetLevel" },           { 0x1C, "GetDirEntry" },
    { 0x1D, "BeginSession" },       { 0x1E, "EndSession" },         { 0x1F, "SessionStatus" },
    { 0x20, "GetDevNumber" },       { 0x24, "Format" },             { 0x25, "EraseDisk" },
    { 0x26, "ResetCache" },         { 0x27, "GetName" },            { 0x28, "GetBootVol" },
    { 0x29, "Quit" },               { 0x2A, "GetVersion" },         { 0x2B, "GetFSTInfo" },
    { 0x2C, "DInfo" },              { 0x2D, "DStatus" },            { 0x2E, "DControl" },
    { 0x2F, "DRead" },              { 0x30, "DWrite" },             { 0x31, "BindInt" },
    { 0x32, "UnbindInt" },          { 0x33, "FSTSpecific" },        { 0x34, "AddNotifyProc" },
    { 0x35, "DelNotifyProc" },      { 0x36, "DRename" },            { 0x37, "GetStdRefNum" },
    { 0x38, "GetRefNum" },          { 0x39, "GetRefInfo" },         { 0x3A, "SetStdRefNum" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  IigsCalls::GetToolCallName
//
//  Functions $01 to $06 are the same six in every tool set, named with the
//  set's prefix: MMStartUp, QDShutDown.
//
////////////////////////////////////////////////////////////////////////////////

std::string IigsCalls::GetToolCallName (Word call)
{
    Byte  set      = (Byte) (call & 0xFF);
    Byte  function = (Byte) (call >> 8);



    for (const auto & [number, name] : s_kToolCalls)
    {
        if (number == call)
        {
            return name;
        }
    }

    if (function >= kFirstStandardCall && function <= kLastStandardCall)
    {
        for (const auto & [number, prefix] : s_kToolPrefixes)
        {
            if (number == set)
            {
                return std::string (prefix) + s_kStandardCalls[function - kFirstStandardCall];
            }
        }
    }

    for (const auto & [number, name] : s_kToolSets)
    {
        if (number == set)
        {
            return std::format ("{} function ${:02X}", name, function);
        }
    }

    return std::format ("tool set ${:02X} function ${:02X}", set, function);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsCalls::GetOsCallName
//
////////////////////////////////////////////////////////////////////////////////

std::string IigsCalls::GetOsCallName (Word call)
{
    using Calls = std::span<const std::pair<Byte, const char *>>;

    bool   gsos   = (call & 0xFF00) == kGsOsClass;
    Byte   number = (Byte) (call & 0xFF);
    Calls  calls  = gsos ? Calls (s_kGsOsCalls) : Calls (s_kProDos16Calls);



    if ((call & 0xFF00) != 0 && !gsos)
    {
        return std::string();
    }

    for (const auto & [value, name] : calls)
    {
        if (value == number)
        {
            return name;
        }
    }

    return std::string();
}
