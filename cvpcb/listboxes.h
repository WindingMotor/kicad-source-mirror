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

#ifndef LISTBOXES_H
#define LISTBOXES_H

#include <wx/listctrl.h>
#include <footprint_filter.h>
#include <memory>
#include <set>
#include <vector>
#include <wx/panel.h>

/*  Forward declarations of all top-level window classes. */
class CVPCB_MAINFRAME;
class COMPONENT;
class FOOTPRINT_LIST;
class SYMBOLS_LISTBOX_MODEL;
class WX_DATAVIEWCTRL;
class wxChoice;
class wxDataViewEvent;
class wxSearchCtrl;
class wxStaticText;

#define LISTBOX_STYLE     ( wxBORDER_NONE | wxLC_NO_HEADER | wxLC_REPORT | wxLC_VIRTUAL | \
                            wxVSCROLL | wxHSCROLL )

/**
 * Base class to display symbol and footprint lists.
 */
class ITEMS_LISTBOX_BASE : public wxListView
{
public:
    ITEMS_LISTBOX_BASE( CVPCB_MAINFRAME* aParent, wxWindowID aId,
                        const wxPoint& aLocation = wxDefaultPosition,
                        const wxSize& aSize = wxDefaultSize, long aStyle = 0,
                        wxWindow* aWindowParent = nullptr );

    virtual ~ITEMS_LISTBOX_BASE() = default;

    /**
     * @return the index of the selected item in lists allowing only one item selected
     * and the index of the first selected item in lists allowing many selection
     */
    int GetSelection();

    /**
     * Remove all selection in lists which can have more than one item selected.
     */
    void DeselectAll();

    virtual CVPCB_MAINFRAME* GetParent() const;

    /**
     * Update the width of the column based on its contents.
     *
     * @param aLine is the line to calculate the width from. If positive, the
     * width will only be increased if needed. If negative, we start from
     * scratch and all lines are considered, i.e., the column may be shrunk.
     */
    void UpdateWidth( int aLine = -1 );

    void Shutdown() { m_isClosing = true; }

private:
    /**
     * Calculate the width of the given line, and increase the column width
     * if needed. This is effectively the wxListCtrl code for autosizing.
     * NB. it relies on the caller checking the given line number is valid.
     */
    void UpdateLineWidth( unsigned aLine, wxClientDC& dc );

protected:
    bool m_isClosing;

private:
    CVPCB_MAINFRAME* m_parent;
    int              m_columnWidth;
};


class FOOTPRINTS_LISTBOX : public ITEMS_LISTBOX_BASE
{
public:
    /**
     * Filter setting constants. The filter type is a bitwise OR of these flags,
     * and only footprints matching all selected filter types are shown.
     */
    enum FP_FILTER_T: int
    {
        UNFILTERED_FP_LIST                = 0,
        FILTERING_BY_COMPONENT_FP_FILTERS = 0x0001,
        FILTERING_BY_PIN_COUNT            = 0x0002,
        FILTERING_BY_LIBRARY              = 0x0004
    };

    FOOTPRINTS_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId,
                        wxWindow* aWindowParent = nullptr );
    virtual ~FOOTPRINTS_LISTBOX() = default;

    int      GetCount();
    void     SetSelection( int aIndex, bool aState = true );
    void     SetSelectedFootprint( const LIB_ID& aFPID );

    /**
     * Populate the wxListCtrl with the footprints from \a aList that meet the filter
     * criteria defined by \a aFilterType.
     *
     * @param aList is a #FOOTPRINT_LIST item containing the footprints.
     * @param aLibName is wxString containing the name of the selected library.  Can be
     *                 wxEmptyString.
     * @param aComponent is the #COMPONENT used by the filtering criteria.  Can be NULL.
     * @param aFootPrintFilterPattern is the filter used to filter list by names.
     * @param aFilterType defines the criteria to filter \a aList.
     */
    void     SetFootprints( FOOTPRINT_LIST& aList, const wxString& aLibName, COMPONENT* aComponent,
                            const wxString& aFootPrintFilterPattern, int aFilterType );

    wxString GetSelectedFootprint();

    /**
     * This overloaded function MUST be provided for the wxLC_VIRTUAL mode
     * because real data is not handled by ITEMS_LISTBOX_BASE.
     */
    wxString OnGetItemText( long item, long column ) const override;

    // Events functions:
    void     OnLeftClick( wxListEvent& event );
    void     OnLeftDClick( wxListEvent& event );
    void     OnChar( wxKeyEvent& event );

    DECLARE_EVENT_TABLE();

