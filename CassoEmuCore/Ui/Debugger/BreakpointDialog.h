#pragma once

#include "Debugger/BreakpointDefinition.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDialogPanel
//
//  A label beside each field, one field a row or two side by side, and an
//  info tip just after a row's label text where it has one; a hidden
//  field's row is left out, so the rows of the visible ones are together.
//  An error row spans the width and is as tall as its wrapped message.
//
////////////////////////////////////////////////////////////////////////////////

class BreakpointDialogPanel : public DxuiPanel
{
public:
    void  Add            (DxuiLabel & label, IDxuiControl & field, DxuiInfoTip * tip = nullptr, IDxuiControl * second = nullptr);
    void  AddError       (DxuiFieldError & error);
    void  SetTextMeasure (IDxuiTextRenderer * text, const IDxuiTheme * theme) { m_text = text; m_theme = theme; }
    void  Layout         (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;

    //  The height of the visible rows at a width, both in pixels.
    int   GetHeightPx    (const DxuiDpiScaler & scaler, int widthPx) const;

    static constexpr int  kRowDip    = 30;
    static constexpr int  kGapDip    = 8;
    static constexpr int  kLabelDip  = 130;
    static constexpr int  kTipDip    = 22;
    static constexpr int  kTipGapDip = 4;

    //  The room reserved under the fields for a field's error, visible or not,
    //  so the dialog's size is fixed as an error comes and goes.
    static constexpr int  kErrorDip  = 2 * kRowDip;

private:
    struct Row
    {
        DxuiLabel       * label  = nullptr;
        IDxuiControl    * field  = nullptr;
        DxuiInfoTip     * tip    = nullptr;
        IDxuiControl    * second = nullptr;
        DxuiFieldError  * error  = nullptr;
    };

    int  GetErrorHeightPx (const DxuiFieldError & error, const DxuiDpiScaler & scaler, int widthPx) const;
    int  GetErrorRoomPx   (const DxuiFieldError & error, const DxuiDpiScaler & scaler, int widthPx) const;
    int  GetTextWidthPx   (const DxuiLabel & label, const DxuiDpiScaler & scaler) const;

    std::vector<Row>      m_rows;
    IDxuiTextRenderer   * m_text  = nullptr;
    const IDxuiTheme    * m_theme = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDialog
//
//  Edits a breakpoint's type and the fields that type takes, and returns
//  them as a BreakpointDefinition, which the session evaluates with no
//  command text in between. In the console's words the types are: BP, BPMR, BPMW, BPM, BPMV or BRKOP with its
//  arguments, a data breakpoint's BEFORE and any IF condition, BPR IF and a
//  condition, BRK ON or BRKINT ON, BPDISK with its drive, event, arguments
//  and condition, or BPBASIC, BPBASICVAR or BRKBASIC ON. The dialog makes
//  only the type it opens on: the New drop-down's choice, or an edited
//  breakpoint's own. A memory address's Read and Write checks choose BPMR,
//  BPMW or BPM.
//
////////////////////////////////////////////////////////////////////////////////

class BreakpointDialog : public DxuiDialogWindow
{
public:
    //  The types offered, in the order the list shows them.
    using Type = BreakpointDefinition::Type;

    //  A row of the New drop-down: a heading when type is empty.
    struct TypeRow
    {
        const wchar_t        * label = nullptr;
        std::optional<Type>    type;
    };

    static const std::vector<TypeRow> &  GetTypeRows ();
    static int                           GetRowOf    (Type type);

    //  The dialog's title for a type: "New memory breakpoint: Address", or
    //  "Memory breakpoint #3: Address" for breakpoint 3.
    static std::wstring                  GetTitle    (Type type, std::optional<int> id);

    //  What the address field has for a Pascal breakpoint.
    static std::string                   GetPascalAddress (const BreakpointInfo & info);

    //  Whether a type of breakpoint can be for either processor. The rest are
    //  for the 6502, or for the machine.
    static bool                          HasProcessor (Type type);

    //  The values of the dialog's controls. A disk breakpoint's event is an
    //  index into DiskBreakSpecText::GetEventWords, its drive 0 for either,
    //  its slot 0 for none, and its arguments what BPDISK takes after the
    //  event word.
    struct Fields
    {
        Type         type      = Type::Execute;
        WatchMode    mode      = WatchMode::After;
        std::string  address;
        std::string  value;
        std::string  condition;
        int          event     = 0;
        int          slot      = 0;
        int          drive     = 0;
        std::string  arguments;
        std::string  file;
        std::string  log;
        bool         isLogGo   = false;
    };

    //  A row of the Drive list, and the slot and drive it sets.
    struct DriveChoice
    {
        int           slot  = 0;
        int           drive = 0;
        std::wstring  label;
    };

    //  The Drive list's rows for the machine's cards and a breakpoint's slot
    //  and drive, and the row with a slot and drive, or -1.
    static std::vector<DriveChoice>  GetDriveChoices (const std::vector<int> & diskSlots, int slot, int drive, int driveCount = 2);
    static int                       GetDriveChoice  (const std::vector<DriveChoice> & choices, int slot, int drive);

    //  What OK returns: the breakpoint's definition, and the message each
    //  hit writes, empty for none, with whether a hit goes on running.
    struct Result
    {
        BreakpointDefinition  definition;
        std::string           log;
        bool                  isLogGo = false;

        //  The debug project level chosen; none for a new breakpoint's
        //  Automatic, or with only one level in effect.
        std::optional<ProjectLevel>  level;

        //  The processor chosen, for a type that can be for either.
        DebugProcessor  processor = DebugProcessor::M6502;
    };

    //  The fields a type uses, which are the dialog's only visible fields
    //  besides the type.
    struct VisibleFields
    {
        bool  event     = false;
        bool  drive     = false;
        bool  mode      = false;
        bool  address   = false;
        bool  value     = false;
        bool  condition = false;
        bool  access    = false;
        bool  file      = false;
        bool  log       = false;
    };

    static VisibleFields  GetVisibleFields (Type type);

    //  A disk breakpoint's fields: a track, or for HEAD and WRITE a range
    //  such as 10:12; a sector; ADDRESS's volume, in decimal, or BLOCK's and
    //  DRIVER's block; the event's drop-down; its checks; and the prologue
    //  marks and the 13-sector format, as BPDISK writes them after ADDR,
    //  DATA and SECTORS.
    struct DiskFields
    {
        std::string  track;
        std::string  sector;
        std::string  number;
        int          choice        = 0;
        bool         isPassed      = false;
        bool         isBadChecksum = false;
        bool         isWrongTrack  = false;
        bool         isBump        = false;
        bool         isEvery       = false;
        std::string  addressMarks;
        std::string  dataMarks;
        bool         isThirteen    = false;
    };

    //  Which disk fields an event has, and their labels; a null label is a
    //  field the event does not have.
    struct DiskFieldSet
    {
        const wchar_t              * trackLabel     = nullptr;
        const wchar_t              * sectorLabel    = nullptr;
        const wchar_t              * numberLabel    = nullptr;
        const wchar_t              * choiceLabel    = nullptr;
        std::vector<std::wstring>    choices;
        bool                         isPassed       = false;
        bool                         isBadChecksum  = false;
        bool                         isWrongTrack   = false;
        bool                         isBump         = false;
        bool                         isEvery        = false;
        bool                         isAddressMarks = false;   // ADDR and SECTORS
        bool                         isDataMarks    = false;   // DATA
        bool                         isRange        = false;   // the track field takes a range
    };

    //  By the event's index into DiskBreakSpecText::GetEventWords. The
    //  arguments are what BPDISK takes after the event word.
    static DiskFieldSet  GetDiskFieldSet    (int event);
    static std::string   MakeDiskArguments  (int event, const DiskFields & fields);
    static DiskFields    ParseDiskArguments (int event, const std::string & arguments);

    //  The fields as the definition the session sets, and that definition
    //  as the line the console echoes.
    static BreakpointDefinition  ToDefinition   (const Fields & fields);
    static std::string           MakeDefinition (const Fields & fields);

    //  The fields an existing breakpoint fills in.
    static Fields  GetFields (const BreakpointInfo & info);

    //  The type an existing breakpoint is.
    static Type  GetType (const BreakpointInfo & info);

    //  Why a definition cannot be set, or nothing when it can.
    using Validator = std::function<std::string (const BreakpointDefinition & definition, DebugProcessor processor)>;

    //  The Processor list's rows, in DebugProcessor's order, and each one's
    //  PC. No rows on a machine with no Z80.
    struct ProcessorList
    {
        std::vector<std::wstring>  names;
        std::array<Word, 2>        pcs = {};
    };

    //  Whether the dialog has a Processor list, and the processor a
    //  breakpoint of a type is for when `chosen` is the list's.
    static bool            HasProcessorList (const ProcessorList & processors, Type type) { return !processors.names.empty() && HasProcessor (type); }
    static DebugProcessor  GetProcessor     (const ProcessorList & processors, Type type, DebugProcessor original, DebugProcessor chosen);

    //  The address after another processor is chosen: the new one's PC in
    //  place of the PC a new execution breakpoint starts at, and otherwise
    //  what is in the field.
    static std::wstring    GetAddressAfter  (const std::wstring & text, const std::wstring & oldPc, const std::wstring & newPc) { return (text == oldPc) ? newPc : text; }

    //  Runs the dialog modally over `owner`, on `type` when given and on
    //  the breakpoint's own type otherwise; the definition when OK. OK
    //  closes the dialog only once the validator, when given, accepts the
    //  definition; otherwise its reason is drawn under the fields. The Disk
    //  II cards' slots, the main card's first, and the main controller's
    //  number of drives are for the Drive list.
    //  A source file's name and a line in it, from 1.
    using SourcePlace = std::pair<std::wstring, int>;

    static std::optional<Result>  RunModal (HWND owner, const IDxuiTheme * theme, const BreakpointInfo & info, std::vector<int> diskSlots, int diskDriveCount, std::optional<Type> type,
                                            Validator validator, std::vector<std::wstring> sourceFiles,
                                            std::optional<SourcePlace> sourcePlace, std::vector<ProjectLevel> levels,
                                            ProcessorList processors);

    //  A new breakpoint's dialog for the type chosen, on the processor given:
    //  an execution address starts at the PC, and every other type's fields
    //  start empty.
    static std::optional<Result>  RunNew   (HWND owner, const IDxuiTheme * theme, Type type, Word pc, std::vector<int> diskSlots, int diskDriveCount, Validator validator,
                                            std::vector<std::wstring> sourceFiles, std::vector<ProjectLevel> levels, DebugProcessor processor,
                                            ProcessorList processors);

    //  The Keep for list's rows, Automatic first for a new breakpoint, and the
    //  level a row is, none for Automatic. No rows for fewer than two levels,
    //  or for a stop with no id, whose setting is the innermost level's.
    using LevelChoice = std::optional<ProjectLevel>;

    static std::vector<LevelChoice>  GetLevelChoices (const std::vector<ProjectLevel> & levels, Type type, bool isNew);

    static constexpr const wchar_t *  s_kpszAutomatic = L"Automatic";
    static constexpr const wchar_t *  s_kpszKeepTip   = L"The debug project that saves this breakpoint.\n\n"
                                                        L"Automatic:\n"
                                                        L"  In ROM: this machine\n"
                                                        L"  On a source line or symbol: the same project as the debug file\n"
                                                        L"  Anywhere else: the same project as new items";

    //  The log row's info tip text.
    static std::wstring     GetLogTip         (Type type);
    static const wchar_t *  GetDiskValuesLine ();

    //  The tip of the New drop-down's Source line row while no debug file is
    //  loaded, when the row is disabled.
    static constexpr const wchar_t *  s_kNoSourceTip   = L"Load a debug file to set a breakpoint on a source line";
    static constexpr const wchar_t *  s_kNoUnstableTip = L"Only an NMOS 6502 has unstable opcodes";

    //  The condition's info tip text for a type, and the type's heading with
    //  its article: "A memory", "An execution".
    static std::wstring     GetConditionTip (Type type, DebugProcessor processor = DebugProcessor::M6502);
    static std::wstring     GetTypeArticle  (Type type);

    //  Whether moving the focus off a field checks the fields: not while a
    //  field the type requires is empty, which only OK reports.
    static bool             IsCheckedOnFocusLoss (const Fields & fields);

    //  The disk event row's info tip text: what each event stops on.
    static const wchar_t *  GetDiskEventTip ();

protected:
    void  OnCreate              () override;
    void  OnDialogTick          () override;
    bool  TryGetMaxClientSizePx (SIZE & outSizePx) const override;

private:
    void                  ShowFieldsForType    ();
    void                  ShowDiskFields       (bool isDisk);
    void                  OnProcessorChosen    ();
    DebugProcessor        GetEditedProcessor   () const;
    void                  Resize               ();
    void                  Confirm              ();
    BreakpointDefinition  MakeEditedDefinition () const;
    Fields                GetEditedFields      () const;
    void                  CheckFields          ();
    Type                  GetSelectedType      () const;
    DiskFields            ReadDiskFields       () const;

    static std::string  ToDecimal (const std::string & hex);
    static std::string  ToHex     (const std::string & decimal);

    static Fields  GetDiskFields (const BreakpointInfo & info, Fields fields);


    const IDxuiTheme             * m_theme              = nullptr;
    BreakpointInfo                 m_info;
    std::optional<Type>            m_presetType;
    std::optional<std::wstring>    m_newAddress;
    std::optional<Result>          m_result;
    Validator                      m_validator;
    bool                           m_isCheckDue         = false;   // the focus moved off a field
    DxuiFieldError                 m_error;
    ProcessorList                  m_processors;
    DxuiLabel                      m_processorLabel;
    DxuiComboBox                   m_processor;
    DxuiLabel                      m_accessLabel;
    DxuiLabel                      m_modeLabel;
    DxuiLabel                      m_addressLabel;
    DxuiLabel                      m_fileLabel;
    DxuiLabel                      m_valueLabel;
    DxuiLabel                      m_conditionLabel;
    DxuiLabel                      m_eventLabel;
    DxuiLabel                      m_driveLabel;
    DxuiLabel                      m_logLabel;
    DxuiLabel                      m_logGoLabel;
    DxuiCheckbox                   m_accessRead;
    DxuiCheckbox                   m_accessWrite;
    Type                           m_type               = Type::Execute;
    DxuiComboBox                   m_mode;
    DxuiComboBox                   m_event;
    DxuiComboBox                   m_drive;
    DxuiComboBox                   m_file;
    std::vector<int>               m_diskSlots;
    int                            m_diskDriveCount     = 2;
    std::vector<DriveChoice>       m_driveChoices;
    std::vector<std::wstring>      m_sourceFiles;
    std::optional<SourcePlace>     m_sourcePlace;
    std::vector<LevelChoice>       m_levelChoices;
    DxuiLabel                      m_levelLabel;
    DxuiComboBox                   m_level;
    DxuiInfoTip                    m_levelTip;
    DxuiTextInput                  m_address;
    DxuiTextInput                  m_value;
    DxuiTextInput                  m_condition;
    DxuiInfoTip                    m_conditionTip;
    DxuiTextInput                  m_log;
    DxuiCheckbox                   m_logGo;
    DxuiInfoTip                    m_logTip;
    DxuiLabel                      m_diskTrackLabel;
    DxuiLabel                      m_diskSectorLabel;
    DxuiLabel                      m_diskNumberLabel;
    DxuiLabel                      m_diskChoiceLabel;
    DxuiLabel                      m_diskAddressMarksLabel;
    DxuiLabel                      m_diskDataMarksLabel;
    DxuiLabel                      m_diskCheckLabels[6];
    DxuiInfoTip                    m_eventTip;
    DxuiInfoTip                    m_choiceTip;
    DxuiTextInput                  m_diskTrack;
    DxuiTextInput                  m_diskSector;
    DxuiTextInput                  m_diskNumber;
    DxuiComboBox                   m_diskChoice;
    DxuiCheckbox                   m_diskPassed;
    DxuiCheckbox                   m_diskBadChecksum;
    DxuiCheckbox                   m_diskWrongTrack;
    DxuiCheckbox                   m_diskBump;
    DxuiCheckbox                   m_diskEvery;
    DxuiCheckbox                   m_diskThirteen;
    DxuiTextInput                  m_diskAddressMarks;
    DxuiTextInput                  m_diskDataMarks;
    int                            m_diskFieldSetEvent  = -1;
    BreakpointDialogPanel        * m_body               = nullptr;
};
