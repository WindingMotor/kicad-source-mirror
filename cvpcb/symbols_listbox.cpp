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

/**
 * @file symbols_listbox.cpp
 *
 * Structured symbol/footprint assignment browser used by CvPcb.
 */

#include <algorithm>
#include <map>
#include <memory>

#include <eda_pattern_match.h>
#include <string_utils.h>
#include <tool/tool_manager.h>
#include <widgets/wx_dataviewctrl.h>

#include <cvpcb_id.h>
#include <cvpcb_mainframe.h>
#include <listboxes.h>

#include <wx/choice.h>
#include <wx/dataview.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>


namespace
{
enum SYMBOL_COLUMN
{
    COL_REFERENCE,
    COL_VALUE,
    COL_LIBRARY,
    COL_NAME,
    COL_SHEET,
    COL_COUNT
};


enum STATUS_FILTER
{
    SHOW_ALL,
    SHOW_UNASSIGNED,
    SHOW_ASSIGNED,
    SHOW_MISSING
};


enum GROUP_BY
{
    GROUP_NONE,
    GROUP_SHEET,
    GROUP_REFERENCE,
    GROUP_VALUE,
    GROUP_FOOTPRINT,
    GROUP_STATUS
};


enum SORT_BY
{
    SORT_REFERENCE,
    SORT_VALUE,
    SORT_FOOTPRINT,
    SORT_SHEET,
    SORT_STATUS
};


struct SYMBOL_VIEW_NODE
{
    SYMBOL_VIEW_NODE*                              Parent = nullptr;
    bool                                           IsGroup = false;
    unsigned int                                   ComponentIndex = 0;
    wxString                                       GroupLabel;
    std::vector<std::unique_ptr<SYMBOL_VIEW_NODE>> Children;
};
}


class SYMBOLS_LISTBOX_MODEL : public wxDataViewModel
{
public:
    SYMBOLS_LISTBOX_MODEL( const std::vector<COMPONENT*>& aComponents,
                           const std::set<unsigned int>& aWarnings ) :
            m_components( aComponents ),
            m_warnings( aWarnings )
    {
    }

    void Rebuild( const wxString& aSearch, int aStatusFilter, int aGroupBy, int aSortBy )
    {
        m_componentNodes.clear();
        m_roots.clear();

        std::map<wxString, SYMBOL_VIEW_NODE*> groups;
        EDA_COMBINED_MATCHER matcher( aSearch.Lower(), CTX_SEARCH );

        for( unsigned int ii = 0; ii < m_components.size(); ++ii )
        {
            COMPONENT* component = m_components[ii];

            if( !component )
                continue;

            bool assigned = !component->GetFPID().empty();
            bool missing = m_warnings.contains( ii );

            if( aStatusFilter == SHOW_UNASSIGNED && assigned )
                continue;

            if( aStatusFilter == SHOW_ASSIGNED && !assigned )
                continue;

            if( aStatusFilter == SHOW_MISSING && !missing )
                continue;

            if( !aSearch.IsEmpty() )
            {
                wxString searchable = component->GetReference() + wxS( " " )
                                      + component->GetValue() + wxS( " " )
                                      + component->GetFPID().Format().wx_str() + wxS( " " )
                                      + component->GetHumanReadablePath() + wxS( " " )
                                      + component->GetLibrary() + wxS( " " )
                                      + component->GetName();

                for( const wxString& className : component->GetComponentClassNames() )
                    searchable += wxS( " " ) + className;

                if( !matcher.Find( searchable.Lower() ) )
                    continue;
            }

            std::unique_ptr<SYMBOL_VIEW_NODE> node = std::make_unique<SYMBOL_VIEW_NODE>();
            node->ComponentIndex = ii;
            SYMBOL_VIEW_NODE* nodePtr = node.get();

            if( aGroupBy == GROUP_NONE )
            {
                m_roots.emplace_back( std::move( node ) );
            }
            else
            {
                wxString groupLabel = getGroupLabel( *component, missing, aGroupBy );
                SYMBOL_VIEW_NODE* group = nullptr;

                if( auto it = groups.find( groupLabel ); it != groups.end() )
                {
                    group = it->second;
                }
                else
                {
                    std::unique_ptr<SYMBOL_VIEW_NODE> groupNode =
                            std::make_unique<SYMBOL_VIEW_NODE>();
                    groupNode->IsGroup = true;
                    groupNode->GroupLabel = groupLabel;
                    group = groupNode.get();
                    groups.emplace( groupLabel, group );
                    m_roots.emplace_back( std::move( groupNode ) );
                }

                node->Parent = group;
                group->Children.emplace_back( std::move( node ) );
            }

            m_componentNodes.emplace( ii, nodePtr );
        }

        auto compareNodes =
                [this, aSortBy]( const std::unique_ptr<SYMBOL_VIEW_NODE>& aLeft,
                        const std::unique_ptr<SYMBOL_VIEW_NODE>& aRight )
                {
                    wxString left = aLeft->IsGroup ? aLeft->GroupLabel
                                                   : getSortValue( *aLeft, aSortBy );
                    wxString right = aRight->IsGroup ? aRight->GroupLabel
                                                     : getSortValue( *aRight, aSortBy );
                    int result = StrNumCmp( left, right, true );

                    if( result == 0 && !aLeft->IsGroup && !aRight->IsGroup )
                        result = StrNumCmp( getReference( *aLeft ), getReference( *aRight ), true );

                    return result < 0;
                };

        std::sort( m_roots.begin(), m_roots.end(), compareNodes );

        for( const std::unique_ptr<SYMBOL_VIEW_NODE>& root : m_roots )
            std::sort( root->Children.begin(), root->Children.end(), compareNodes );

        // Notify after replacing the data.  wxGTK queries the model synchronously from this
        // notification; notifying before rebuilding leaves it holding the old item pointers.
        Cleared();
    }

