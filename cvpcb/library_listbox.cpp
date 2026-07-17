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

#include <trace_helpers.h>

#include <cvpcb_mainframe.h>
#include <cvpcb_id.h>
#include <wx/log.h>
#include <wx/wupdlock.h>
#include "lib_tree_model_adapter.h"


/***************************************/
/* ListBox handling the library list */
/***************************************/

LIBRARY_LISTBOX::LIBRARY_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId,
                                  wxWindow* aWindowParent ) :
        ITEMS_LISTBOX_BASE( aParent, aId, wxDefaultPosition, wxDefaultSize, wxLC_SINGLE_SEL,
                            aWindowParent )
{
}


int LIBRARY_LISTBOX::GetCount()
{
    return static_cast<int>( m_libraryList.Count() );
}


wxString LIBRARY_LISTBOX::GetSelectedLibrary()
{
    wxString libName;
    int      ii = GetFirstSelected();

    if( ii >= 0 )
    {
        libName = m_libraryList[ii];
        libName.Trim( false );

        if( libName.StartsWith( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol() ) )
            libName = libName.substr( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol().length() );
    }

    return libName;
}


void LIBRARY_LISTBOX::SetSelectedLibrary( const wxString& aLibrary )
{
    for( unsigned int ii = 0; ii < m_libraryList.size(); ++ii )
    {
        wxString candidate = m_libraryList[ii];
        candidate.Trim( false );

        if( candidate.StartsWith( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol() ) )
            candidate = candidate.substr( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol().length() );

        if( candidate == aLibrary )
        {
            SetSelection( ii );
            return;
        }
    }
}


void LIBRARY_LISTBOX::AppendLine( const wxString& text )
{
    m_allLibraries.Add( wxT( " " ) + text );
}


wxString LIBRARY_LISTBOX::OnGetItemText( long item, long column ) const
{
    if( item < 0 || item >= static_cast<long>( m_libraryList.GetCount() ) )
        return wxEmptyString;

    wxString label = m_libraryList.Item( item );
    label.Trim( false );

    if( label.StartsWith( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol() ) )
        label = label.substr( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol().length() );

    return label;
}


void LIBRARY_LISTBOX::SetSelection( int index, bool State )
{
    if( index >= GetCount() )
        index = GetCount() - 1;

    if( (index >= 0)  && (GetCount() > 0) )
    {
#ifndef __WXMAC__
        Select( index, State );
#endif
        EnsureVisible( index );
#ifdef __WXMAC__
        Refresh();
#endif
    }
}


void LIBRARY_LISTBOX::Finish()
{
    rebuildFilter();
}


void LIBRARY_LISTBOX::ClearList()
{
    m_allLibraries.clear();
    m_libraryList.clear();
    SetItemCount( 0 );
}


void LIBRARY_LISTBOX::SetFilter( const wxString& aFilter, FILTER_MODE aMode )
{
    wxString selected = GetSelectedLibrary();
    m_filter = aFilter.Lower();
    m_filterMode = aMode;
    m_rebuildingFilter = true;
    rebuildFilter();

    for( unsigned int ii = 0; ii < m_libraryList.size(); ++ii )
    {
        wxString candidate = m_libraryList[ii];
        candidate.Trim( false );

        if( candidate.StartsWith( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol() ) )
            candidate = candidate.substr( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol().length() );

        if( candidate == selected )
        {
            SetSelection( ii );
            break;
        }
    }

    m_rebuildingFilter = false;
}


void LIBRARY_LISTBOX::rebuildFilter()
{
    wxArrayString filteredLibraries;

    for( const wxString& entry : m_allLibraries )
    {
        wxString name = entry;
        name.Trim( false );
        bool pinned = name.StartsWith( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol() );

        if( m_filterMode == SHOW_PINNED_LIBRARIES && !pinned )
            continue;

        wxString searchable = pinned
                                      ? name.substr( LIB_TREE_MODEL_ADAPTER::GetPinningSymbol().length() )
                                      : name;

        if( !m_filter.IsEmpty() && searchable.Lower().Find( m_filter ) == wxNOT_FOUND )
            continue;

        filteredLibraries.Add( entry );
    }

    // wxGTK may request virtual row text while the item count is changing.  Keep the old
    // backing array valid until the control has discarded its old rows, then install the new
    // array and count as one frozen update.
    wxWindowUpdateLocker freeze( this );
    DeselectAll();
    DeleteAllItems();
    m_libraryList = std::move( filteredLibraries );
    SetItemCount( m_libraryList.Count() );

    if( m_libraryList.Count() )
    {
        RefreshItems( 0L, m_libraryList.Count() - 1 );
        UpdateWidth();
    }
    else
    {
        Refresh();
    }
}


BEGIN_EVENT_TABLE( LIBRARY_LISTBOX, ITEMS_LISTBOX_BASE )
    EVT_CHAR( LIBRARY_LISTBOX::OnChar )
    EVT_LIST_ITEM_SELECTED( ID_CVPCB_LIBRARY_LIST, LIBRARY_LISTBOX::OnSelectLibrary )
END_EVENT_TABLE()


void LIBRARY_LISTBOX::OnChar( wxKeyEvent& event )
{
    wxLogTrace( kicadTraceKeyEvent, wxS( "LIBRARY_LISTBOX::OnChar %s" ), dump( event ) );

    int key = event.GetKeyCode();

    switch( key )
    {
    case WXK_HOME:
    case WXK_END:
    case WXK_UP:
    case WXK_DOWN:
    case WXK_PAGEUP:
    case WXK_PAGEDOWN:
        event.Skip();
        return;

    default:
        break;
    }

    // Search for an item name starting by the key code:
    key = toupper(key);

    for( unsigned ii = 0; ii < m_libraryList.GetCount(); ii++ )
    {
        wxString text = m_libraryList.Item( ii );

        // Search for the start char of the footprint name.  Skip the line number.
        text.Trim( false );      // Remove leading spaces in line
        unsigned jj = 0;

        for( ; jj < text.Len(); jj++ )
        {
            // skip line number
            if( text[jj] == ' ' )
                break;
        }

        for( ; jj < text.Len(); jj++ )
        {
            // skip blanks
            if( text[jj] != ' ' )
                break;
        }

        int start_char = toupper( text[jj] );

        if( key == start_char )
        {
            SetSelection( ii, true );   // Ensure visible
            break;
        }
    }

    event.Skip();
}


void LIBRARY_LISTBOX::OnSelectLibrary( wxListEvent& event )
{
    if( m_rebuildingFilter )
        return;

    // Apply the filter
    GetParent()->SetFootprintFilter( FOOTPRINTS_LISTBOX::FILTERING_BY_LIBRARY,
                                     CVPCB_MAINFRAME::FILTER_ENABLE );

    SetFocus();
    GetParent()->OnSelectComponent( event );
}
