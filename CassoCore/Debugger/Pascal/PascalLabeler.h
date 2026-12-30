#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalTokenizer.h"
#include "Debugger/Pascal/PascalUserLabels.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler
//
//  Puts the user's labels in place of the identifiers and the types the decompiler
//  made, and finds what a label is for. `generated` has the decompiler's
//  declarations, and `labeled` those with the labels.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabeler
{
public:
    static void  Apply    (std::span<const UserLabel> labels, PascalDeclarations & ioDeclarations);

    //  The thing a target is, with no identifier or type: `1.2` for a
    //  procedure's segment and number, the identifier of a procedure, a variable or
    //  a field, or `PROC2.L3`, `G5.R1F0`, `P1^.R2F3`. A variable is looked for
    //  from `scope`. False with outError when it isn't found.
    static bool  TryFind  (const PascalDeclarations & generated, const PascalDeclarations & labeled, int scope, std::string_view target, UserLabel & outLabel, std::string & outError);

    //  Whether a label can be used with the ones there are. outError has the
    //  reason when it can't.
    static bool  TryCheck (const PascalDeclarations & generated, std::span<const UserLabel> labels, const UserLabel & label, std::string & outError);

    //  The decompiler's identifier for what a label is on: `PROC2`, `G5`,
    //  `PROC2.L3`, `R1F0`.
    static std::string  GetTargetText (const PascalDeclarations & generated, const UserLabel & label);

    //  The identifier and the type that what a label is on has now. The type is
    //  empty for a procedure. False when nothing has it.
    static bool         TryGetCurrent (const PascalDeclarations & generated, const PascalDeclarations & labeled, const UserLabel & label, std::string & outIdentifier, std::string & outType);

private:
    //  A step of a search for a record: a type, and the way to it.
    struct Way
    {
        int          type = 0;
        std::string  path;
    };

    static int   FollowPath      (const PascalDeclarations & declarations, int type, std::string_view path);
    static bool  TryFindPath     (const PascalDeclarations & declarations, int record, UserLabel & ioLabel);
    static bool  TryFindField    (const PascalDeclarations & generated, const PascalDeclarations & labeled, int record, std::string_view identifier, UserLabel & ioLabel, std::string & outError);
    static bool  TryFindFieldOf  (const PascalDeclarations & generated, const PascalDeclarations & labeled, const PascalDeclarations::Found & variable, std::span<const PascalToken> tokens, UserLabel & ioLabel, std::string & outError);
    static bool  TryFindAnyField (const PascalDeclarations & generated, const PascalDeclarations & labeled, std::string_view identifier, UserLabel & ioLabel);
    static int   FindProcedure   (const PascalDeclarations & labeled, std::string_view identifier);

    static PascalScope           * FindScope         (PascalDeclarations & declarations, const UserLabel & label);
    static PascalVariable        * FindVariable      (PascalDeclarations & declarations, const UserLabel & label);
    static const PascalVariable  * FindVariable      (const PascalDeclarations & declarations, const UserLabel & label);
    static bool                    TryParseNumber    (std::string_view text, int & outNumber);
    static int                     ParseType         (const std::string & text, int scope, PascalDeclarations & ioDeclarations);
    static void                    ApplyType         (const UserLabel & label, PascalDeclarations & ioDeclarations);
    static void                    ApplyField        (const UserLabel & label, PascalDeclarations & ioDeclarations);
    static int                     MakeFiller        (int words, PascalTypes & ioTypes);
    static std::string             GetRestIdentifier (const std::string & identifier, char prefix, int offset);

    static bool  CheckIdentifier  (const PascalDeclarations & labeled, const UserLabel & label, std::string & outError);
    static bool  CheckType        (const PascalDeclarations & generated, std::span<const UserLabel> labels, const UserLabel & label, std::string & outError);
    static bool  IsRelated        (const PascalDeclarations & declarations, int a, int b);
};
