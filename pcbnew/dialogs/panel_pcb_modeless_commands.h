/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PANEL_PCB_MODELESS_COMMANDS_H
#define PANEL_PCB_MODELESS_COMMANDS_H

#include <widgets/resettable_panel.h>

class PCBNEW_SETTINGS;
class wxCheckBox;

/**
 * Preferences page for the board editor's modeless commands (quick typed commands in
 * the PADS/Xpedition tradition).  Also serves as the in-app command reference: the
 * "help" modeless command opens this page.
 */
class PANEL_PCB_MODELESS_COMMANDS : public RESETTABLE_PANEL
{
public:
    PANEL_PCB_MODELESS_COMMANDS( wxWindow* aParent, PCBNEW_SETTINGS* aCfg );

    bool TransferDataToWindow() override;
    bool TransferDataFromWindow() override;

    void ResetPanel() override;

private:
    PCBNEW_SETTINGS* m_cfg;

    wxCheckBox* m_enable;
    wxCheckBox* m_keepOpen;
    wxCheckBox* m_keepEdgeCuts;
};

#endif // PANEL_PCB_MODELESS_COMMANDS_H
