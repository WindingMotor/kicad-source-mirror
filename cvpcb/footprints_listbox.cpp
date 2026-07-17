/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2016 Jean-Pierre Charras, jp.charras at wanadoo.fr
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

#include <footprint_filter.h>
#include <tool/tool_manager.h>
#include <trace_helpers.h>
#include <wx/log.h>
#include <wx/wupdlock.h>

#include <cvpcb_id.h>
#include <cvpcb_mainframe.h>
#include <tools/cvpcb_actions.h>

FOOTPRINTS_LISTBOX::FOOTPRINTS_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId,
                                        wxWindow* aWindowParent ) :
        ITEMS_LISTBOX_BASE( aParent, aId, wxDefaultPosition, wxDefaultSize,
                            wxLC_SINGLE_SEL | wxNO_BORDER, aWindowParent )
{
}


int FOOTPRINTS_LISTBOX::GetCount()
{
    return static_cast<int>( m_footprintList.Count() );
}


wxString FOOTPRINTS_LISTBOX::GetSelectedFootprint()
{
    int ii = GetFirstSelected();

    if( ii >= 0 && ii < static_cast<int>( m_footprintIds.size() ) )
        return m_footprintIds[ii];

    return wxEmptyString;
}


wxString FOOTPRINTS_LISTBOX::OnGetItemText( long item, long column ) const
{
    if( item < 0 || item >= static_cast<long>( m_footprintList.GetCount() ) )
        return wxEmptyString;

    return m_footprintList.Item( item );
}


void FOOTPRINTS_LISTBOX::SetSelection( int aIndex, bool aState )
{
    if( aIndex >= GetCount() )
        aIndex = GetCount() - 1;

    if( aIndex >= 0 && GetCount() > 0)
    {
        Select( aIndex, aState );
        EnsureVisible( aIndex );
        Refresh();
    }
}


void FOOTPRINTS_LISTBOX::SetSelectedFootprint( const LIB_ID& aFPID )
{
    wxString id = aFPID.Format().wx_str();

    for( int i = 0; i < GetCount(); ++i )
    {
        if( m_footprintIds[i].CmpNoCase( id ) == 0 )
        {
            SetSelection( i, true );
            return;
        }
    }
}


void FOOTPRINTS_LISTBOX::SetFootprints( FOOTPRINT_LIST& aList, const wxString& aLibName,
                                        COMPONENT* aComponent,
                                        const wxString &aFootPrintFilterPattern,
                                        int aFilterType )
{
    wxArrayString newList;
    wxArrayString newIds;
    wxString      msg;
    wxString      oldSelection;

    FOOTPRINT_FILTER filter( aList );

    if( aFilterType & FILTERING_BY_COMPONENT_FP_FILTERS && aComponent )
        filter.FilterByFootprintFilters( aComponent->GetFootprintFilters() );

    if( aFilterType & FILTERING_BY_PIN_COUNT && aComponent )
    {
        int pc = aComponent->GetPinCount();
        wxLogTrace( "CVPCB_PINCOUNT",
                    wxT( "FOOTPRINTS_LISTBOX::SetFootprints: ref='%s' pinCount filter=%d" ),
                    aComponent->GetReference(), pc );
        filter.FilterByPinCount( pc );
    }

    if( aFilterType & FILTERING_BY_LIBRARY )
        filter.FilterByLibrary( aLibName );

    if( !aFootPrintFilterPattern.IsEmpty() )
        filter.FilterByTextPattern( aFootPrintFilterPattern );

    if( GetSelection() >= 0 && GetSelection() < static_cast<int>( m_footprintIds.GetCount() ) )
        oldSelection = m_footprintIds[GetSelection()];

    bool showLibrary = !( aFilterType & FILTERING_BY_LIBRARY ) || aLibName.IsEmpty();

    for( const FOOTPRINT_INFO& i : filter )
    {
        wxString footprintId = i.GetLIB_ID().Format().wx_str();

        if( showLibrary )
            msg = footprintId;
        else
            msg = i.GetFootprintName();

        newList.Add( msg );
        newIds.Add( footprintId );
    }

    if( newList == m_footprintList && newIds == m_footprintIds )
        return;

    m_footprintList = newList;
    m_footprintIds = newIds;

    int selection = m_footprintIds.Index( oldSelection, false );

    if( selection == wxNOT_FOUND )
        selection = 0;

    // Do NOT call wxSafeYield() here. It disables all top-level windows while it runs, which
    // greys out the search control and drops keystrokes mid-filter. The update locker and
    // virtual-list refresh below keep the list consistent without a yield.
    DeselectAll();
    wxWindowUpdateLocker freeze( this );
    DeleteAllItems();

    if( m_footprintList.GetCount() )
    {
        SetItemCount( m_footprintList.GetCount() );
        SetSelection( selection, true );
        RefreshItems( 0L, m_footprintList.GetCount() - 1 );
        UpdateWidth();
    }
}


BEGIN_EVENT_TABLE( FOOTPRINTS_LISTBOX, ITEMS_LISTBOX_BASE )
    EVT_CHAR( FOOTPRINTS_LISTBOX::OnChar )
    EVT_LIST_ITEM_SELECTED( ID_CVPCB_FOOTPRINT_LIST, FOOTPRINTS_LISTBOX::OnLeftClick )
    EVT_LIST_ITEM_ACTIVATED( ID_CVPCB_FOOTPRINT_LIST, FOOTPRINTS_LISTBOX::OnLeftDClick )
END_EVENT_TABLE()


void FOOTPRINTS_LISTBOX::OnLeftClick( wxListEvent& event )
{
    if( m_isClosing )
        return;

    GetParent()->RefreshFootprintViewer();
}


void FOOTPRINTS_LISTBOX::OnLeftDClick( wxListEvent& event )
{
    if( m_isClosing )
        return;

    GetParent()->GetToolManager()->RunAction( CVPCB_ACTIONS::associate );
}


void FOOTPRINTS_LISTBOX::OnChar( wxKeyEvent& event )
{
    if( m_isClosing )
        return;

    wxLogTrace( kicadTraceKeyEvent, wxS( "FOOTPRINTS_LISTBOX::OnChar %s" ), dump( event ) );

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

    // Search for an item name starting with the pressed key.
    key = toupper( key );

    for( unsigned ii = 0; ii < m_footprintList.GetCount(); ii++ )
    {
        wxString text = m_footprintList.Item( ii );
        int startChar = text.IsEmpty() ? 0 : toupper( text[0] );

        if( key == startChar )
        {
            SetSelection( ii, true );   // Ensure visible
            break;
        }
    }

    event.Skip();
}
