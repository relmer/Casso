#pragma once

#include "Debugger/Pascal/PascalUserLabels.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"

struct PascalPosition;
struct PascalSource;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoice
//
//  Something the user can label, with the identifier and the type it has now.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLabelChoice
{
    UserLabel    label;
    std::string  target;         // for PASCAL LABEL
    std::string  identifier;
    std::string  type;           // empty for a procedure
    bool         hasLabel = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices
//
//  What the user can label at a place in the panes: in a line of decompiled Pascal,
//  each variable, field and procedure of the line and the procedure the line is in,
//  and elsewhere one of them. It is empty where a listing has the identifiers.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabelChoices
{
public:
    //  `column` is the character under the pointer, or -1 for the first choice.
    static PascalLabelChoices  FindInLine    (const DebuggerViewSnapshot & snapshot, int file, int line, int column);
    static PascalLabelChoices  FindProcedure (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);
    static PascalLabelChoices  FindVariable  (const DebuggerViewSnapshot & snapshot, const std::string & path);

    bool                                    IsEmpty     () const { return m_choices.empty(); }
    const std::vector<PascalLabelChoice>  & GetAll      () const { return m_choices; }
    size_t                                  GetSelected () const { return m_selected; }

    //  `Procedure PROC2`, `Variable G5` or `Field R1F0`.
    static std::wstring  GetText (const PascalLabelChoice & choice);

    //  Whether the user's text can be a choice's label. outError has the reason
    //  when it can't.
    bool  TryCheck (size_t choice, const std::string & identifier, const std::string & type, std::string & outError) const;

    //  The commands that make a choice's label the user's text, or remove it.
    std::vector<std::string>  GetCommands (size_t choice, const std::string & identifier, const std::string & type) const;
    std::vector<std::string>  GetRemoval  (size_t choice) const;

private:
    void         Add                 (int scope, const std::string & key);
    void         Add                 (const UserLabel & label, const std::string & target);
    void         AddProcedure        (int scope);
    std::string  GetDecompiled       (const PascalLabelChoice & choice, bool isType) const;
    std::string  GetDecompiledTarget (const PascalLabelChoice & choice) const;
    UserLabel    Make                (size_t choice, const std::string & identifier, const std::string & type) const;

    static std::string                          GetLine    (const PascalSource & source, int line);
    static bool                                 IsListed   (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);
    static std::shared_ptr<const PascalSource>  FindSource (const DebuggerViewSnapshot & snapshot, const PascalPosition & position);

    std::shared_ptr<const PascalSource>  m_source;
    std::vector<PascalLabelChoice>       m_choices;
    size_t                               m_selected = 0;
};
