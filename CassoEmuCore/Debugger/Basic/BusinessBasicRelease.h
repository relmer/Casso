#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicRelease
//
//  A release of the Apple ///'s Business BASIC: the addresses the debugger
//  stops at, in the 64K view with the interpreter's bank in, and the
//  differences in how a typed line and a GOSUB are stored. The releases have
//  the same statement loop and error routine at different addresses, the
//  same zero page, and the same token for each word.
//
////////////////////////////////////////////////////////////////////////////////

class BusinessBasicRelease
{
public:
    using PeekView = std::function<Byte (Word)>;

    enum class Version
    {
        Basic10,
        Basic11,
        Basic12,
        Basic123,
        Basic13,
    };

    constexpr BusinessBasicRelease (Version version, Word loop, Word error, Word errorSave)
        : m_version (version), m_loop (loop), m_error (error), m_errorSave (errorSave) {}

    static std::span<const BusinessBasicRelease>  GetAll ();
    static const BusinessBasicRelease           & Get    (Version version);

    //  The release whose statement loop and error routine are in the view,
    //  or null.
    static const BusinessBasicRelease * Find (const PeekView & view);

    //  The bytes Find compares at GetLoopAddress and at GetErrorSaveAddress.
    static std::span<const Byte>  GetLoopSignature  ();
    static std::span<const Byte>  GetErrorSignature ();

    Version  GetVersion           () const { return m_version; }
    Word     GetLoopAddress       () const { return m_loop; }                                  // NEWSTT's TSX
    Word     GetStatementAddress  () const { return (Word) (m_loop + kStatementOffset); }      // the JSR to the statement dispatcher
    Word     GetProgramEndAddress () const { return (Word) (m_loop + kProgramEndOffset); }     // NEWSTT at the program's end
    Word     GetErrorAddress      () const { return m_error; }                                 // ERROR, the error's code in X
    Word     GetErrorSaveAddress  () const { return m_errorSave; }                             // where ERROR saves the code

    bool  IsStopAddress (Word pc) const { return pc == GetStatementAddress() || pc == GetProgramEndAddress() || pc == m_error; }

    //  The word for a token: a statement word, or with isEscape the word
    //  after $FF; null for a token with no word in the release.
    const char * GetKeyword (Byte token, bool isEscape) const;

    //  Whether `!` is typed for REM.
    bool  HasShortRem       () const { return m_version >= Version::Basic12; }

    //  Whether a period ends a word, so A.TO contains TO. In the later
    //  releases it is part of a variable's name.
    bool  IsPeriodSeparator () const { return m_version == Version::Basic10; }

    //  Whether DATA is a token with a letter or digit right after it.
    bool  IsDataJoined      () const { return m_version == Version::Basic10; }

    //  A GOSUB on the stack: its token, its line and the text offset. In
    //  release 1.0 the statement dispatcher's return address is after them.
    int   GetGosubBytes     () const { return (m_version == Version::Basic10) ? kGosubBytes + kReturnBytes : kGosubBytes; }

private:
    static constexpr Word  kStatementOffset  = 0x6F;
    static constexpr Word  kProgramEndOffset = 0x99;
    static constexpr int   kGosubBytes       = 6;
    static constexpr int   kReturnBytes      = 2;

    static bool  IsAt (const PeekView & view, Word address, std::span<const Byte> bytes);

    Version  m_version;
    Word     m_loop;
    Word     m_error;
    Word     m_errorSave;
};
