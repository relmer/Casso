#include "Pch.h"

#include "Cc65/Configs/Ld65BuiltInConfigs.h"



static constexpr const char *  s_kpszTables = R"(
# Tables of the routines that run before and after the program, and on an
# interrupt.
FEATURES {
    CONDES: type = constructor, segment = ONCE,
            label = __CONSTRUCTOR_TABLE__, count = __CONSTRUCTOR_COUNT__;
    CONDES: type = destructor, segment = RODATA,
            label = __DESTRUCTOR_TABLE__, count = __DESTRUCTOR_COUNT__;
    CONDES: type = interruptor, segment = RODATA,
            label = __INTERRUPTOR_TABLE__, count = __INTERRUPTOR_COUNT__,
            import = __CALLIRQ__;
}
)";


static constexpr const char *  s_kpszDosStart = R"(
# DOS 3.3 and ProDOS both leave this page to programs.
FEATURES {
    STARTADDRESS: default = $0803;
}
)";


static constexpr const char *  s_kpszDosSymbols = R"(
SYMBOLS {
    __HIMEM__:    type = weak, value = $9600;    # the end of free memory
    __FILETYPE__: type = weak, value = $0006;    # BIN
}
)";


static constexpr const char *  s_kpszDosAreas = R"(
MEMORY {
    ZP:     start = $0080, size = $001A, file = "", define = yes;

    # The header with the load address and the length, then the program.
    HEADER: start = %S - $003A, size = $003A, file = %O;
    MAIN:   start = %S, size = __HIMEM__ - %S, file = %O, define = yes;

    # Variables replace the code that runs once.
    BSS:    start = __ONCE_RUN__,
            size  = __HIMEM__ - __STACKSIZE__ - __ONCE_RUN__, file = "";

    LC:     start = __LCADDR__, size = __LCSIZE__, file = "", define = yes;
    LOW:    start = $0800, size = %S - $0800, file = "", define = yes;
}
)";


static constexpr const char *  s_kpszDosCode = R"(
SEGMENTS {
    STARTUP: load = MAIN, type = ro;
    LOWCODE: load = MAIN, type = ro, optional = yes;
    CODE:    load = MAIN, type = ro;
}
)";


static constexpr const char *  s_kpszHgrCode = R"(
# HGR is the first hires page, and the program continues after it.
SEGMENTS {
    STARTUP: load = MAIN, type = ro;
    LOWCODE: load = MAIN, type = ro, optional = yes;
    HGR:     load = MAIN, type = rw, start = $2000;
    CODE:    load = MAIN, type = ro, start = $4000;
}
)";


static constexpr const char *  s_kpszSystemSymbols = R"(
SYMBOLS {
    __FILETYPE__: type = weak, value = $00FF;    # SYS
}
)";


static constexpr const char *  s_kpszSystemAreas = R"(
# A ProDOS system program loads at $2000 and has the memory below $BF00.
MEMORY {
    ZP:     start = $0080, size = $001A, file = "", define = yes;
    HEADER: start = $2000 - $003A, size = $003A, file = %O;
    MAIN:   start = $2000, size = $BF00 - $2000, file = %O, define = yes;
    BSS:    start = __ONCE_RUN__,
            size  = $BF00 - __STACKSIZE__ - __ONCE_RUN__, file = "";
    LC:     start = __LCADDR__, size = __LCSIZE__, file = "", define = yes;
    LOW:    start = $0800, size = $2000 - $0800, file = "", define = yes;
}
)";


static constexpr const char *  s_kpszOverlaySymbols = R"(
SYMBOLS {
    __HIMEM__:       type = weak, value = $9600;
    __FILETYPE__:    type = weak, value = $0006;
    __OVERLAYSIZE__: type = weak, value = $1000;
}
)";