    wxDataViewItem FindComponent( unsigned int aComponentIndex ) const
    {
        if( auto it = m_componentNodes.find( aComponentIndex ); it != m_componentNodes.end() )
            return wxDataViewItem( it->second );

        return wxDataViewItem();
    }

    int GetComponentIndex( const wxDataViewItem& aItem ) const
    {
        const SYMBOL_VIEW_NODE* node = toNode( aItem );

        if( !node || node->IsGroup )
            return wxNOT_FOUND;

        return static_cast<int>( node->ComponentIndex );
    }

    std::vector<wxDataViewItem> GetGroups() const
    {
        std::vector<wxDataViewItem> groups;

        for( const std::unique_ptr<SYMBOL_VIEW_NODE>& node : m_roots )
        {
            if( node->IsGroup )
                groups.emplace_back( node.get() );
        }

        return groups;
    }

    unsigned int GetColumnCount() const override { return COL_COUNT; }
    wxString GetColumnType( unsigned int aCol ) const override { return wxS( "string" ); }

    bool IsContainer( const wxDataViewItem& aItem ) const override
    {
        const SYMBOL_VIEW_NODE* node = toNode( aItem );
        return !aItem.IsOk() || ( node && node->IsGroup );
    }

    bool HasContainerColumns( const wxDataViewItem& aItem ) const override { return true; }

    wxDataViewItem GetParent( const wxDataViewItem& aItem ) const override
    {
        const SYMBOL_VIEW_NODE* node = toNode( aItem );
        return node && node->Parent ? wxDataViewItem( node->Parent ) : wxDataViewItem();
    }

    unsigned int GetChildren( const wxDataViewItem& aItem,
                              wxDataViewItemArray& aChildren ) const override
    {
        if( !aItem.IsOk() )
        {
            for( const std::unique_ptr<SYMBOL_VIEW_NODE>& node : m_roots )
                aChildren.Add( wxDataViewItem( node.get() ) );

            return m_roots.size();
        }

        const SYMBOL_VIEW_NODE* node = toNode( aItem );

        if( !node || !node->IsGroup )
            return 0;

        for( const std::unique_ptr<SYMBOL_VIEW_NODE>& child : node->Children )
            aChildren.Add( wxDataViewItem( child.get() ) );

        return node->Children.size();
    }

