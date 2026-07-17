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

#include <dialogs/dialog_modeless_command.h>

#include <widgets/ui_common.h>

#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>


DIALOG_MODELESS_COMMAND::DIALOG_MODELESS_COMMAND( wxWindow* aParent, const wxString& aTitle,
                                                  INTERPRETER aInterpreter, EXECUTOR aExecutor,
                                                  bool aKeepOpen ) :
        wxDialog( aParent, wxID_ANY, aTitle, wxDefaultPosition, wxDefaultSize,
                  wxCAPTION | wxBORDER_SIMPLE ),
        m_interpreter( std::move( aInterpreter ) ),
        m_executor( std::move( aExecutor ) ),
        m_keepOpen( aKeepOpen )
{
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    m_input = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                              wxTE_PROCESS_ENTER );
    m_input->SetFont( KIUI::GetMonospacedUIFont() );
    m_input->SetMinSize( wxSize( FromDIP( 360 ), -1 ) );
    sizer->Add( m_input, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP( 6 ) );

    m_hint = new wxStaticText( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                               wxST_ELLIPSIZE_END );
    m_hint->SetForegroundColour( wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );
    sizer->Add( m_hint, 0, wxEXPAND | wxALL, FromDIP( 6 ) );

    SetSizer( sizer );

    if( m_interpreter )
        m_hint->SetLabel( m_interpreter( wxEmptyString ) );

    Fit();
    CentreOnParent();

    m_input->Bind( wxEVT_TEXT, &DIALOG_MODELESS_COMMAND::onText, this );
    m_input->Bind( wxEVT_TEXT_ENTER, &DIALOG_MODELESS_COMMAND::onTextEnter, this );
    Bind( wxEVT_CHAR_HOOK, &DIALOG_MODELESS_COMMAND::onCharHook, this );

    m_input->SetFocus();
}


wxString DIALOG_MODELESS_COMMAND::GetCommand() const
{
    return m_input->GetValue();
}


void DIALOG_MODELESS_COMMAND::onText( wxCommandEvent& aEvent )
{
    if( m_interpreter )
        m_hint->SetLabel( m_interpreter( m_input->GetValue() ) );
}


void DIALOG_MODELESS_COMMAND::onTextEnter( wxCommandEvent& aEvent )
{
    if( m_executor && m_keepOpen )
    {
        if( m_executor( m_input->GetValue() ) )
            m_input->Clear();       // resets the hint to the help text via wxEVT_TEXT
    }
    else
    {
        EndModal( wxID_OK );
    }
}


void DIALOG_MODELESS_COMMAND::onCharHook( wxKeyEvent& aEvent )
{
    if( aEvent.GetKeyCode() == WXK_ESCAPE )
        EndModal( wxID_CANCEL );
    else
        aEvent.Skip();
}
