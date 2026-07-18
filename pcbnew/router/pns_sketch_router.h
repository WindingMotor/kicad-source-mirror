/*
 * This program source file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#ifndef __PNS_SKETCH_ROUTER_H
#define __PNS_SKETCH_ROUTER_H

#include <geometry/shape_line_chain.h>

#include "pns_line.h"

namespace PNS
{

class NODE;
class ROUTER;

/**
 * A deliberately small, single-layer bus router.
 *
 * The user-supplied guide is a shared intent corridor.  Connections are ordered using both pad
 * banks, assigned parallel lanes, and processed center-out so the recognizable trunk is planned
 * as a group.  Detailed WALKAROUND passes remain iterative; every completed lane is inserted into
 * a temporary PNS world so subsequent lanes obey the growing bundle and its clearances.
 */
class SKETCH_ROUTER
{
public:
    struct CONNECTION
    {
        VECTOR2I   source;
        VECTOR2I   target;
        NET_HANDLE net = nullptr;
        int        width = 0;
        int        clearance = 0;
    };

    struct RESULT
    {
        std::vector<LINE> lines;
        size_t            failed = 0;
    };

    explicit SKETCH_ROUTER( ROUTER* aRouter );

    RESULT Route( NODE* aWorld, const SHAPE_LINE_CHAIN& aGuide,
                  std::vector<CONNECTION> aConnections, int aLayer );

private:
    SHAPE_LINE_CHAIN makeLane( const SHAPE_LINE_CHAIN& aGuide, int aOffset ) const;
    SHAPE_LINE_CHAIN legalize45( const SHAPE_LINE_CHAIN& aPath,
                                 bool aPreferDiagonal ) const;

private:
    ROUTER* m_router;
};

} // namespace PNS

#endif // __PNS_SKETCH_ROUTER_H
