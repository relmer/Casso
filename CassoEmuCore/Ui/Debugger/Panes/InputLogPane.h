#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogPane
//
//  The input log (FR-214): the host's input from the input journal and the
//  guest's reads of the keyboard and game port, each read only when its
//  value differs from the last read of the same source, with the cycle,
//  source, address, value and meaning, and the host's clock as an optional
//  column.
//
//  The filters are those of the emulator's old Input window: the guest's
//  keyboard, joystick and paddle reads, and the host's keyboard, with the
//  host's mouse added. Each paddle pair is viewed as a joystick or as two
//  paddles, and its view sets both the labels of its axes and which of the
//  joystick and paddle filters lists it. The PTRIG strobe arms both pairs,
//  so either filter lists it, but only a strobe whose next paddle row is a
//  read is listed: a loop that strobes without reading lists nothing.
//
////////////////////////////////////////////////////////////////////////////////

class InputLogPane : public EventLogPane<InputEvent>
{
public:
    enum Column : size_t
    {
        kTime,
        kCycle,
        kSource,
        kAddress,
        kPc,
        kInstruction,
        kInput,
        kValue,
        kMeaning,
        kColumnCount,
    };

    enum Lane : size_t
    {
        kGuestKeyboard,
        kJoystick,
        kPaddle,
        kHostKeyboard,
        kHostMouse,
        kLaneCount,
    };

    //  The first headings, in the saved options, with the Cycle column visible
    //  by default. Options saved before it have no headings field.
    static constexpr int  kCycleHeadingsVersion       = 1;

    //  The first headings with an Instruction column.
    static constexpr int  kInstructionHeadingsVersion = 2;
    static constexpr int  kPcHeadingsVersion          = 3;
    static constexpr int  kHeadingsVersion            = 3;

    //  The function that returns the symbol at or before an address, or an
    //  empty string.
    using SymbolFn = std::function<std::wstring (Word address)>;

    //  Which part of the game port an event is of: neither pair, one of
    //  them, or both at once.
    enum class GamePort
    {
        None,
        Pair0,
        Pair1,
        Both,
    };

    InputLogPane (DxuiListView * list, RequestFn request);

    void  SetSymbolFn          (SymbolFn symbol) { m_symbol = std::move (symbol); }
    void  SetLaneShown         (Lane lane, bool isShown);
    bool  IsLaneShown          (Lane lane) const { return m_lanes[lane]; }
    void  SetPairJoystick      (int pair, bool isJoystick);
    bool  IsPairJoystick       (int pair) const  { return m_isPairJoystick[(size_t) (pair & 1)]; }

    //  The //c wires its mouse button to $C063, pressed when bit 7 is clear.
    void  SetMouseButtonAtC063 (bool isMouseButton);

    //  The filters, pair views and columns as text for the preferences, and
    //  back.
    std::string   GetOptionsText () const;
    void          SetOptionsText (const std::string & text);

    static const wchar_t *  GetLaneLabel (Lane lane);
    static const wchar_t *  GetLaneTip   (Lane lane);
    static GamePort         GetGamePort  (const InputEvent & event);

    //  An event's cells: the soft switch a guest's access went to, the key
    //  or line, host or guest alike, the value, and the line written out.
    struct EventText
    {
        std::wstring  address;
        std::wstring  input;
        std::wstring  value;
        std::wstring  meaning;
    };

    void  FormatEvent (const InputEvent & event, EventText & out) const;

    //  A key's name in the Input column: the character, or a word for a
    //  control key ("Return", "Esc", "Ctrl+C").
    static std::wstring  GetKeyName  (uint8_t ascii);

    //  That name as the Meaning column has it, with a character in quotes.
    static std::wstring  FormatKey   (uint8_t ascii);
    std::wstring         GetAxisName (int axis) const;

    //  An Apple /// joystick switch by its address, "Port A switch 0".
    static std::wstring  GetApple3SwitchName (Word address);

protected:
    ColumnSpecs                               GetColumnSpecs        () const override;
    void                                      PrepareView           (const std::vector<Row> & rows, size_t from) override;
    size_t                                    GetSettledCount       (const std::vector<Row> & rows, size_t count) const override;
    bool                                      Matches               (const Row & row, size_t index) const override;
    IEventLogFilter::Kind                     GetFilterKind         (size_t column) const override { return (column == kSource || column == kInput || column == kValue) ? IEventLogFilter::Kind::Values : (column == kAddress) ? IEventLogFilter::Kind::Compare : EventLogPane::GetFilterKind (column); }
    void                                      MakeCells             (const Row & row, Cells & out) const override;
    size_t                                    GetLabelColumn        () const override { return kSource; }
    size_t                                    GetTextColumn         () const override { return kMeaning; }
    std::optional<std::pair<size_t, size_t>>  GetInstructionColumns () const override { return std::pair<size_t, size_t> (kPc, kInstruction); }
    std::optional<uint64_t>                   GetFilterKey          (const Row & row, size_t column) const override;

private:
    static constexpr Word     kOpenApple   = 0xC061;
    static constexpr Word     kClosedApple = 0xC062;
    static constexpr Word     kButton2     = 0xC063;
    static constexpr Word     kPaddle0     = 0xC064;
    static constexpr Word     kPaddle1     = 0xC065;
    static constexpr Word     kPaddle2     = 0xC066;
    static constexpr Word     kPaddle3     = 0xC067;
    static constexpr uint8_t  kHighBit     = 0x80;

    //  The Apple ///'s joystick switches and the KB port's lines.
    static constexpr Word     kApple3PortBSwitch1 = 0xC060;
    static constexpr Word     kApple3PortASwitch0 = 0xC061;
    static constexpr Word     kApple3PortBSwitch0 = 0xC062;
    static constexpr Word     kApple3PortASwitch1 = 0xC063;
    static constexpr uint8_t  kKbAnyKey           = 0x01;
    static constexpr uint8_t  kKbShift            = 0x02;
    static constexpr uint8_t  kKbControl          = 0x04;
    static constexpr uint8_t  kKbAlphaLock        = 0x08;
    static constexpr uint8_t  kKbApple1           = 0x10;
    static constexpr uint8_t  kKbApple2           = 0x20;

    static constexpr int      kAxesPerPair = 2;
    static constexpr int      kAxisCount   = 4;

    static std::wstring     GetLineName   (uint16_t line);
    static bool             IsSwitchLine  (uint16_t line);

    void          SetInstructionCells (const InputEvent & event, Cells & out) const;

    //  For each row, whether it is a PTRIG strobe whose next paddle row is a
    //  read.
    std::vector<bool>             m_isTriggerRead;
    std::array<bool, kLaneCount>  m_lanes                 = { true, true, true, true, true };
    std::array<bool, 2>           m_isPairJoystick        = { true, true };
    bool                          m_isMouseButtonAtC063   = false;
    SymbolFn                      m_symbol;
};
