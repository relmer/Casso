#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/UltimaEditSession.h"

class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPageHost
//
//  What the pages of the Ultima editor use of its window.
//
////////////////////////////////////////////////////////////////////////////////

struct UltimaPageHost
{
    const IDxuiTheme                      * theme  = nullptr;
    HWND                                    hwnd   = nullptr;
    IDxuiTextRenderer                     * text   = nullptr;
    DxuiHwndSource                        * popups = nullptr;
    std::function<void (IDxuiControl *)>    focus;
    std::function<void()>                   onChanged;        // after an edit
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldControls
//
//  A control for each number, choice, and check box of an entry of the
//  editor. An edit goes to the session, then to the host's onChanged.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaFieldControls
{
public:
    using Id = UltimaField::Id;

    struct Number
    {
        UltimaField    field;
        DxuiLabel      label;
        DxuiTextInput  input;
    };

    struct Choice
    {
        UltimaField       field;
        DxuiLabel         label;
        DxuiComboBox      combo;
        std::vector<int>  values;      // of the drop-down's items
    };

    struct Flag
    {
        UltimaField   field;
        DxuiCheckbox  box;
    };

    void                 Init         (const UltimaPageHost & host, UltimaEditSession & session);
    void                 AddNumber    (const UltimaField & field);
    void                 AddChoice    (const UltimaField & field);
    void                 AddFlag      (const UltimaField & field);

    //  The entry's values in every control.
    void                 Load         (size_t entry);

    //  Enables each control the rules allow, and removes the error color from
    //  the labels.
    void                 Refresh      ();

    //  The label of the field's control. Null when it has none.
    DxuiLabel          * FindLabel    (Id id, int index);

    Number             * FindNumber   (Id id, int index = 0) const;
    Choice             * FindChoice   (Id id, int index = 0) const;
    IDxuiControl       * FindControl  (Id id, int index = 0) const;

    const std::vector<std::unique_ptr<Number>> & GetNumbers () const { return m_numbers; }
    const std::vector<std::unique_ptr<Choice>> & GetChoices () const { return m_choices; }
    const std::vector<std::unique_ptr<Flag>>   & GetFlags   () const { return m_flags; }

    static void          StyleInput   (DxuiTextInput & input, const UltimaPageHost & host);
    static void          StyleLabel   (DxuiLabel & label);
    static bool          HasSpin      (const UltimaField & field);

private:
    void                 LoadNumber   (Number & number);
    void                 LoadChoice   (Choice & choice);
    void                 OnNumber     (const Number & number, const std::wstring & text);
    void                 OnChoice     (const Choice & choice, int index);
    void                 OnFlag       (const Flag & flag, bool isChecked);

    UltimaPageHost                         m_host;
    UltimaEditSession                    * m_session   = nullptr;
    size_t                                 m_entry     = 0;
    bool                                   m_isLoading = false;
    std::vector<std::unique_ptr<Number>>   m_numbers;
    std::vector<std::unique_ptr<Choice>>   m_choices;
    std::vector<std::unique_ptr<Flag>>     m_flags;
};