    void GetValue( wxVariant& aValue, const wxDataViewItem& aItem,
                   unsigned int aCol ) const override
    {
        const SYMBOL_VIEW_NODE* node = toNode( aItem );

        if( !node )
        {
            aValue = wxEmptyString;
            return;
        }

        if( node->IsGroup )
        {
            if( aCol == COL_REFERENCE )
                aValue = wxString::Format( wxS( "%s (%zu)" ), node->GroupLabel,
                                          node->Children.size() );
            else
                aValue = wxEmptyString;

            return;
        }

        if( node->ComponentIndex >= m_components.size()
                || !m_components[node->ComponentIndex] )
        {
            aValue = wxEmptyString;
            return;
        }

        COMPONENT* component = m_components[node->ComponentIndex];

        switch( aCol )
        {
        case COL_REFERENCE: aValue = component->GetReference(); break;
        case COL_VALUE:     aValue = component->GetValue(); break;
        case COL_LIBRARY:   aValue = component->GetFPID().GetUniStringLibNickname(); break;
        case COL_NAME:      aValue = component->GetFPID().GetUniStringLibItemName(); break;
        case COL_SHEET:     aValue = component->GetHumanReadablePath(); break;
        }
    }

    bool SetValue( const wxVariant& aValue, const wxDataViewItem& aItem,
                   unsigned int aCol ) override
    {
        return false;
    }

    bool GetAttr( const wxDataViewItem& aItem, unsigned int aCol,
                  wxDataViewItemAttr& aAttr ) const override
    {
        const SYMBOL_VIEW_NODE* node = toNode( aItem );

        if( node && node->IsGroup )
        {
            aAttr.SetBold( true );
            return true;
        }

        return false;
    }

    int Compare( const wxDataViewItem& aItem1, const wxDataViewItem& aItem2,
                 unsigned int aCol, bool aAscending ) const override
    {
        wxVariant left;
        wxVariant right;
        GetValue( left, aItem1, aCol );
        GetValue( right, aItem2, aCol );

        wxString leftText = left.GetString();
        wxString rightText = right.GetString();
        int result = StrNumCmp( leftText, rightText, true );

        if( result == 0 )
        {
            const SYMBOL_VIEW_NODE* leftNode = toNode( aItem1 );
            const SYMBOL_VIEW_NODE* rightNode = toNode( aItem2 );

            if( leftNode && rightNode )
            {
                result = static_cast<int>( leftNode->ComponentIndex )
                         - static_cast<int>( rightNode->ComponentIndex );
            }
        }

        return aAscending ? result : -result;
    }

private:
    static SYMBOL_VIEW_NODE* toNode( const wxDataViewItem& aItem )
    {
        return static_cast<SYMBOL_VIEW_NODE*>( aItem.GetID() );
    }

    wxString getReference( const SYMBOL_VIEW_NODE& aNode ) const
    {
        if( aNode.IsGroup )
            return aNode.GroupLabel;

        return m_components[aNode.ComponentIndex]->GetReference();
    }

    wxString getSortValue( const SYMBOL_VIEW_NODE& aNode, int aSortBy ) const
    {
        COMPONENT* component = m_components[aNode.ComponentIndex];

        switch( aSortBy )
        {
        case SORT_VALUE:     return component->GetValue();
        case SORT_FOOTPRINT: return component->GetFPID().Format().wx_str();
        case SORT_SHEET:     return component->GetHumanReadablePath();
        case SORT_STATUS:
            if( m_warnings.contains( aNode.ComponentIndex ) )
                return wxS( "2" );

            return component->GetFPID().empty() ? wxS( "0" ) : wxS( "1" );

        default:             return component->GetReference();
        }
    }

    wxString getGroupLabel( const COMPONENT& aComponent, bool aMissing, int aGroupBy ) const
    {
        switch( aGroupBy )
        {
        case GROUP_SHEET:
            return aComponent.GetHumanReadablePath().IsEmpty() ? _( "Root sheet" )
                                                               : aComponent.GetHumanReadablePath();

        case GROUP_REFERENCE:
        {
            wxString prefix;

            for( wxUniChar ch : aComponent.GetReference() )
            {
                if( !wxIsalpha( ch ) )
                    break;

                prefix += ch;
            }

            return prefix.IsEmpty() ? _( "Other" ) : prefix;
        }

        case GROUP_VALUE:
            return aComponent.GetValue().IsEmpty() ? _( "No value" ) : aComponent.GetValue();

        case GROUP_FOOTPRINT:
            return aComponent.GetFPID().empty() ? _( "Unassigned" )
                                                : aComponent.GetFPID().Format().wx_str();

        case GROUP_STATUS:
            if( aMissing )
                return _( "Missing footprint" );
            else if( aComponent.GetFPID().empty() )
                return _( "Unassigned" );
            else
                return _( "Assigned" );

        default:
            return wxEmptyString;
        }
    }

private:
    const std::vector<COMPONENT*>&                   m_components;
    const std::set<unsigned int>&                    m_warnings;
    std::vector<std::unique_ptr<SYMBOL_VIEW_NODE>> m_roots;
    std::map<unsigned int, SYMBOL_VIEW_NODE*>        m_componentNodes;
};


