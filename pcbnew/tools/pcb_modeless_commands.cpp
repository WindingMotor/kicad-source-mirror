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

#include <tools/pcb_modeless_commands.h>

#include <map>

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <eda_units.h>
#include <footprint.h>
#include <gal/painter.h>
#include <math/util.h>
#include <netinfo.h>
#include <pcb_draw_panel_gal.h>
#include <pcb_edit_frame.h>
#include <pcbnew_settings.h>
#include <project/board_project_settings.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <view/view.h>
#include <widgets/appearance_controls.h>


PCB_MODELESS_COMMANDS::PCB_MODELESS_COMMANDS( PCB_EDIT_FRAME* aFrame ) :
        m_frame( aFrame )
{
}


wxString PCB_MODELESS_COMMANDS::Preview( const wxString& aCommand ) const
{
    COMMAND command = parse( aCommand );
    BOARD*  board = m_frame->GetBoard();

    switch( command.m_action )
    {
    case COMMAND::ACTION::HELP:
    case COMMAND::ACTION::INVALID:
        return command.m_message;

    case COMMAND::ACTION::OPEN_SETTINGS:
        return _( "Open the modeless commands reference and settings" );

    case COMMAND::ACTION::ACTIVE_LAYER:
        return wxString::Format( _( "Set active layer: %s (adds a via while routing)" ),
                                 board->GetLayerName( command.m_layer ) );

    case COMMAND::ACTION::SHOW_ONLY:
        return wxString::Format( _( "Show only: %s" ), layerSetNames( command.m_show ) );

    case COMMAND::ACTION::MODIFY_VISIBLE:
    {
        wxString msg;

        if( command.m_show.any() )
            msg += wxString::Format( _( "Show: %s" ), layerSetNames( command.m_show ) );

        if( command.m_hide.any() )
        {
            if( !msg.IsEmpty() )
                msg += wxS( "; " );

            msg += wxString::Format( _( "Hide: %s" ), layerSetNames( command.m_hide ) );
        }

        return msg;
    }

    case COMMAND::ACTION::RUN_ACTION:
        return command.m_message;

    case COMMAND::ACTION::TRACK_WIDTH:
        return wxString::Format( _( "Set track width: %s" ),
                                 m_frame->MessageTextFromValue( command.m_value ) );

    case COMMAND::ACTION::VIA_SIZE:
        if( command.m_value2 > 0 )
        {
            return wxString::Format( _( "Set via size: %s, drill: %s" ),
                                     m_frame->MessageTextFromValue( command.m_value ),
                                     m_frame->MessageTextFromValue( command.m_value2 ) );
        }

        return wxString::Format( _( "Set via size: %s" ),
                                 m_frame->MessageTextFromValue( command.m_value ) );

    case COMMAND::ACTION::HIGHLIGHT_NET:
        return wxString::Format( _( "Highlight net: %s" ), command.m_text );

    case COMMAND::ACTION::CLEAR_HIGHLIGHT:
        return _( "Clear net highlighting" );

    case COMMAND::ACTION::FOCUS_REF:
        return wxString::Format( _( "Focus on footprint: %s" ), command.m_text );

    case COMMAND::ACTION::GRID_PRESET:
        return wxString::Format( _( "Switch to grid preset %d" ), command.m_count );
    }

    return wxEmptyString;
}


