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

#include "pns_sketch_router.h"

#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <tuple>

#include <geometry/direction45.h>
#include "pns_node.h"
#include "pns_optimizer.h"
#include "pns_router.h"
#include "pns_walkaround.h"

namespace PNS
{

namespace
{

struct ROUTE_QUALITY
{
    int       outsideCorridorBands = 0;
    int       shortSegments = 0;
    int       cornerCost = 0;
    int       cornerCount = 0;
    long long longestSegment = 0;
    long long corridorDeviation = 0;
    long long length = 0;

    bool operator<( const ROUTE_QUALITY& aOther ) const
    {
        return std::make_tuple( outsideCorridorBands, shortSegments, cornerCount,
                                -longestSegment, cornerCost, corridorDeviation, length )
               < std::make_tuple( aOther.outsideCorridorBands, aOther.shortSegments,
                                  aOther.cornerCount, -aOther.longestSegment, aOther.cornerCost,
                                  aOther.corridorDeviation, aOther.length );
    }
};


long long measureCorridorDeviation( const SHAPE_LINE_CHAIN& aPath,
                                    const SHAPE_LINE_CHAIN& aLane, int aSampleSpacing )
{
    long long total = 0;
    long long samples = 0;

    for( int segment = 0; segment < aLane.SegmentCount(); ++segment )
    {
        SEG laneSegment = aLane.CSegment( segment );
        int steps = std::max( 1, static_cast<int>(
                ( laneSegment.Length() + aSampleSpacing - 1 ) / aSampleSpacing ) );

        for( int step = 0; step <= steps; ++step )
        {
            VECTOR2I delta = laneSegment.B - laneSegment.A;
            VECTOR2I sample(
                    laneSegment.A.x + static_cast<int>( static_cast<long long>( delta.x ) * step
                                                        / steps ),
                    laneSegment.A.y + static_cast<int>( static_cast<long long>( delta.y ) * step
                                                        / steps ) );
            long long deviation = aPath.Distance( sample, false );
            total += deviation;
            ++samples;
        }
    }

    return samples ? total / samples : 0;
}


ROUTE_QUALITY measureQuality( const SHAPE_LINE_CHAIN& aPath, const SHAPE_LINE_CHAIN& aLane,
                              int aMinimumLength, int aLanePitch, int aCorridorRadius )
{
    ROUTE_QUALITY quality;
    quality.cornerCost = COST_ESTIMATOR::CornerCost( aPath );
    quality.cornerCount = std::max( aPath.SegmentCount() - 1, 0 );
    quality.corridorDeviation = measureCorridorDeviation( aPath, aLane,
                                                          std::max( aLanePitch, 1 ) );

    // Like PADS, treat the stroke as topology and a suggested area, not as geometry to reproduce.
    // Quality is unconstrained inside this broad corridor.  Only genuine shortcuts outside it are
    // penalized, one lane pitch at a time.
    long long outside = std::max( quality.corridorDeviation - aCorridorRadius, 0LL );
    quality.outsideCorridorBands = static_cast<int>( outside / std::max( aLanePitch, 1 ) );
    quality.length = aPath.Length();

    for( int i = 0; i < aPath.SegmentCount(); ++i )
    {
        long long length = aPath.CSegment( i ).Length();
        quality.longestSegment = std::max( quality.longestSegment, length );

        // Pad exits are allowed to be short.  Short internal pieces make the bundle look jagged
        // and are strongly disfavoured before total route length is considered.
        if( i > 0 && i < aPath.SegmentCount() - 1 && length < aMinimumLength )
            ++quality.shortSegments;
    }

    return quality;
}


std::vector<size_t> centerOutOrder( size_t aCount )
{
    std::vector<size_t> order;
    order.reserve( aCount );

    if( aCount == 0 )
        return order;

    int left = static_cast<int>( ( aCount - 1 ) / 2 );
    int right = left + 1;

    while( left >= 0 || right < static_cast<int>( aCount ) )
    {
        if( left >= 0 )
            order.push_back( static_cast<size_t>( left-- ) );

        if( right < static_cast<int>( aCount ) )
            order.push_back( static_cast<size_t>( right++ ) );
    }

    return order;
}

} // namespace

SKETCH_ROUTER::SKETCH_ROUTER( ROUTER* aRouter ) :
        m_router( aRouter )
{
}


SHAPE_LINE_CHAIN SKETCH_ROUTER::makeLane( const SHAPE_LINE_CHAIN& aGuide, int aOffset ) const
{
    if( aOffset == 0 )
        return aGuide;

    if( aGuide.SegmentCount() == 0 )
        return {};

    auto offsetSegment =
            [&]( const SEG& aSegment )
            {
                VECTOR2D direction( aSegment.B - aSegment.A );

                if( direction.EuclideanNorm() == 0.0 )
                    return aSegment;

                direction = direction / direction.EuclideanNorm();
                VECTOR2I normal( KiROUND( -direction.y * aOffset ),
                                 KiROUND( direction.x * aOffset ) );
                return SEG( aSegment.A + normal, aSegment.B + normal );
            };

    SHAPE_LINE_CHAIN lane;
    SEG previous = offsetSegment( aGuide.CSegment( 0 ) );
    lane.Append( previous.A );

    for( int i = 1; i < aGuide.SegmentCount(); ++i )
    {
        SEG current = offsetSegment( aGuide.CSegment( i ) );
        OPT_VECTOR2I intersection = previous.IntersectLines( current );

        if( intersection
                && ( *intersection - aGuide.CPoint( i ) ).EuclideanNorm()
                           <= std::max( 4 * std::abs( aOffset ), 1 ) )
        {
            lane.Append( *intersection );
        }
        else
        {
            lane.Append( previous.B );
            SHAPE_LINE_CHAIN join = DIRECTION_45().BuildInitialTrace(
                    previous.B, current.A, false, DIRECTION_45::MITERED_45 );

            for( int point = 1; point < join.PointCount(); ++point )
                lane.Append( join.CPoint( point ) );
        }

        previous = current;
    }

    lane.Append( previous.B );
    lane.Simplify();

    return lane;
}


SHAPE_LINE_CHAIN SKETCH_ROUTER::legalize45( const SHAPE_LINE_CHAIN& aPath,
                                             bool aPreferDiagonal ) const
{
    SHAPE_LINE_CHAIN result;

    if( aPath.PointCount() == 0 )
        return result;

    result.Append( aPath.CPoint( 0 ) );
    DIRECTION_45 previousDirection;

    for( int i = 1; i < aPath.PointCount(); ++i )
    {
        VECTOR2I start = result.CLastPoint();
        VECTOR2I end = aPath.CPoint( i );

        if( start == end )
            continue;

        SHAPE_LINE_CHAIN best;
        int bestDirectionPenalty = std::numeric_limits<int>::max();
        int bestCornerCount = std::numeric_limits<int>::max();

        for( bool diagonal : { aPreferDiagonal, !aPreferDiagonal } )
        {
            SHAPE_LINE_CHAIN trace = DIRECTION_45().BuildInitialTrace(
                    start, end, diagonal, DIRECTION_45::MITERED_45 );

            if( trace.SegmentCount() == 0 )
                continue;

            DIRECTION_45 firstDirection( trace.CSegment( 0 ) );
            int directionPenalty = previousDirection == DIRECTION_45()
                                           || firstDirection == previousDirection ? 0 : 1;
            int cornerCount = trace.SegmentCount() - 1;

            if( directionPenalty < bestDirectionPenalty
                    || ( directionPenalty == bestDirectionPenalty
                         && cornerCount < bestCornerCount ) )
            {
                best = std::move( trace );
                bestDirectionPenalty = directionPenalty;
                bestCornerCount = cornerCount;
            }
        }

        if( best.PointCount() < 2 )
            return {};

        for( int point = 1; point < best.PointCount(); ++point )
            result.Append( best.CPoint( point ) );

        previousDirection = DIRECTION_45( best.CSegment( -1 ) );
    }

    result.Simplify();
    return result;
}


SKETCH_ROUTER::RESULT SKETCH_ROUTER::Route( NODE* aWorld, const SHAPE_LINE_CHAIN& aGuide,
                                            std::vector<CONNECTION> aConnections, int aLayer )
{
    RESULT result;

    if( !m_router || !aWorld || aGuide.PointCount() < 2 || aConnections.empty() )
        return result;

    SHAPE_LINE_CHAIN guide = aGuide;

    // Users may draw the guide in either direction.  Orient it from the source bank toward the
    // target bank before ordering lanes.
    double sourceDirectionScore = 0.0;

    for( const CONNECTION& connection : aConnections )
    {
        sourceDirectionScore += ( connection.source - guide.CPoint( 0 ) ).EuclideanNorm()
                                - ( connection.source - guide.CLastPoint() ).EuclideanNorm();
    }

    if( sourceDirectionScore > 0 )
        guide = guide.Reverse();

    VECTOR2I guideVector = guide.CLastPoint() - guide.CPoint( 0 );

    if( guideVector.EuclideanNorm() == 0 )
        guideVector = guide.CPoint( 1 ) - guide.CPoint( 0 );

    // Rank both pad banks, then use the combined rank for lane assignment.  Source-only ordering
    // makes every mismatch emerge as a crossover at the destination; this Borda-style ordering
    // distributes the unavoidable fanout while keeping matching banks perfectly ordered.
    std::vector<size_t> sourceOrder( aConnections.size() );
    std::vector<size_t> targetOrder( aConnections.size() );
    std::vector<size_t> sourceRank( aConnections.size() );
    std::vector<size_t> targetRank( aConnections.size() );

    for( size_t i = 0; i < aConnections.size(); ++i )
    {
        sourceOrder[i] = i;
        targetOrder[i] = i;
    }

    auto lateralLess =
            [&]( size_t aA, size_t aB, bool aAtSource )
            {
                const VECTOR2I& origin = aAtSource ? guide.CPoint( 0 )
                                                   : guide.CLastPoint();
                const VECTOR2I& pointA = aAtSource ? aConnections[aA].source
                                                   : aConnections[aA].target;
                const VECTOR2I& pointB = aAtSource ? aConnections[aB].source
                                                   : aConnections[aB].target;
                int64_t lateralA = guideVector.Cross( pointA - origin );
                int64_t lateralB = guideVector.Cross( pointB - origin );

                return lateralA != lateralB ? lateralA < lateralB : aA < aB;
            };

    std::sort( sourceOrder.begin(), sourceOrder.end(),
               [&]( size_t aA, size_t aB ) { return lateralLess( aA, aB, true ); } );
    std::sort( targetOrder.begin(), targetOrder.end(),
               [&]( size_t aA, size_t aB ) { return lateralLess( aA, aB, false ); } );

    for( size_t rank = 0; rank < aConnections.size(); ++rank )
    {
        sourceRank[sourceOrder[rank]] = rank;
        targetRank[targetOrder[rank]] = rank;
    }

    std::vector<size_t> combinedOrder( aConnections.size() );

    for( size_t i = 0; i < aConnections.size(); ++i )
        combinedOrder[i] = i;

    std::sort( combinedOrder.begin(), combinedOrder.end(),
            [&]( size_t aA, size_t aB )
            {
                size_t scoreA = sourceRank[aA] + targetRank[aA];
                size_t scoreB = sourceRank[aB] + targetRank[aB];

                if( scoreA != scoreB )
                    return scoreA < scoreB;

                if( sourceRank[aA] != sourceRank[aB] )
                    return sourceRank[aA] < sourceRank[aB];

                return aA < aB;
            } );

    std::vector<CONNECTION> orderedConnections;
    orderedConnections.reserve( aConnections.size() );

    for( size_t index : combinedOrder )
        orderedConnections.push_back( aConnections[index] );

    aConnections = std::move( orderedConnections );

    int lanePitch = 0;

    for( const CONNECTION& connection : aConnections )
        lanePitch = std::max( lanePitch, connection.width + connection.clearance );

    if( lanePitch <= 0 )
        return result;

    // A mouse stroke can contain hundreds of samples.  Preserve its broad topology, but reduce it
    // to a handful of intent anchors before asking PNS to form track geometry.  Feeding every
    // sample into the posture builder creates the tiny alternating jogs that the interactive PNS
    // router normally avoids.
    int maxWidth = 0;

    for( const CONNECTION& connection : aConnections )
        maxWidth = std::max( maxWidth, connection.width );

    int bundleWidth = maxWidth
                      + static_cast<int>( aConnections.size() - 1 ) * lanePitch;
    int simplifyTolerance = std::max( { lanePitch * 2, bundleWidth / 2, 1 } );
    SHAPE_LINE_CHAIN rawGuide = guide;

    for( int pass = 0; pass < 8 && guide.PointCount() > 12; ++pass )
    {
        guide = rawGuide;
        guide.Simplify( simplifyTolerance );
        simplifyTolerance *= 2;
    }

    guide = legalize45( guide, false );

    if( guide.PointCount() < 2 )
        return result;

    std::unique_ptr<NODE> workingWorld( aWorld->Branch() );

    for( size_t i : centerOutOrder( aConnections.size() ) )
    {
        const CONNECTION& connection = aConnections[i];
        int offset = static_cast<int>( ( 2 * static_cast<long long>( i )
                                        - static_cast<long long>( aConnections.size() - 1 ) )
                                       * lanePitch / 2 );
        SHAPE_LINE_CHAIN lane = makeLane( guide, offset );

        if( lane.PointCount() < 2 )
        {
            ++result.failed;
            continue;
        }

        SHAPE_LINE_CHAIN laneCandidate;
        laneCandidate.Append( connection.source );

        for( int point = 0; point < lane.PointCount(); ++point )
            laneCandidate.Append( lane.CPoint( point ) );

        laneCandidate.Append( connection.target );
        laneCandidate.Simplify();

        LINE bestRoute;
        bool foundRoute = false;
        ROUTE_QUALITY bestQuality;
        int minimumSegmentLength = std::max( 3 * lanePitch, 4 * connection.width );
        int corridorRadius = std::max( 2 * lanePitch, bundleWidth / 2 + lanePitch );

        // Use the same essential sequence as LINE_PLACER: try both standard postures, evaluate
        // both obstacle windings, run the full PNS cleanup, then select by route quality.
        for( bool initialDiagonal : { false, true } )
        {
            SHAPE_LINE_CHAIN initialPath = legalize45( laneCandidate, initialDiagonal );

            if( initialPath.PointCount() < 2 )
                continue;

            LINE initial;
            initial.SetNet( connection.net );
            initial.SetLayer( aLayer );
            initial.SetWidth( connection.width );
            initial.SetShape( initialPath );

            WALKAROUND walkaround( workingWorld.get(), m_router );
            walkaround.SetAllowedPolicies( { WALKAROUND::WP_CW, WALKAROUND::WP_CCW } );
            walkaround.SetIterationLimit( m_router->Settings().WalkaroundIterationLimit() );

            WALKAROUND::RESULT walkResult = walkaround.Route( initial );

            for( WALKAROUND::WALK_POLICY policy : { WALKAROUND::WP_CW,
                                                    WALKAROUND::WP_CCW } )
            {
                if( walkResult.status[policy] != WALKAROUND::ST_DONE )
                    continue;

                const LINE& walked = walkResult.lines[policy];
                OPTIMIZER optimizer( workingWorld.get() );
                optimizer.SetCollisionMask( ITEM::ANY_T );
                optimizer.SetEffortLevel( OPTIMIZER::MERGE_SEGMENTS
                                          | OPTIMIZER::MERGE_OBTUSE
                                          | OPTIMIZER::MERGE_COLINEAR
                                          | OPTIMIZER::SMART_PADS
                                          | OPTIMIZER::KEEP_TOPOLOGY );

                LINE optimized;
                optimizer.Optimize( &walked, &optimized );

                // Keep the pre-gloss route in contention.  This lets the corridor score reject a
                // beautiful but excessive shortcut while still choosing the optimized route in
                // the normal case.
                std::array<const LINE*, 2> routeCandidates = { &walked, &optimized };

                for( const LINE* routeCandidate : routeCandidates )
                {
                    for( bool finalDiagonal : { false, true } )
                    {
                        SHAPE_LINE_CHAIN finalPath = legalize45( routeCandidate->CLine(),
                                                                 finalDiagonal );

                        if( finalPath.PointCount() < 2 )
                            continue;

                        LINE legalized( *routeCandidate );
                        legalized.SetShape( finalPath );
                        legalized.Line().Simplify();

                        if( workingWorld->CheckColliding( &legalized ) )
                            continue;

                        ROUTE_QUALITY quality = measureQuality( legalized.CLine(), lane,
                                                                minimumSegmentLength, lanePitch,
                                                                corridorRadius );

                        if( !foundRoute || quality < bestQuality )
                        {
                            bestRoute = legalized;
                            bestQuality = quality;
                            foundRoute = true;
                        }
                    }
                }
            }
        }

        if( !foundRoute )
        {
            ++result.failed;
            continue;
        }

        bestRoute.Line().Simplify();
        workingWorld->Add( bestRoute );
        bestRoute.ClearLinks();
        result.lines.push_back( bestRoute );
    }

    return result;
}

} // namespace PNS
