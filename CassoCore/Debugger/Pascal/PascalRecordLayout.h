#pragma once

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout
//
//  Places the fields of a record where the compiler does. It adds a list of fields
//  last to first, so in `X, Y : INTEGER` Y is in the first word.
//
//  In a packed record a field goes into the bits left in the word when it fits.
//  Once a word is full, its last field gets more room: the whole word when it is
//  alone in it, or else the high byte when it starts in the low one and fits.
//
////////////////////////////////////////////////////////////////////////////////

class PascalRecordLayout
{
public:

    PascalRecordLayout (const PascalTypes & types, bool isPacked) : m_types (types), m_isPacked (isPacked) {}

    void  AddFields     (const std::vector<std::string> & identifiers, int type, const std::string & variant);

    //  Every variant starts after the tag, and the longest sets the size.
    void  BeginVariants ();
    void  BeginVariant  ();
    void  EndVariants   ();

    int                        GetSize  () const { return m_at.word + (m_at.bit > 0 ? 1 : 0); }
    std::vector<PascalField>   TakeFields () { return std::move (m_fields); }

private:

    struct Place
    {
        int  word = 0;
        int  bit  = 0;
    };

    struct Variants
    {
        Place  start;
        int    size = 0;     // of the longest so far, from the start of the record
    };

    void  AddField   (const std::string & identifier, int type, const std::string & variant);
    void  FinishWord ();

    static constexpr size_t  kNone = SIZE_MAX;

    const PascalTypes         & m_types;
    bool                        m_isPacked = false;
    std::vector<PascalField>    m_fields;
    Place                       m_at;
    size_t                      m_last     = kNone;     // the field before, which can be made wider
    std::vector<Variants>       m_variants;
};