private:
    wxArrayString  m_footprintList;
    wxArrayString  m_footprintIds;
};


class LIBRARY_LISTBOX : public ITEMS_LISTBOX_BASE
{
public:
    enum FILTER_MODE
    {
        SHOW_ALL_LIBRARIES,
        SHOW_PINNED_LIBRARIES
    };

    LIBRARY_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId,
                     wxWindow* aWindowParent = nullptr );
    virtual ~LIBRARY_LISTBOX() = default;

    int      GetCount();
    void     SetSelection( int index, bool State = true );
    void     AppendLine( const wxString& text );
    void     Finish();
    void     ClearList();
    void     SetFilter( const wxString& aFilter, FILTER_MODE aMode );
    int      GetTotalCount() const { return static_cast<int>( m_allLibraries.size() ); }

    wxString GetSelectedLibrary();
    void     SetSelectedLibrary( const wxString& aLibrary );
    wxString OnGetItemText( long item, long column ) const override;

    void     OnSelectLibrary( wxListEvent& event );

    /**
     * Called on a key press.
     *
     * Call default handler for some special keys, and for "ASCII" keys, select the first
     * footprint that the name starts by the letter.
     *
     * This is the default behavior of a listbox, but because we use virtual lists, the
     * listbox does not know anything to what is displayed, we must handle this behavior
     * here.  Furthermore the footprint name is not at the beginning of displayed lines
     * (the first word is the line number).
     */
    void     OnChar( wxKeyEvent& event );

    DECLARE_EVENT_TABLE();

private:
    void rebuildFilter();

    wxArrayString  m_allLibraries;
    wxArrayString  m_libraryList;
    wxString       m_filter;
    FILTER_MODE    m_filterMode = SHOW_ALL_LIBRARIES;
    bool           m_rebuildingFilter = false;
};


class SYMBOLS_LISTBOX : public wxPanel
{
public:
    SYMBOLS_LISTBOX( CVPCB_MAINFRAME* aParent, wxWindowID aId );
    ~SYMBOLS_LISTBOX() override;

    void     Clear();
    int      GetCount();
    int      GetSelection() const;
    std::vector<unsigned int> GetSelectedComponents() const;

    void     SetComponents( const std::vector<COMPONENT*>& aComponents );
    void     SetSelection( int aComponentIndex, bool aState = true );
    void     DeselectAll();
    void     RefreshComponent( unsigned int aComponentIndex );
    void     RefreshAssignments();
    void     AppendWarning( int aIndex );
    void     RemoveWarning( int aIndex );

    bool     HasFocus() const override;
    void     SetFocus() override;
    void     Shutdown() { m_isClosing = true; }

    int      GetFilterControlHeight() const;
    void     SetFilterControlHeight( int aHeight );

    WX_DATAVIEWCTRL* GetView() const { return m_view; }

private:
    void rebuild();
    void updateSummary();
    void onFilterChanged( wxCommandEvent& aEvent );
    void onSelectionChanged( wxDataViewEvent& aEvent );
    void onItemActivated( wxDataViewEvent& aEvent );

    CVPCB_MAINFRAME*             m_parent;
    wxSearchCtrl*                m_search;
    wxChoice*                    m_statusFilter;
    wxChoice*                    m_groupBy;
    wxChoice*                    m_sortBy;
    wxStaticText*                m_summary;
    WX_DATAVIEWCTRL*             m_view;
    SYMBOLS_LISTBOX_MODEL*       m_model;
    std::vector<COMPONENT*>      m_components;
    std::set<unsigned int>       m_symbolWarnings;
    bool                         m_isClosing;
    bool                         m_rebuilding;
};


#endif  //#ifndef LISTBOXES_H
