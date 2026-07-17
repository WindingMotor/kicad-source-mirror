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

#ifndef DIALOG_MODELESS_COMMAND_H
#define DIALOG_MODELESS_COMMAND_H

#include <functional>

#include <wx/dialog.h>

class wxStaticText;
class wxTextCtrl;

/**
 * Quick-entry window for "modeless commands" in the PADS/Xpedition tradition: a small
 * popup with a pre-focused text field where the user types a short command such as
 * "l2" or "z1+sst".  Enter executes the command and closes the window; Escape cancels.
 *
 * The dialog itself knows nothing about the command language.  Each editor supplies an
 * interpreter callback that maps the current input to a human-readable hint (shown live
 * below the text field), and executes the returned command string after ShowModal()
 * returns wxID_OK.
 */
class DIALOG_MODELESS_COMMAND : public wxDialog
{
public:
    /// Return a one-line description of what aCommand would do (or an error message).
    using INTERPRETER = std::function<wxString( const wxString& aCommand )>;

    /// Execute aCommand; return false if it was invalid.
    using EXECUTOR = std::function<bool( const wxString& aCommand )>;

    /**
     * @param aExecutor if provided together with aKeepOpen, Enter executes the command
     *                  in place and clears the field for the next one; otherwise Enter
     *                  ends the dialog with wxID_OK and the caller executes GetCommand().
     */
    DIALOG_MODELESS_COMMAND( wxWindow* aParent, const wxString& aTitle,
                             INTERPRETER aInterpreter, EXECUTOR aExecutor = nullptr,
                             bool aKeepOpen = false );

    wxString GetCommand() const;

private:
    void onText( wxCommandEvent& aEvent );
    void onTextEnter( wxCommandEvent& aEvent );
    void onCharHook( wxKeyEvent& aEvent );

    wxTextCtrl*   m_input;
    wxStaticText* m_hint;
    INTERPRETER   m_interpreter;
    EXECUTOR      m_executor;
    bool          m_keepOpen;
};

#endif // DIALOG_MODELESS_COMMAND_H
