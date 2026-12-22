#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFieldKind
//
//  Which sector format a field belongs to. Sixteen is DOS 3.3 and ProDOS
//  (address prologue D5 AA 96, 6-and-2 data); Thirteen is DOS 3.2 and earlier
//  (address prologue D5 AA B5, 5-and-3 data). Rw18 is Broderbund's 18-page
//  track format (Rw18Format), which only the disk inspector decodes;
//  DiskFieldFormat has the two standard formats alone.
//
//  In CassoCore because the debugger's disk breakpoints and the disk inspector
//  both speak it, and the breakpoint parser lives here.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskFieldKind
{
    Sixteen,
    Thirteen,
    Rw18,
};
