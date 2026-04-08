// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief holder of calculated chain action Source File
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "action_chain_holder.h"

#include "action_state_pair.h"
#include "cooperative_action.h"

#include <rcsc/player/world_model.h>

#include <cmath>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!

 */
ActionChainHolder::ActionChainHolder()
    : M_graph(),
      M_evaluator(),
    M_generator(),
    M_has_prev_action_exec( false ),
    M_last_action_exec_time( 0, 0 ),
    M_next_action_index( 0 ),
    M_prev_action_category( CooperativeAction::NoAction ),
    M_prev_action_player_unum( Unum_Unknown ),
    M_prev_action_target_player_unum( Unum_Unknown ),
    M_prev_action_target_point( 0.0, 0.0 ),
    M_has_pass_chain_token( false ),
    M_pass_chain_token( 0 ),
    M_pass_chain_receiver_unum( Unum_Unknown ),
    M_pass_chain_receive_point( 0.0, 0.0 ),
    M_pass_chain_time( 0, 0 )
{

}

/*-------------------------------------------------------------------*/
/*!

 */
ActionChainHolder &
ActionChainHolder::instance()
{
    static ActionChainHolder s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!

 */
const
ActionChainHolder &
ActionChainHolder::i()
{
    return instance();
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator )
{
    M_evaluator = evaluator;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::setActionGenerator( const ActionGenerator::ConstPtr & generator )
{
    M_generator = generator;
}

/*-------------------------------------------------------------------*/
/*!

 */
FieldEvaluator::ConstPtr
ActionChainHolder::fieldEvaluator() const
{
    return M_evaluator;
}

/*-------------------------------------------------------------------*/
/*!

 */
ActionGenerator::ConstPtr
ActionChainHolder::actionGenerator() const
{
    return M_generator;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::update( const WorldModel & wm )
{
    static GameTime s_update_time( 0, 0 );
    static FieldEvaluator::ConstPtr s_update_evaluator;
    static ActionGenerator::ConstPtr s_update_generator;

    if ( s_update_time == wm.time()
         && s_update_evaluator == M_evaluator
         && s_update_generator == M_generator )
    {
        return;
    }
    s_update_time = wm.time();
    s_update_evaluator = M_evaluator;
    s_update_generator = M_generator;

    M_graph = ActionChainGraph::Ptr( new ActionChainGraph( M_evaluator, M_generator ) );
    M_graph->calculate( wm );
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::resetChainExecutionState()
{
    M_has_prev_action_exec = false;
    M_next_action_index = 0;
}

/*-------------------------------------------------------------------*/
/*!

 */
std::size_t
ActionChainHolder::selectActionIndex( const WorldModel & wm,
                                      const std::vector< ActionStatePair > & chain )
{
    if ( chain.empty() )
    {
        resetChainExecutionState();
        return 0;
    }

    std::size_t selected = 0;

    if ( M_has_prev_action_exec
         && wm.time().cycle() == M_last_action_exec_time.cycle() + 1
         && M_next_action_index > 0
         && M_next_action_index < chain.size() )
    {
        const CooperativeAction & prev_expected = chain[M_next_action_index - 1].action();
        if ( static_cast< int >( prev_expected.category() ) == M_prev_action_category
             && prev_expected.playerUnum() == M_prev_action_player_unum
             && prev_expected.targetPlayerUnum() == M_prev_action_target_player_unum
             && prev_expected.targetPoint().dist2( M_prev_action_target_point ) < std::pow( 2.0, 2 ) )
        {
            const CooperativeAction & next_action = chain[M_next_action_index].action();
            if ( next_action.playerUnum() == wm.self().unum() )
            {
                selected = M_next_action_index;
            }
        }
    }

    return selected;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::recordExecutedAction( const WorldModel & wm,
                                         const CooperativeAction & action,
                                         const std::size_t action_index,
                                         const std::size_t chain_size )
{
    M_has_prev_action_exec = true;
    M_last_action_exec_time = wm.time();
    M_next_action_index = action_index + 1;
    M_prev_action_category = static_cast< int >( action.category() );
    M_prev_action_player_unum = action.playerUnum();
    M_prev_action_target_player_unum = action.targetPlayerUnum();
    M_prev_action_target_point = action.targetPoint();

    if ( M_next_action_index >= chain_size )
    {
        M_next_action_index = 0;
    }
}

/*-------------------------------------------------------------------*/
/*!

 */
unsigned long
ActionChainHolder::makePassChainToken( const int receiver_unum,
                                       const Vector2D & receive_point,
                                       const int cycle )
{
    const long qx = static_cast< long >( std::lround( receive_point.x * 10.0 ) );
    const long qy = static_cast< long >( std::lround( receive_point.y * 10.0 ) );

    unsigned long token = 1469598103934665603ULL;
    token ^= static_cast< unsigned long >( receiver_unum + 131 );
    token *= 1099511628211ULL;
    token ^= static_cast< unsigned long >( qx + 4099 );
    token *= 1099511628211ULL;
    token ^= static_cast< unsigned long >( qy + 8191 );
    token *= 1099511628211ULL;
    token ^= static_cast< unsigned long >( cycle + 16381 );
    return token;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
ActionChainHolder::publishPassChainToken( const WorldModel & wm,
                                          const int receiver_unum,
                                          const Vector2D & receive_point )
{
    M_pass_chain_receiver_unum = receiver_unum;
    M_pass_chain_receive_point = receive_point;
    M_pass_chain_time = wm.time();
    M_pass_chain_token = makePassChainToken( receiver_unum,
                                             receive_point,
                                             wm.time().cycle() );
    M_has_pass_chain_token = true;
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
ActionChainHolder::bindReceivedPassChainToken( const WorldModel & wm,
                                               const int receiver_unum,
                                               const Vector2D & receive_point )
{
    const unsigned long token = makePassChainToken( receiver_unum,
                                                     receive_point,
                                                     wm.time().cycle() );

    M_pass_chain_receiver_unum = receiver_unum;
    M_pass_chain_receive_point = receive_point;
    M_pass_chain_time = wm.time();
    M_pass_chain_token = token;
    M_has_pass_chain_token = true;

    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
ActionChainHolder::hasPassChainToken() const
{
    return M_has_pass_chain_token;
}

/*-------------------------------------------------------------------*/
/*!

 */
unsigned long
ActionChainHolder::passChainToken() const
{
    return M_pass_chain_token;
}

/*-------------------------------------------------------------------*/
/*!

 */
const ActionChainGraph &
ActionChainHolder::graph() const
{
    return *M_graph;
}
