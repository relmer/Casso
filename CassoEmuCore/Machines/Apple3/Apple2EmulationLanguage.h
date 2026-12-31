#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2EmulationLanguage
//
//  The language an Apple /// starts in when it is turned on in Apple II
//  emulation, and the words for it in a machine's settings. None is an
//  Apple /// that starts as an Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

enum class Apple2EmulationLanguage
{
    None,
    Applesoft,
    IntegerBasic,
};





struct Apple2EmulationLanguages
{
    static constexpr const char *  kpszApplesoft    = "applesoft";
    static constexpr const char *  kpszIntegerBasic = "integer";

    //  Every option, in the order the settings and the status bar list them.
    static constexpr Apple2EmulationLanguage  kChoices[] =
    {
        Apple2EmulationLanguage::None,
        Apple2EmulationLanguage::Applesoft,
        Apple2EmulationLanguage::IntegerBasic,
    };

    //  The option's text in the UI.
    static const wchar_t * GetLabel (Apple2EmulationLanguage language)
    {
        switch (language)
        {
            case Apple2EmulationLanguage::Applesoft:     return L"Applesoft BASIC";
            case Apple2EmulationLanguage::IntegerBasic:  return L"Integer BASIC";
            default:                                     return L"Off";
        }
    }

    static const char * GetWord (Apple2EmulationLanguage language)
    {
        switch (language)
        {
            case Apple2EmulationLanguage::Applesoft:     return kpszApplesoft;
            case Apple2EmulationLanguage::IntegerBasic:  return kpszIntegerBasic;
            default:                                     return "";
        }
    }

    //  False for a word that is neither language. No language is the empty
    //  word.
    static bool TryParse (std::string_view word, Apple2EmulationLanguage & outLanguage)
    {
        bool  isApplesoft = word == kpszApplesoft;
        bool  isInteger   = word == kpszIntegerBasic;



        outLanguage = isApplesoft ? Apple2EmulationLanguage::Applesoft
                    : isInteger   ? Apple2EmulationLanguage::IntegerBasic
                                  : Apple2EmulationLanguage::None;

        return isApplesoft || isInteger || word.empty();
    }
};
