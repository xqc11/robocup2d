// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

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
#include <config.h>
#endif

#include "bhv_basic_move.h"

#include "strategy.h"

#include "bhv_basic_tackle.h"

#include "basic_actions/basic_actions.h"
#include "basic_actions/body_go_to_point.h"
#include "basic_actions/body_intercept.h"
#include "basic_actions/neck_turn_to_ball_or_scan.h"
#include "basic_actions/neck_turn_to_low_conf_teammate.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include "neck_offensive_intercept_neck.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!

 */
bool
Bhv_BasicMove::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_BasicMove" );

    //-----------------------------------------------
    // tackle
    if ( Bhv_BasicTackle( 0.8, 80.0 ).execute( agent ) )
    {
        return true;
    }

    const WorldModel & wm = agent->world();
    /*--------------------------------------------------------*/
    // chase ball
    const int self_min = wm.interceptTable().selfStep();
    const int mate_min = wm.interceptTable().teammateStep();
    const int opp_min = wm.interceptTable().opponentStep();

    // 优化：改进逼抢和拦截机制，增强防守和争抢球权时的积极性
    if ( ! wm.kickableTeammate()
         && ( self_min <= 4 // 优化：扩大尝试截球的步数容忍度（原为3），做到更积极的逼抢
              || ( self_min <= mate_min + 1 // 优化：允许与最快队友步数相差1步以内进行协防或补位，而不是绝对的 <= mate_min
                   && self_min < opp_min + 3 )
              )
         )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": intercept" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );

        return true;
    }

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    // 优化：中锋必须更积极地前插！
    // 将11号设定为主力中锋，当我们在前场持球或球往前走时：
    if ( wm.self().unum() == 11 && wm.ball().pos().x > -10.0 )
    {
        double offside_x = wm.offsideLineX();
        // 如果目前的目标点还在防守方越位线之后很远，或者正在回撤，强令强行前插
        // 逼近对方后位线（保持退后 1.2 米以免越位）
        if ( target_point.x < offside_x - 1.2 )
        {
            target_point.x = offside_x - 1.2;
            
            // 为了撕扯防线并接应倒三角回传，当 9 号或 10 号边锋下底时要主动向禁区中央跑动
            if ( wm.ball().pos().x > 36.0 && std::fabs( wm.ball().pos().y ) > 18.0 )
            {
                // 当队友在边路下底时，中锋不要冲得太深防止越位，停在罚球点附近(x:42-45左右)，准备迎击倒三角回传
                target_point.x = 42.5; 
                target_point.y = 0.0;  // 跑向中路禁区心脏地带
            }
        }
    }

    // 优化：赋予9号与10号边锋下底冲刺跑位的激励
    if ( ( wm.self().unum() == 9 || wm.self().unum() == 10 ) && wm.ball().pos().x > 0.0 )
    {
        // 己方持球时，边锋顺着边路疯狂前插下底
        if ( ! wm.kickableOpponent() )
        {
            target_point.x = std::max(target_point.x, wm.offsideLineX() - 1.5);
            // 9号左路，10号右路，向两侧拉开
            target_point.y = (wm.self().unum() == 9) ? -30.0 : 30.0;
        }
    }
    bool we_have_ball = (mate_min <= opp_min) || wm.kickableTeammate();
    
    if ( we_have_ball ) {
        // 进攻回合微调：增加侵略性和宽度
        if ( wm.self().unum() == 11 ) { 
            target_point.x += 4.5; // 中锋前插压迫防线
        } else if ( wm.self().unum() == 9 || wm.self().unum() == 10 ) {
            target_point.x += 3.0; // 边锋前压 
            target_point.y += ( target_point.y > 0.0 ) ? 2.5 : -2.5; // 边锋拉开宽度
        } else if ( wm.self().unum() == 8 && wm.ball().pos().x > 15.0 ) {
            target_point.x = 35.0; // 壶顶位置
            target_point.y = 0.0;
        } else if ( wm.self().unum() > 5 && wm.self().unum() < 9 ) {
            target_point.x += 2.0; // 中场前压支援
        }
    } else {

    }

    const double dash_power = Strategy::get_normal_dash_power( wm );

    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_BasicMove target=(%.1f %.1f) dist_thr=%.2f",
                  target_point.x, target_point.y,
                  dist_thr );

    agent->debugClient().addMessage( "BasicMove%.0f", dash_power );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    if ( ! Body_GoToPoint( target_point, dist_thr, dash_power
                           ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    // 优化：更好的视野与视野控制
    // 如果敌方能够踢球，或者球进入了本方深度防守半场（比如 x < -25），扩大关注范围并盯紧球
    if ( ( wm.kickableOpponent() || ( wm.ball().pos().x < -25.0 ) )
         && wm.ball().distFromSelf() < 22.0 ) // 优化：扩大视野关注距离（之前为18.0），提前预判传球危险
    {
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else
    {
        // 优化：在没有直接威胁的时候，进行场地的全面扫视以收集球员的位置信息
        agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
    }

    return true;
}
