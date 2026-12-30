#pragma once

#include "Ui/Debugger/FieldDialogPanel.h"
#include "Ui/Debugger/PascalLabelChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelDialog
//
//  An identifier, and for a variable or a field a type, for something in a program
//  Casso decompiled. A line of Pascal with several things in it has them in a
//  drop-down. OK takes the text once it can be a label, and puts the reason under
//  the fields when it can't.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabelDialog : public DxuiDialogWindow
{
public:
    //  Runs the dialog modally over `owner`; the commands to run, none when
    //  canceled.
    static std::vector<std::string>  RunModal (HWND owner, const IDxuiTheme * theme, const PascalLabelChoices & choices);

protected:
    void                              OnCreate   () override;
    void                              SetChoices (const PascalLabelChoices & choices) { m_choices = choices; }
    const std::vector<std::string>  & GetResult  () const { return m_result; }

private:
    static constexpr int  kRemoveId = 100;

    void  ShowChoice (int choice);
    void  Accept     ();

    const IDxuiTheme          * m_theme  = nullptr;
    PascalLabelChoices          m_choices;
    std::vector<std::string>    m_result;
    DxuiLabel                   m_choiceLabel;
    DxuiLabel                   m_identifierLabel;
    DxuiLabel                   m_typeLabel;
    DxuiLabel                   m_error;
    DxuiComboBox                m_choice;
    DxuiTextInput               m_identifier;
    DxuiTextInput               m_type;
    DxuiButton                * m_remove = nullptr;
    FieldDialogPanel          * m_body   = nullptr;
};