static constexpr const char *  s_kpszOverlayAreas = R"(
# Each overlay is a file of its own. All of them load at the start address, and
# the program is above them.
MEMORY {
    ZP:     start = $0080, size = $001A, file = "", define = yes;
    HEADER: start = %S - $003A, size = $003A, file = %O;
    MAIN:   start = %S + __OVERLAYSIZE__,
            size  = __HIMEM__ - __OVERLAYSIZE__ - %S, file = %O, define = yes;
    BSS:    start = __ONCE_RUN__,
            size  = __HIMEM__ - __STACKSIZE__ - __ONCE_RUN__, file = "";
    LC:     start = __LCADDR__, size = __LCSIZE__, file = "", define = yes;
    LOW:    start = $0800, size = %S - $0800, file = "", define = yes;

    OVL1:   start = %S, size = __OVERLAYSIZE__, file = "%O.1";
    OVL2:   start = %S, size = __OVERLAYSIZE__, file = "%O.2";
    OVL3:   start = %S, size = __OVERLAYSIZE__, file = "%O.3";
    OVL4:   start = %S, size = __OVERLAYSIZE__, file = "%O.4";
    OVL5:   start = %S, size = __OVERLAYSIZE__, file = "%O.5";
    OVL6:   start = %S, size = __OVERLAYSIZE__, file = "%O.6";
    OVL7:   start = %S, size = __OVERLAYSIZE__, file = "%O.7";
    OVL8:   start = %S, size = __OVERLAYSIZE__, file = "%O.8";
    OVL9:   start = %S, size = __OVERLAYSIZE__, file = "%O.9";
}
)";


static constexpr const char *  s_kpszOverlayCode = R"(
SEGMENTS {
    STARTUP: load = MAIN, type = ro, define = yes;
    LOWCODE: load = MAIN, type = ro, optional = yes;
    CODE:    load = MAIN, type = ro;
}
)";


static constexpr const char *  s_kpszOverlaySegments = R"(
SEGMENTS {
    OVERLAY1: load = OVL1, type = ro, define = yes, optional = yes;
    OVERLAY2: load = OVL2, type = ro, define = yes, optional = yes;
    OVERLAY3: load = OVL3, type = ro, define = yes, optional = yes;
    OVERLAY4: load = OVL4, type = ro, define = yes, optional = yes;
    OVERLAY5: load = OVL5, type = ro, define = yes, optional = yes;
    OVERLAY6: load = OVL6, type = ro, define = yes, optional = yes;
    OVERLAY7: load = OVL7, type = ro, define = yes, optional = yes;
    OVERLAY8: load = OVL8, type = ro, define = yes, optional = yes;
    OVERLAY9: load = OVL9, type = ro, define = yes, optional = yes;
}
)";





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs::Find
//
////////////////////////////////////////////////////////////////////////////////

