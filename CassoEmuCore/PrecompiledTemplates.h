#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  PrecompiledTemplates
//
//  Included at the end of Pch.h, so the compiler instantiates these once, in
//  the precompiled header. Otherwise each file that calls std::format compiles
//  its implementation again, about 0.3 seconds a file in Debug, and a file with
//  a map of strings another 0.1. Nothing calls these functions.
//
////////////////////////////////////////////////////////////////////////////////

namespace PrecompiledTemplates
{
    inline std::string FormatNarrow (int number, uint32_t value, size_t size, char ch, double real, const char * text, const std::string & string, std::string_view view)
    {
        return std::format ("{} {:04X} {} {} {:.2f} {} {} {}", number, value, size, ch, real, text, string, view);
    }





    inline std::wstring FormatWide (int number, uint32_t value, size_t size, wchar_t ch, double real, const wchar_t * text, const std::wstring & string, std::wstring_view view)
    {
        return std::format (L"{} {:04X} {} {} {:.2f} {} {} {}", number, value, size, ch, real, text, string, view);
    }





    inline void UseContainers (std::map<std::string, std::string> & map, std::unordered_map<std::string, std::string> & hashMap, std::vector<std::string> & strings)
    {
        map["a"]     = "b";
        hashMap["a"] = "b";

        map.erase     ("a");
        hashMap.erase ("a");

        std::ranges::sort (strings);
    }
}
