#pragma once

class Microcode;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceBuilder
//
//  Assembles one ca65 source and links the object, in memory, into a program of
//  up to 64 KB. The addresses come from the .org of the source.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65SourceBuilder
{
public:
    //  With false, `problem` has the first error.
    static bool  TryBuild (const std::string & source, const Microcode * instructionSet, std::vector<Byte> & program, std::string & problem);

private:
    static bool  TryLink  (std::span<const Byte> objectFile, std::vector<Byte> & program, std::string & problem);

    //  The configuration ends its program area at __STACKSTART__ less
    //  __STACKSIZE__. This value makes that the end of memory.
    static constexpr const char  * kConfig      = "none.cfg";
    static constexpr const char  * kStackSymbol = "__STACKSTART__";
    static constexpr int32_t       kStackStart  = 0x10800;
};