const std::string * Ld65BuiltInConfigs::Find (const std::string & title)
{
    static const std::map<std::string, std::string>     s_kConfigs = MakeAll();
    std::map<std::string, std::string>::const_iterator  found      = s_kConfigs.find (title);



    return found != s_kConfigs.end() ? &found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs::MakeAll
//
//  The //e differs from the ][ in the libraries, not in the memory layout.
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> Ld65BuiltInConfigs::MakeAll()
{
    static constexpr Layout             kStandard = { s_kpszDosStart, s_kpszDosSymbols,     s_kpszDosAreas,     s_kpszDosCode,     "" };
    static constexpr Layout             kHires    = { s_kpszDosStart, s_kpszDosSymbols,     s_kpszDosAreas,     s_kpszHgrCode,     "" };
    static constexpr Layout             kSystem   = { "",             s_kpszSystemSymbols,  s_kpszSystemAreas,  s_kpszDosCode,     "" };
    static constexpr Layout             kOverlay  = { s_kpszDosStart, s_kpszOverlaySymbols, s_kpszOverlayAreas, s_kpszOverlayCode, s_kpszOverlaySegments };
    std::map<std::string, std::string>  configs;



    configs["none.cfg"] = MakeNone();

    for (const std::string target : { "apple2", "apple2enh" })
    {
        configs[target + ".cfg"]         = MakeApple2 (kStandard);
        configs[target + "-asm.cfg"]     = MakeAsm();
        configs[target + "-hgr.cfg"]     = MakeApple2 (kHires);
        configs[target + "-overlay.cfg"] = MakeApple2 (kOverlay);
        configs[target + "-system.cfg"]  = MakeApple2 (kSystem);
    }

    return configs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs::MakeNone
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65BuiltInConfigs::MakeNone()
{
    return std::string (R"(# A program for no particular machine.
FEATURES {
    STARTADDRESS: default = $1000;
}

SYMBOLS {
    __ZPSTART__:    type = weak, value = $0080;
    __STACKSTART__: type = weak, value = $8000;    # the stack grows down from here
    __STACKSIZE__:  type = weak, value = $0800;
}

MEMORY {
    ZP:   start = __ZPSTART__, size = $001F, file = "", define = yes;
    MAIN: start = %S, size = __STACKSTART__ - __STACKSIZE__ - %S, file = %O;
}

SEGMENTS {
    ZEROPAGE: load = ZP,   type = zp;
    STARTUP:  load = MAIN, type = ro,  optional = yes;
    LOWCODE:  load = MAIN, type = ro,  optional = yes;
    ONCE:     load = MAIN, type = ro,  optional = yes;
    CODE:     load = MAIN, type = rw;
    RODATA:   load = MAIN, type = rw;
    DATA:     load = MAIN, type = rw;
    BSS:      load = MAIN, type = bss, define = yes;
}
)") + s_kpszTables;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs::MakeAsm
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65BuiltInConfigs::MakeAsm()
{
    return std::string (R"(# An assembly program with no startup code. Every segment but CODE is optional.
)") + s_kpszDosStart + R"(
SYMBOLS {
    __FILETYPE__: type = weak, value = $0006;    # BIN
}

MEMORY {
    ZP:     start = $0000, size = $00FF, file = "";
    HEADER: start = %S - $003A, size = $003A, file = %O;
    MAIN:   start = %S, size = $C000 - %S, file = %O, define = yes;
    BSS:    start = __MAIN_LAST__, size = $C000 - __MAIN_LAST__, file = "";
}

SEGMENTS {
    ZEROPAGE: load = ZP,     type = zp,  optional = yes;
    EXEHDR:   load = HEADER, type = ro,  optional = yes;
    CODE:     load = MAIN,   type = rw;
    RODATA:   load = MAIN,   type = ro,  optional = yes;
    DATA:     load = MAIN,   type = rw,  optional = yes;
    BSS:      load = BSS,    type = bss, optional = yes, define = yes;
}
)";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs::MakeApple2
//
//  A program with cc65's startup code. The order of the segments is the order
//  in the file.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65BuiltInConfigs::MakeApple2 (const Layout & layout)
{
    return std::string ("# A program with cc65's startup code.\n") + layout.startFeature + R"(
SYMBOLS {
    __EXEHDR__:    type = import;                 # brings in the file header
    __STACKSIZE__: type = weak, value = $0800;
    __LCADDR__:    type = weak, value = $D400;    # in the language card
    __LCSIZE__:    type = weak, value = $0C00;
}
)" + layout.symbols + layout.areas + R"(
SEGMENTS {
    ZEROPAGE: load = ZP,     type = zp;
    EXEHDR:   load = HEADER, type = ro, optional = yes;
}
)" + layout.codeSegments + R"(
SEGMENTS {
    RODATA: load = MAIN, type = ro;
    DATA:   load = MAIN, type = rw;
    INIT:   load = MAIN, type = rw;
    ONCE:   load = MAIN, type = ro, define = yes;

    # In the file after the program. The startup code moves it.
    LC:     load = MAIN, run = LC, type = ro, optional = yes;

    BSS:    load = BSS, type = bss, define = yes;
    LOWBSS: load = LOW, type = bss, optional = yes;
}
)" + layout.lastSegments + s_kpszTables;
}
