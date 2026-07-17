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

#include <dialogs/panel_pcb_modeless_commands.h>

#include <pcbnew_settings.h>
#include <widgets/ui_common.h>

#include <wx/checkbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbox.h>


PANEL_PCB_MODELESS_COMMANDS::PANEL_PCB_MODELESS_COMMANDS( wxWindow* aParent,
                                                          PCBNEW_SETTINGS* aCfg ) :
        RESETTABLE_PANEL( aParent ),
        m_cfg( aCfg )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* intro = new wxStaticText(
            this, wxID_ANY,
            _( "Modeless commands are short typed commands for changing editor state "
               "without leaving the canvas.  Press the Modeless Command hotkey (Q by "
               "default), type a command, and press Enter." ) );
    mainSizer->Add( intro, 0, wxEXPAND | wxALL, 10 );

    m_enable = new wxCheckBox( this, wxID_ANY, _( "Enable modeless commands" ) );
    mainSizer->Add( m_enable, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    m_keepOpen = new wxCheckBox( this, wxID_ANY,
                                 _( "Keep the command window open after executing" ) );
    m_keepOpen->SetToolTip( _( "Execute the command and clear the field for the next "
                               "command instead of closing the window" ) );
    mainSizer->Add( m_keepOpen, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    m_keepEdgeCuts = new wxCheckBox( this, wxID_ANY,
                                     _( "Always keep the board outline visible in 'show "
                                        "only' (z) commands" ) );
    mainSizer->Add( m_keepEdgeCuts, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10 );

    wxStaticBoxSizer* refSizer = new wxStaticBoxSizer( wxVERTICAL, this,
                                                       _( "Command Reference" ) );

    wxStaticText* reference = new wxStaticText(
            refSizer->GetStaticBox(), wxID_ANY,
            _( "l <layer>          Set active layer (l1, l2, ... lt, lb).  While routing,\n"
               "                   this inserts a via at the current position.\n"
               "z <layers>         Show only the given layers (z1, zt, zsst, z1+sst)\n"
               "z +/-<layer>       Add/remove layers from the visible set (z+sst)\n"
               "zz                 Show all enabled layers\n"
               "w <width>          Set track width in current units (w 0.25)\n"
               "v <dia> [<drill>]  Set via size and optional drill (v 0.6 0.3)\n"
               "n <net>            Highlight a net by name; n alone clears highlighting\n"
               "s <refdes>         Focus on a footprint by reference (s R5)\n"
               "g<n>               Switch to grid preset n\n"
               "un [<n>] / re [<n>]  Undo / redo n times\n"
               "ui / um / umm      Set units to inches / mils / millimeters\n"
               "help or ?          Open this page\n"
               "\n"
               "Layer tokens: numbers are copper layers in stacking order (1 = front),\n"
               "t/b outer copper, sst/ssb silkscreen, smt/smb solder mask, pmt/pmb paste,\n"
               "adt/adb assembly drawings, ec board edges.  In z commands: e all copper,\n"
               "i inner copper, o outer copper, a active layer." ) );
    reference->SetFont( KIUI::GetMonospacedUIFont() );
    refSizer->Add( reference, 0, wxEXPAND | wxALL, 6 );

    mainSizer->Add( refSizer, 0, wxEXPAND | wxALL, 10 );

    SetSizer( mainSizer );
}


bool PANEL_PCB_MODELESS_COMMANDS::TransferDataToWindow()
{
    m_enable->SetValue( m_cfg->m_ModelessCommands.enabled );
    m_keepOpen->SetValue( m_cfg->m_ModelessCommands.keep_open );
    m_keepEdgeCuts->SetValue( m_cfg->m_ModelessCommands.keep_edge_cuts_visible );
    return true;
}


bool PANEL_PCB_MODELESS_COMMANDS::TransferDataFromWindow()
{
    m_cfg->m_ModelessCommands.enabled = m_enable->GetValue();
    m_cfg->m_ModelessCommands.keep_open = m_keepOpen->GetValue();
    m_cfg->m_ModelessCommands.keep_edge_cuts_visible = m_keepEdgeCuts->GetValue();
    return true;
}


void PANEL_PCB_MODELESS_COMMANDS::ResetPanel()
{
    m_enable->SetValue( true );
    m_keepOpen->SetValue( false );
    m_keepEdgeCuts->SetValue( true );
}