bool PCB_MODELESS_COMMANDS::Execute( const wxString& aCommand ) const
{
    COMMAND       command = parse( aCommand );
    BOARD*        board = m_frame->GetBoard();
    TOOL_MANAGER* toolMgr = m_frame->GetToolManager();

    switch( command.m_action )
    {
    case COMMAND::ACTION::HELP:
    case COMMAND::ACTION::INVALID:
        return false;

    case COMMAND::ACTION::OPEN_SETTINGS:
        m_frame->ShowPreferences( _( "Modeless Commands" ), _( "PCB Editor" ) );
        return true;

    case COMMAND::ACTION::ACTIVE_LAYER:
        // Go through the normal layer-switch action so the router tool sees the change:
        // switching layers mid-route drops a via at the current routing position.
        if( TOOL_ACTION* layerAction = PCB_ACTIONS::LayerIDToAction( command.m_layer ) )
            toolMgr->RunAction( *layerAction );
        else
            m_frame->SetActiveLayer( command.m_layer );

        if( !board->GetVisibleLayers().Contains( command.m_layer ) )
            m_frame->GetAppearancePanel()->SetLayerVisible( command.m_layer, true );

        return true;

    case COMMAND::ACTION::SHOW_ONLY:
        applyVisibleLayers( command.m_show );
        return true;

    case COMMAND::ACTION::MODIFY_VISIBLE:
    {
        LSET visible = board->GetVisibleLayers();
        visible |= command.m_show;
        visible &= ~command.m_hide;
        applyVisibleLayers( visible );
        return true;
    }

    case COMMAND::ACTION::RUN_ACTION:
        for( int ii = 0; ii < command.m_count; ++ii )
            toolMgr->RunAction( *command.m_toolAction );

        return true;

    case COMMAND::ACTION::TRACK_WIDTH:
    {
        BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();
        bds.SetCustomTrackWidth( command.m_value );
        bds.m_TempOverrideTrackWidth = true;
        bds.UseCustomTrackViaSize( true );
        toolMgr->RunAction( PCB_ACTIONS::trackViaSizeChanged );
        return true;
    }

    case COMMAND::ACTION::VIA_SIZE:
    {
        BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();
        bds.SetCustomViaSize( command.m_value );

        if( command.m_value2 > 0 )
            bds.SetCustomViaDrill( command.m_value2 );

        bds.UseCustomTrackViaSize( true );
        toolMgr->RunAction( PCB_ACTIONS::trackViaSizeChanged );
        return true;
    }

    case COMMAND::ACTION::HIGHLIGHT_NET:
        if( NETINFO_ITEM* net = board->FindNet( command.m_text ) )
        {
            highlightNet( net->GetNetCode() );
            return true;
        }

        return false;

    case COMMAND::ACTION::CLEAR_HIGHLIGHT:
        highlightNet( -1 );
        return true;

    case COMMAND::ACTION::FOCUS_REF:
        for( FOOTPRINT* footprint : board->Footprints() )
        {
            if( footprint->GetReference().CmpNoCase( command.m_text ) == 0 )
            {
                m_frame->FocusOnItem( footprint );
                return true;
            }
        }

        return false;

    case COMMAND::ACTION::GRID_PRESET:
        toolMgr->RunAction( ACTIONS::gridPreset, command.m_count - 1 );
        return true;
    }

    return false;
}


void PCB_MODELESS_COMMANDS::applyVisibleLayers( const LSET& aVisible ) const
{
    BOARD* board = m_frame->GetBoard();
    LSET   visible = aVisible & board->GetEnabledLayers();

    // ApplyLayerPreset() selects the first layer of the set when no explicit active layer
    // is given, so keep the user's active layer whenever it remains visible.
    PCB_LAYER_ID active = m_frame->GetActiveLayer();

    if( !visible.Contains( active ) )
    {
        LSEQ copper = visible.CuStack();

        if( !copper.empty() )
            active = copper.front();
        else if( visible.any() )
            active = visible.Seq().front();
    }

    LAYER_PRESET preset( wxEmptyString, visible, board->GetVisibleElements(), active,
                         m_frame->GetDisplayOptions().m_FlipBoardView );

    m_frame->GetAppearancePanel()->ApplyLayerPreset( preset );
}


void PCB_MODELESS_COMMANDS::highlightNet( int aNetCode ) const
{
    BOARD*       board = m_frame->GetBoard();
    KIGFX::VIEW* view = m_frame->GetCanvas()->GetView();

    KIGFX::RENDER_SETTINGS* settings = view->GetPainter()->GetSettings();

    board->ResetNetHighLight();

    if( aNetCode >= 0 )
    {
        board->SetHighLightNet( aNetCode );
        board->HighLightON();
        settings->SetHighlight( true, aNetCode );
    }
    else
    {
        settings->SetHighlight( false );
    }

    view->UpdateAllLayersColor();
}


