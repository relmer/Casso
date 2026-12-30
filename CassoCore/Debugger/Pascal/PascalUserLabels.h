#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UserLabel
//
//  An identifier and a type the user gave to something in a program Casso
//  decompiled: a procedure, by its segment and number; a variable, by its
//  procedure and its first word; or a field, by a variable, the way from it to the
//  record, and the field's index there. In the way, `^` is what a pointer is to,
//  `[` an array's element, and `.` with an index a field.
//
////////////////////////////////////////////////////////////////////////////////

struct UserLabel
{
    enum class Kind
    {
        Procedure,
        Variable,
        Field,
        Count_,
    };

    Kind         kind      = Kind::Procedure;
    int          segment   = 0;
    int          procedure = 0;
    int          offset    = 0;
    std::string  path;
    int          field     = 0;
    std::string  identifier;        // empty for one with only a type
    std::string  type;              // as the user wrote it, or empty

    bool  IsSameTarget (const UserLabel & other) const
    {
        return kind == other.kind && segment == other.segment && procedure == other.procedure && offset == other.offset && path == other.path && field == other.field;
    }

    bool  operator== (const UserLabel & other) const = default;

    static const char *         GetKindText (Kind kind);
    static std::optional<Kind>  FindKind    (std::string_view text);
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabels
//
//  The user's labels, by the hash of the code file each is for. A program that is
//  compiled again has another hash, so labels are never on code they weren't made
//  for.
//
////////////////////////////////////////////////////////////////////////////////

class PascalUserLabels
{
public:
    using Map = std::map<std::string, std::vector<UserLabel>>;

    //  A label in place of the one the same thing had.
    void                            Set     (const std::string & codeHash, const UserLabel & label);

    //  False when it had none.
    bool                            Remove  (const std::string & codeHash, const UserLabel & target);

    const std::vector<UserLabel>  & Find    (const std::string & codeHash) const;
    const UserLabel               * Find    (const std::string & codeHash, const UserLabel & target) const;

    const Map                     & GetAll  () const         { return m_labels; }
    void                            SetAll  (Map labels)     { m_labels = std::move (labels); }

private:
    Map  m_labels;
};
