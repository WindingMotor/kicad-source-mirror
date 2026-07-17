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

#ifndef PCB_MODELESS_COMMANDS_H
#define PCB_MODELESS_COMMANDS_H

#include <layer_ids.h>
#include <lset.h>

#include <wx/string.h>

class PCB_EDIT_FRAME;
class TOOL_ACTION;

/**
 * Interpreter for board editor "modeless commands": short typed commands in the
 * PADS/Xpedition tradition, entered through DIALOG_MODELESS_COMMAND.
 *
 * Supported commands (case-insensitive except net/reference names; spaces optional):
 *
 *   l<layer>          Set the active (routing) layer, e.g. "l1", "l3", "lt", "lb".
 *                     While routing, this inserts a via at the current position.
 *   z<layers>         Show only the given layers, e.g. "z1", "zt", "zsst", "z1+sst".
 *   z+<l> / z-<l>     Add/remove layers from the current visible set, e.g. "z+sst".
 *   zz                Show all enabled layers.
 *   w <width>         Set the routing track width (in current units), e.g. "w 0.25".
 *   v <dia> [<drill>] Set the via size (and optionally drill), e.g. "v 0.6 0.3".
 *   n <net>           Highlight a net by name; "n" alone clears highlighting.
 *   s <refdes>        Focus on a footprint by reference, e.g. "s R5".
 *   g<n>              Switch to grid preset n.
 *   un [<n>] / re [<n>]  Undo / redo n times (default 1).
 *   ui / um / umm     Set units to inches / mils / millimeters.
 *   help or ?         Open the modeless commands preferences page.
 *
 * Layer tokens: a number selects a copper layer by stacking position (1 = front,
 * N = back); "t"/"b" are the outer copper layers; "sst"/"ssb" silkscreen, "smt"/"smb"
 * solder mask, "pmt"/"pmb" paste mask, "adt"/"adb" assembly (fab) drawings, "ec" board
 * edges.  For visibility commands, "e" is all copper, "i" inner copper, "o" outer
 * copper, and "a" the active layer.
 */
class PCB_MODELESS_COMMANDS
{
public:
    PCB_MODELESS_COMMANDS( PCB_EDIT_FRAME* aFrame );

    /// Return a one-line description of what aCommand would do, without executing it.
    wxString Preview( const wxString& aCommand ) const;

    /// Execute aCommand.  Returns false if the command was invalid or empty.
    bool Execute( const wxString& aCommand ) const;

private:
    struct COMMAND
    {
        enum class ACTION
        {
            HELP,           ///< Empty or partial input: show usage
            INVALID,        ///< Unparsable input: m_message holds the reason
            OPEN_SETTINGS,  ///< Open the modeless commands preferences page
            ACTIVE_LAYER,   ///< Set the active layer to m_layer
            SHOW_ONLY,      ///< Make exactly m_show visible
            MODIFY_VISIBLE, ///< Add m_show to / remove m_hide from the visible set
            RUN_ACTION,     ///< Run m_toolAction m_count times (units, undo, redo)
            TRACK_WIDTH,    ///< Set custom track width to m_value
            VIA_SIZE,       ///< Set custom via size to m_value (drill m_value2 if > 0)
            HIGHLIGHT_NET,  ///< Highlight the net named m_text
            CLEAR_HIGHLIGHT,///< Clear net highlighting
            FOCUS_REF,      ///< Focus on the footprint with reference m_text
            GRID_PRESET     ///< Switch to grid preset m_count (1-based)
        };

        ACTION             m_action = ACTION::HELP;
        wxString           m_message;
        PCB_LAYER_ID       m_layer = UNDEFINED_LAYER;
        LSET               m_show;
        LSET               m_hide;
        const TOOL_ACTION* m_toolAction = nullptr;
        int                m_count = 1;
        int                m_value = 0;
        int                m_value2 = 0;
        wxString           m_text;
    };

    COMMAND parse( const wxString& aCommand ) const;

    COMMAND parseLayerCommand( const wxString& aArgs ) const;
    COMMAND parseVisibilityCommand( const wxString& aArgs ) const;

    /**
     * Resolve a single layer token ("2", "t", "sst", ...) or group token ("e", "i", "o",
     * "a") to a layer set.  Single-layer tokens also set aSingleLayer.
     *
     * @return false if the token is not recognized.
     */
    bool resolveToken( const wxString& aToken, LSET& aSet, PCB_LAYER_ID& aSingleLayer ) const;

    wxString layerSetNames( const LSET& aSet ) const;

    void applyVisibleLayers( const LSET& aVisible ) const;
    void highlightNet( int aNetCode ) const;

    PCB_EDIT_FRAME* m_frame;
};

#endif // PCB_MODELESS_COMMANDS_H