PCB_MODELESS_COMMANDS::COMMAND PCB_MODELESS_COMMANDS::parse( const wxString& aCommand ) const
{
    COMMAND  result;
    wxString original = aCommand;

    original.Trim( false ).Trim( true );

    wxString lowered = original.Lower();

    if( lowered.IsEmpty() )
    {
        result.m_message = _( "l/z: layers;  w/v: track/via size;  n: net;  s: refdes;  "
                              "g: grid;  un/re: undo/redo;  ui/um/umm: units;  help: reference" );
        return result;
    }

    if( lowered == wxS( "help" ) || lowered == wxS( "?" ) )
    {
        result.m_action = COMMAND::ACTION::OPEN_SETTINGS;
        return result;
    }

    static const std::map<wxString, std::pair<const TOOL_ACTION*, wxString>> unitCommands = {
        { wxS( "ui" ),  { &ACTIONS::inchesUnits,      _( "Set units: inches" ) } },
        { wxS( "um" ),  { &ACTIONS::milsUnits,        _( "Set units: mils" ) } },
        { wxS( "umm" ), { &ACTIONS::millimetersUnits, _( "Set units: millimeters" ) } },
    };

    if( auto it = unitCommands.find( lowered ); it != unitCommands.end() )
    {
        result.m_action = COMMAND::ACTION::RUN_ACTION;
        result.m_toolAction = it->second.first;
        result.m_message = it->second.second;
        return result;
    }

    if( lowered.StartsWith( wxS( "un" ) ) || lowered.StartsWith( wxS( "re" ) ) )
    {
        bool     undo = lowered.StartsWith( wxS( "un" ) );
        wxString countText = lowered.Mid( 2 );
        long     count = 1;

        countText.Trim( false );

        if( countText.IsEmpty() || countText.ToLong( &count ) )
        {
            count = std::clamp( count, 1L, 100L );
            result.m_action = COMMAND::ACTION::RUN_ACTION;
            result.m_toolAction = undo ? &ACTIONS::undo : &ACTIONS::redo;
            result.m_count = static_cast<int>( count );
            result.m_message = undo ? wxString::Format( _( "Undo %ld change(s)" ), count )
                                    : wxString::Format( _( "Redo %ld change(s)" ), count );
            return result;
        }
    }

    wxChar   commandChar = lowered[0];
    wxString args = original.Mid( 1 );

    args.Trim( false ).Trim( true );

    switch( commandChar )
    {
    case 'l':
    {
        wxString layerArgs = args.Lower();
        layerArgs.Replace( wxS( " " ), wxEmptyString );
        return parseLayerCommand( layerArgs );
    }

    case 'z':
    {
        wxString visArgs = args.Lower();
        visArgs.Replace( wxS( " " ), wxEmptyString );
        return parseVisibilityCommand( visArgs );
    }

    case 'w':
    {
        if( args.IsEmpty() )
        {
            result.m_message = _( "w <width>: set track width in current units" );
            return result;
        }

        double value = EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale,
                                                                  m_frame->GetUserUnits(), args );

        if( value <= 0 )
        {
            result.m_action = COMMAND::ACTION::INVALID;
            result.m_message = wxString::Format( _( "Invalid track width '%s'" ), args );
            return result;
        }

        result.m_action = COMMAND::ACTION::TRACK_WIDTH;
        result.m_value = KiROUND( value );
        return result;
    }

    case 'v':
    {
        if( args.IsEmpty() )
        {
            result.m_message = _( "v <diameter> [<drill>]: set via size in current units" );
            return result;
        }

        wxString sizeText = args.BeforeFirst( ' ' );
        wxString drillText = args.AfterFirst( ' ' );
        double   size = EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale,
                                                                   m_frame->GetUserUnits(),
                                                                   sizeText );
        double   drill = 0;

        if( !drillText.IsEmpty() )
        {
            drill = EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale,
                                                               m_frame->GetUserUnits(),
                                                               drillText );
        }

        if( size <= 0 || ( !drillText.IsEmpty() && ( drill <= 0 || drill >= size ) ) )
        {
            result.m_action = COMMAND::ACTION::INVALID;
            result.m_message = wxString::Format( _( "Invalid via size '%s'" ), args );
            return result;
        }

        result.m_action = COMMAND::ACTION::VIA_SIZE;
        result.m_value = KiROUND( size );
        result.m_value2 = KiROUND( drill );
        return result;
    }

    case 'n':
    {
        if( args.IsEmpty() )
        {
            result.m_action = COMMAND::ACTION::CLEAR_HIGHLIGHT;
            return result;
        }

        if( !m_frame->GetBoard()->FindNet( args ) )
        {
            result.m_action = COMMAND::ACTION::INVALID;
            result.m_message = wxString::Format( _( "Net '%s' not found" ), args );
            return result;
        }

        result.m_action = COMMAND::ACTION::HIGHLIGHT_NET;
        result.m_text = args;
        return result;
    }

    case 's':
    {
        if( args.IsEmpty() )
        {
            result.m_message = _( "s <refdes>: focus on a footprint by reference" );
            return result;
        }

        for( FOOTPRINT* footprint : m_frame->GetBoard()->Footprints() )
        {
            if( footprint->GetReference().CmpNoCase( args ) == 0 )
            {
                result.m_action = COMMAND::ACTION::FOCUS_REF;
                result.m_text = args;
                return result;
            }
        }

        result.m_action = COMMAND::ACTION::INVALID;
        result.m_message = wxString::Format( _( "Footprint '%s' not found" ), args );
        return result;
    }

    case 'g':
    {
        long preset = 0;

        if( args.IsEmpty() )
        {
            result.m_message = _( "g<n>: switch to grid preset n" );
            return result;
        }

        if( !args.ToLong( &preset ) || preset < 1 )
        {
            result.m_action = COMMAND::ACTION::INVALID;
            result.m_message = wxString::Format( _( "Invalid grid preset '%s'" ), args );
            return result;
        }

        result.m_action = COMMAND::ACTION::GRID_PRESET;
        result.m_count = static_cast<int>( preset );
        return result;
    }

    default:
        break;
    }

    result.m_action = COMMAND::ACTION::INVALID;
    result.m_message = wxString::Format( _( "Unknown command '%s'" ), original );
    return result;
}