SYMBOLS_LISTBOX::SYMBOLS_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId ) :
        wxPanel( aParent, aId ),
        m_parent( aParent ),
        m_model( nullptr ),
        m_isClosing( false ),
        m_rebuilding( false )
{
    wxBoxSizer* outerSizer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* filterSizer = new wxBoxSizer( wxHORIZONTAL );

    m_search = new wxSearchCtrl( this, wxID_ANY );
    m_search->ShowCancelButton( true );
    m_search->SetDescriptiveText( _( "Filter symbols" ) );
    filterSizer->Add( m_search, 1, wxEXPAND | wxRIGHT, 4 );

    wxArrayString statusChoices;
    statusChoices.Add( _( "All symbols" ) );
    statusChoices.Add( _( "Unassigned" ) );
    statusChoices.Add( _( "Assigned" ) );
    statusChoices.Add( _( "Missing footprint" ) );
    m_statusFilter = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, statusChoices );
    m_statusFilter->SetSelection( SHOW_ALL );
    m_statusFilter->SetToolTip( _( "Filter symbols by footprint assignment status" ) );
    filterSizer->Add( m_statusFilter, 0, wxEXPAND | wxRIGHT, 4 );

    wxArrayString groupChoices;
    groupChoices.Add( _( "No grouping" ) );
    groupChoices.Add( _( "Group by sheet" ) );
    groupChoices.Add( _( "Group by reference" ) );
    groupChoices.Add( _( "Group by value" ) );
    groupChoices.Add( _( "Group by footprint" ) );
    groupChoices.Add( _( "Group by status" ) );
    m_groupBy = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, groupChoices );
    m_groupBy->SetSelection( GROUP_NONE );
    m_groupBy->SetToolTip( _( "Organize symbols into collapsible groups" ) );
    filterSizer->Add( m_groupBy, 0, wxEXPAND );

    wxArrayString sortChoices;
    sortChoices.Add( _( "Sort by reference" ) );
    sortChoices.Add( _( "Sort by value" ) );
    sortChoices.Add( _( "Sort by footprint" ) );
    sortChoices.Add( _( "Sort by sheet" ) );
    sortChoices.Add( _( "Sort by status" ) );
    m_sortBy = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, sortChoices );
    m_sortBy->SetSelection( SORT_REFERENCE );
    m_sortBy->SetToolTip( _( "Choose how symbols are ordered" ) );
    filterSizer->Add( m_sortBy, 0, wxEXPAND | wxLEFT, 4 );

    outerSizer->Add( filterSizer, 0, wxEXPAND | wxALL, 8 );

    m_view = new WX_DATAVIEWCTRL( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                  wxDV_MULTIPLE | wxDV_ROW_LINES | wxDV_VERT_RULES );
    m_view->AppendTextColumn( _( "Reference" ), COL_REFERENCE, wxDATAVIEW_CELL_INERT,
                              FromDIP( 140 ), wxALIGN_LEFT,
                              wxDATAVIEW_COL_RESIZABLE | wxDATAVIEW_COL_SORTABLE );
    m_view->AppendTextColumn( _( "Value" ), COL_VALUE, wxDATAVIEW_CELL_INERT,
                              FromDIP( 150 ), wxALIGN_LEFT,
                              wxDATAVIEW_COL_RESIZABLE | wxDATAVIEW_COL_REORDERABLE
                                      | wxDATAVIEW_COL_SORTABLE );
    m_view->AppendTextColumn( _( "Library" ), COL_LIBRARY, wxDATAVIEW_CELL_INERT,
                              FromDIP( 200 ), wxALIGN_LEFT,
                              wxDATAVIEW_COL_RESIZABLE | wxDATAVIEW_COL_REORDERABLE
                                      | wxDATAVIEW_COL_SORTABLE );
    m_view->AppendTextColumn( _( "Name" ), COL_NAME, wxDATAVIEW_CELL_INERT,
                              FromDIP( 360 ), wxALIGN_LEFT,
                              wxDATAVIEW_COL_RESIZABLE | wxDATAVIEW_COL_REORDERABLE
                                      | wxDATAVIEW_COL_SORTABLE );
    m_view->AppendTextColumn( _( "Sheet" ), COL_SHEET, wxDATAVIEW_CELL_INERT,
                              FromDIP( 80 ), wxALIGN_LEFT,
                              wxDATAVIEW_COL_RESIZABLE | wxDATAVIEW_COL_REORDERABLE
                                      | wxDATAVIEW_COL_SORTABLE );
    outerSizer->Add( m_view, 1, wxEXPAND );

    m_summary = new wxStaticText( this, wxID_ANY, wxEmptyString );
    outerSizer->Add( m_summary, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 4 );

    SetSizer( outerSizer );

    m_model = new SYMBOLS_LISTBOX_MODEL( m_components, m_symbolWarnings );
    m_view->AssociateModel( m_model );
    m_model->DecRef();

    m_search->Bind( wxEVT_TEXT, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_search->Bind( wxEVT_SEARCH_CANCEL, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_statusFilter->Bind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_groupBy->Bind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_sortBy->Bind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_view->Bind( wxEVT_DATAVIEW_SELECTION_CHANGED, &SYMBOLS_LISTBOX::onSelectionChanged, this );
    m_view->Bind( wxEVT_DATAVIEW_ITEM_ACTIVATED, &SYMBOLS_LISTBOX::onItemActivated, this );

    rebuild();
}


SYMBOLS_LISTBOX::~SYMBOLS_LISTBOX()
{
    m_search->Unbind( wxEVT_TEXT, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_search->Unbind( wxEVT_SEARCH_CANCEL, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_statusFilter->Unbind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_groupBy->Unbind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_sortBy->Unbind( wxEVT_CHOICE, &SYMBOLS_LISTBOX::onFilterChanged, this );
    m_view->Unbind( wxEVT_DATAVIEW_SELECTION_CHANGED, &SYMBOLS_LISTBOX::onSelectionChanged, this );
    m_view->Unbind( wxEVT_DATAVIEW_ITEM_ACTIVATED, &SYMBOLS_LISTBOX::onItemActivated, this );
}


void SYMBOLS_LISTBOX::Clear()
{
    m_components.clear();
    m_symbolWarnings.clear();
    rebuild();
}


int SYMBOLS_LISTBOX::GetCount()
{
    return static_cast<int>( m_components.size() );
}


std::vector<unsigned int> SYMBOLS_LISTBOX::GetSelectedComponents() const
{
    wxDataViewItemArray selections;
    std::vector<unsigned int> result;
    m_view->GetSelections( selections );

    for( const wxDataViewItem& item : selections )
    {
        int index = m_model->GetComponentIndex( item );

        if( index != wxNOT_FOUND )
            result.emplace_back( static_cast<unsigned int>( index ) );
    }

    std::sort( result.begin(), result.end() );
    return result;
}


int SYMBOLS_LISTBOX::GetSelection() const
{
    std::vector<unsigned int> selected = GetSelectedComponents();
    return selected.empty() ? wxNOT_FOUND : static_cast<int>( selected.front() );
}


void SYMBOLS_LISTBOX::SetComponents( const std::vector<COMPONENT*>& aComponents )
{
    m_components = aComponents;
    rebuild();
}


void SYMBOLS_LISTBOX::SetSelection( int aComponentIndex, bool aState )
{
    wxDataViewItem item = m_model->FindComponent( aComponentIndex );

    if( !item.IsOk() )
        return;

    if( aState )
    {
        wxDataViewItem parent = m_model->GetParent( item );

        if( parent.IsOk() )
            m_view->Expand( parent );

        m_view->Select( item );
        m_view->EnsureVisible( item );
    }
    else
    {
        m_view->Unselect( item );
    }
}


void SYMBOLS_LISTBOX::DeselectAll()
{
    m_view->UnselectAll();
}


void SYMBOLS_LISTBOX::RefreshComponent( unsigned int aComponentIndex )
{
    // Assignment changes can affect filtering, search results, and some group keys.  Rebuild
    // only in those cases so the common ungrouped view keeps its selection and scroll position.
    if( !m_search->GetValue().IsEmpty() || m_statusFilter->GetSelection() != SHOW_ALL
            || m_groupBy->GetSelection() == GROUP_FOOTPRINT
            || m_groupBy->GetSelection() == GROUP_STATUS )
    {
        rebuild();
        return;
    }

    wxDataViewItem item = m_model->FindComponent( aComponentIndex );

    if( item.IsOk() )
        m_model->ItemChanged( item );

    updateSummary();
}


void SYMBOLS_LISTBOX::RefreshAssignments()
{
    rebuild();
}


void SYMBOLS_LISTBOX::AppendWarning( int aIndex )
{
    if( aIndex >= 0 )
        m_symbolWarnings.insert( static_cast<unsigned int>( aIndex ) );
}


void SYMBOLS_LISTBOX::RemoveWarning( int aIndex )
{
    if( aIndex >= 0 )
        m_symbolWarnings.erase( static_cast<unsigned int>( aIndex ) );
}


bool SYMBOLS_LISTBOX::HasFocus() const
{
    wxWindow* focus = wxWindow::FindFocus();

    while( focus )
    {
        if( focus == this )
            return true;

        focus = focus->GetParent();
    }

    return false;
}


void SYMBOLS_LISTBOX::SetFocus()
{
    m_view->SetFocus();
}


int SYMBOLS_LISTBOX::GetFilterControlHeight() const
{
    return std::max( { m_search->GetBestSize().y, m_statusFilter->GetBestSize().y,
                       m_groupBy->GetBestSize().y, m_sortBy->GetBestSize().y } );
}


void SYMBOLS_LISTBOX::SetFilterControlHeight( int aHeight )
{
    m_search->SetMinSize( wxSize( -1, aHeight ) );
    m_statusFilter->SetMinSize( wxSize( -1, aHeight ) );
    m_groupBy->SetMinSize( wxSize( -1, aHeight ) );
    m_sortBy->SetMinSize( wxSize( -1, aHeight ) );
}


void SYMBOLS_LISTBOX::rebuild()
{
    std::vector<unsigned int> selected = GetSelectedComponents();
    m_rebuilding = true;

    m_model->Rebuild( m_search->GetValue(), m_statusFilter->GetSelection(),
                      m_groupBy->GetSelection(), m_sortBy->GetSelection() );

    for( const wxDataViewItem& group : m_model->GetGroups() )
        m_view->Expand( group );

    for( unsigned int index : selected )
        SetSelection( index );

    m_rebuilding = false;
    updateSummary();
}


void SYMBOLS_LISTBOX::updateSummary()
{
    int assigned = 0;
    int missing = 0;

    for( unsigned int ii = 0; ii < m_components.size(); ++ii )
    {
        if( m_components[ii] && !m_components[ii]->GetFPID().empty() )
            ++assigned;

        if( m_symbolWarnings.contains( ii ) )
            ++missing;
    }

    wxString summary = wxString::Format( _( "%d of %zu symbols assigned" ), assigned,
                                         m_components.size() );

    if( missing )
        summary += wxString::Format( _( "; %d missing footprints" ), missing );

    int selected = static_cast<int>( GetSelectedComponents().size() );

    if( selected )
        summary += wxString::Format( _( "; %d selected" ), selected );

    m_summary->SetLabel( summary );
}


void SYMBOLS_LISTBOX::onFilterChanged( wxCommandEvent& aEvent )
{
    if( aEvent.GetEventObject() == m_sortBy )
    {
        if( wxDataViewColumn* sortingColumn = m_view->GetSortingColumn() )
            sortingColumn->UnsetAsSortKey();
    }

    int previousSelection = GetSelection();
    rebuild();

    if( GetSelection() != previousSelection )
    {
        wxListEvent dummy;
        m_parent->OnSelectComponent( dummy );
    }

    aEvent.Skip();
}


void SYMBOLS_LISTBOX::onSelectionChanged( wxDataViewEvent& aEvent )
{
    if( m_isClosing || m_rebuilding )
        return;

    updateSummary();
    wxListEvent dummy;
    m_parent->OnSelectComponent( dummy );
}


void SYMBOLS_LISTBOX::onItemActivated( wxDataViewEvent& aEvent )
{
    if( !m_model->IsContainer( aEvent.GetItem() ) )
        return;

    if( m_view->IsExpanded( aEvent.GetItem() ) )
        m_view->Collapse( aEvent.GetItem() );
    else
        m_view->Expand( aEvent.GetItem() );
}
