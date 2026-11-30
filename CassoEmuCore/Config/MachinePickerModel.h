#pragma once

#include "Pch.h"

#include "Config/LaunchPlacement.h"
#include "Config/StockMachineList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel
//
//  The machine picker's state: one row per saved machine with its check
//  against the image, the selected row, and the temporary-copy checkbox.
//  A machine that takes the image as it is opens as it is, or as a
//  temporary copy when the box is checked. A machine without what the image
//  requires opens only as a temporary copy. A machine that can't boot the
//  image doesn't open.
//
////////////////////////////////////////////////////////////////////////////////

class MachinePickerModel
{
public:
    struct Row
    {
        const StockMachine  * machine = nullptr;
        MachineCheck          check;
    };

    void                  SetRows      (std::vector<Row> rows, std::string_view lastSelectedId);
    void                  Select       (int index);
    void                  SetTemporary (bool temporary) { m_isTemporary = temporary; }

    const std::vector<Row> &  GetRows      () const { return m_rows; }
    int                       GetSelected  () const { return m_selected; }
    bool                      IsTemporary  () const { return m_isTemporary; }
    bool                      CanOpen      () const;
    bool                      CanCopy      () const;
    std::wstring              GetCopyLabel () const;

    //  The selected machine's id; empty when nothing is selected.
    std::string               GetSelectedId () const;

private:
    const Row *  GetSelectedRow () const;

    std::vector<Row>  m_rows;
    int               m_selected    = -1;
    bool              m_isTemporary = false;
};
