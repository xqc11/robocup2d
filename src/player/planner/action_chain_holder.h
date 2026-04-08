// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief holder of calculated chain action Header File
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

#ifndef ACTION_CHAIN_HOLDER_H
#define ACTION_CHAIN_HOLDER_H

namespace rcsc {
class WorldModel;
}

#include "action_chain_graph.h"
#include "field_evaluator.h"
#include "action_generator.h"

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>

#include <vector>

class ActionStatePair;
class CooperativeAction;

class ActionChainHolder {

private:
    ActionChainGraph::Ptr M_graph;
    FieldEvaluator::ConstPtr M_evaluator;
    ActionGenerator::ConstPtr M_generator;

  // 全局续执行状态（跨周期链式执行）
  bool M_has_prev_action_exec;
  rcsc::GameTime M_last_action_exec_time;
  std::size_t M_next_action_index;
  int M_prev_action_category;
  int M_prev_action_player_unum;
  int M_prev_action_target_player_unum;
  rcsc::Vector2D M_prev_action_target_point;

  // pass/receive 链令牌状态
  bool M_has_pass_chain_token;
  unsigned long M_pass_chain_token;
  int M_pass_chain_receiver_unum;
  rcsc::Vector2D M_pass_chain_receive_point;
  rcsc::GameTime M_pass_chain_time;

private:
    /*!
      \brief private constructor to inhibit instantiation expect singleton
     */
    ActionChainHolder();

    /*!
      \brief private constructor to inhibit instantiation expect singleton
     */
    ActionChainHolder( const ActionChainHolder & );

    /*!
      \brief private operator=
     */
    const ActionChainHolder & operator=( const ActionChainHolder & );

public:
    static
    ActionChainHolder & instance();

    static
    const
    ActionChainHolder & i();


public:
    void setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator );
    void setActionGenerator( const ActionGenerator::ConstPtr & generator );

    FieldEvaluator::ConstPtr fieldEvaluator() const;
    ActionGenerator::ConstPtr actionGenerator() const;

    void update( const rcsc::WorldModel & wm );

  // 链续执行管理
  void resetChainExecutionState();
  std::size_t selectActionIndex( const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & chain );
  void recordExecutedAction( const rcsc::WorldModel & wm,
                 const CooperativeAction & action,
                 const std::size_t action_index,
                 const std::size_t chain_size );

  // pass/receive 链令牌管理
  static unsigned long makePassChainToken( const int receiver_unum,
                       const rcsc::Vector2D & receive_point,
                       const int cycle );
  void publishPassChainToken( const rcsc::WorldModel & wm,
                const int receiver_unum,
                const rcsc::Vector2D & receive_point );
  bool bindReceivedPassChainToken( const rcsc::WorldModel & wm,
                   const int receiver_unum,
                   const rcsc::Vector2D & receive_point );
  bool hasPassChainToken() const;
  unsigned long passChainToken() const;

    const ActionChainGraph & graph() const;
};

#endif