PCB_MODELESS_COMMANDS::COMMAND PCB_MODELESS_COMMANDS::parseLayerCommand(
        const wxString& aArgs ) const
{
    COMMAND      result;
    LSET         set;
    PCB_LAYER_ID layer = UNDEFINED_LAYER;

    if( aArgs.IsEmpty() )
    {
        result.m_message = _( "l <layer>: set active layer (l1, l2, ... lt, lb, lsst, ...)" );
        return result;
    }

    if( !resolveToken( aArgs, set, layer ) || layer == UNDEFINED_LAYER )
    {
        result.m_action = COMMAND::ACTION::INVALID;
        result.m_message = wxString::Format( _( "Unknown layer '%s'" ), aArgs );
        return result;
    }

    result.m_action = COMMAND::ACTION::ACTIVE_LAYER;
    result.m_layer = layer;
    return result;
}


PCB_MODELESS_COMMANDS::COMMAND PCB_MODELESS_COMMANDS::parseVisibilityCommand(
        const wxString& aArgs ) const
{
    COMMAND result;

    if( aArgs.IsEmpty() )
    {
        result.m_message = _( "z <layers>: show only (z1, zt, zsst, z1+sst);  "
                              "z +/-<layer>: modify;  zz: show all" );
        return result;
    }

    if( aArgs == wxS( "z" ) || aArgs == wxS( "*" ) )
    {
        result.m_action = COMMAND::ACTION::SHOW_ONLY;
        result.m_show = m_frame->GetBoard()->GetEnabledLayers();
        return result;
    }

    bool modify = ( aArgs[0] == '+' || aArgs[0] == '-' );
    bool add = true;

    // Tokens are separated by '+' (show) and '-' (hide); the sign carries over until
    // the next sign, so "z1+sst" shows both and "z+sst-smt" adds silk and drops mask.
    wxString token;

    auto flushToken =
            [&]() -> bool
            {
                if( token.IsEmpty() )
                    return true;

                LSET         set;
                PCB_LAYER_ID layer = UNDEFINED_LAYER;

                if( !resolveToken( token, set, layer ) )
                {
                    result.m_action = COMMAND::ACTION::INVALID;
                    result.m_message = wxString::Format( _( "Unknown layer '%s'" ), token );
                    return false;
                }

                if( add )
                    result.m_show |= set;
                else
                    result.m_hide |= set;

                token.clear();
                return true;
            };

    for( wxChar ch : aArgs )
    {
        if( ch == '+' || ch == '-' )
        {
            if( !flushToken() )
                return result;

            add = ( ch == '+' );
        }
        else
        {
            token += ch;
        }
    }

    if( !flushToken() )
        return result;

    if( !result.m_show.any() && !result.m_hide.any() )
    {
        result.m_action = COMMAND::ACTION::INVALID;
        result.m_message = wxString::Format( _( "Incomplete command 'z%s'" ), aArgs );
        return result;
    }

    if( modify )
    {
        result.m_action = COMMAND::ACTION::MODIFY_VISIBLE;
    }
    else
    {
        result.m_action = COMMAND::ACTION::SHOW_ONLY;

        // Optionally keep the board outline visible for orientation.
        if( m_frame->GetPcbNewSettings()->m_ModelessCommands.keep_edge_cuts_visible )
            result.m_show.set( Edge_Cuts );

        result.m_show &= ~result.m_hide;
    }

    return result;
}


bool PCB_MODELESS_COMMANDS::resolveToken( const wxString& aToken, LSET& aSet,
                                          PCB_LAYER_ID& aSingleLayer ) const
{
    BOARD* board = m_frame->GetBoard();
    LSET   enabled = board->GetEnabledLayers();

    aSingleLayer = UNDEFINED_LAYER;

    long index = 0;

    if( aToken.ToLong( &index ) )
    {
        LSEQ copper = enabled.CuStack();

        if( index < 1 || index > static_cast<long>( copper.size() ) )
            return false;

        aSingleLayer = copper[index - 1];
        aSet.set( aSingleLayer );
        return true;
    }

    static const std::map<wxString, PCB_LAYER_ID> layerTokens = {
        { wxS( "t" ),   F_Cu      },
        { wxS( "b" ),   B_Cu      },
        { wxS( "sst" ), F_SilkS   },
        { wxS( "ssb" ), B_SilkS   },
        { wxS( "smt" ), F_Mask    },
        { wxS( "smb" ), B_Mask    },
        { wxS( "pmt" ), F_Paste   },
        { wxS( "pmb" ), B_Paste   },
        { wxS( "adt" ), F_Fab     },
        { wxS( "adb" ), B_Fab     },
        { wxS( "ec" ),  Edge_Cuts },
    };

    if( auto it = layerTokens.find( aToken ); it != layerTokens.end() )
    {
        aSingleLayer = it->second;
        aSet.set( aSingleLayer );
        return true;
    }

    if( aToken == wxS( "e" ) )
        aSet |= enabled & LSET::AllCuMask();
    else if( aToken == wxS( "i" ) )
        aSet |= enabled & LSET::InternalCuMask();
    else if( aToken == wxS( "o" ) )
        aSet |= enabled & LSET::ExternalCuMask();
    else if( aToken == wxS( "a" ) || aToken == wxS( "c" ) )
        aSet.set( m_frame->GetActiveLayer() );
    else
        return false;

    return true;
}


wxString PCB_MODELESS_COMMANDS::layerSetNames( const LSET& aSet ) const
{
    BOARD*   board = m_frame->GetBoard();
    wxString names;

    for( PCB_LAYER_ID layer : aSet.UIOrder() )
    {
        if( !names.IsEmpty() )
            names += wxS( ", " );

        names += board->GetLayerName( layer );
    }

    return names;
}
