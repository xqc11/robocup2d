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

    // 优化：前场二人（10/11号）更智能地前插
    // 仅在我方有控球优势或球明显前推时主动压上，避免无效越位冲刺
    if ( wm.self().unum() >= 10 )
    {
        const Vector2D bpos = wm.ball().pos();
        const bool attack_momentum
            = ( bpos.x > -10.0
                && ( wm.kickableTeammate()
                     || mate_min <= opp_min + 1 ) );

        if ( attack_momentum )
        {
            const double offside_x = wm.offsideLineX();
            // 球越靠前，越位缓冲越保守，降低“贴线越位”风险
            const double offside_buffer = ( bpos.x > 30.0 ? 2.0 : 1.4 );
            const double front_x = offside_x - offside_buffer;

            // 只向前提速，不强制后撤
            if ( target_point.x < front_x )
            {
                target_point.x = front_x;
            }

            // 队友边路下底：形成“双点接应”
            // 11号偏中路抢点（罚球点附近）；10号偏弱侧后点包抄
            if ( bpos.x > 36.0 && std::fabs( bpos.y ) > 15.0 )
            {
                const double support_x = std::min( front_x, 43.5 );
                target_point.x = std::max( target_point.x, support_x );

                if ( wm.self().unum() == 11 )
                {
                    // 中路倒三角主接应点
                    target_point.y = target_point.y * 0.35 + 0.0 * 0.65;
                }
                else
                {
                    // 10号走弱侧半空间，拉开第二落点
                    const double weak_side_y = ( bpos.y >= 0.0 ? -7.0 : 7.0 );
                    target_point.y = target_point.y * 0.35 + weak_side_y * 0.65;
                }
            }
        }
    }

    // 记录阵型基准点，用于防守时保持整体结构
    const Vector2D formation_anchor = target_point;

    // 优化：无球跑位策略（进攻/防守自适应）
    // 目标：
    // 1) 防止球员在底线附近“卡住”
    // 2) 进攻时更积极前插并拉开纵深
    // 3) 防守时可盯人干扰，避免盲目回撤扎堆
    const bool our_possession_like
        = ( wm.kickableTeammate()
            || ( self_min <= mate_min + 1 && self_min <= opp_min + 1 ) );
    const bool opp_possession_like
        = ( wm.kickableOpponent()
            || opp_min + 1 < std::min( self_min, mate_min ) );

    // 进攻倾向：向前跑空位，但控制在越位线内
    if ( our_possession_like && ! opp_possession_like )
    {
        const bool flank_attack
            = ( std::fabs( wm.ball().pos().y ) > 17.0
                && std::fabs( formation_anchor.y ) > 7.0
                && wm.ball().pos().x > 20.0 );

        // 边路推进时允许更贴越位线一点点，增强下底深度
        const double offside_margin = ( flank_attack ? 1.2 : 1.5 );
        const double offside_safe_x = wm.offsideLineX() - offside_margin;
        const double forward_bonus = ( flank_attack ? 1.2 : 0.0 );
        const double desired_x = std::max( target_point.x,
                                           wm.ball().pos().x + 6.0 + forward_bonus );
        target_point.x = std::min( desired_x, offside_safe_x );

        // 支援禁区：当队友在边路下底且球接近对方底线时，中场（6-8号）前插进入禁区支援
        // 条件：球位于对方半场接近底线（x > 36）且靠近边线（|y| > 15）
        if ( wm.self().unum() >= 6 && wm.self().unum() <= 8 )
        {
            const Vector2D bpos = wm.ball().pos();
            if ( bpos.x > 36.0 && std::fabs( bpos.y ) > 15.0 )
            {
                // 支援目标点尽量进入禁区附近，但不越位
                const double support_x = std::min( offside_safe_x, 43.2 );
                target_point.x = support_x;

                // y 朝向罚球区内侧（靠近中路），并略向球所在边线方向靠拢以便接应
                const double side_y = ( bpos.y >= 0.0 ? 6.5 : -6.5 );
                // 与当前走廊偏移做平滑融合，避免突变
                target_point.y = target_point.y * 0.4 + side_y * 0.6;
            }
        }

        // 按球衣号轻微分配跑位走廊，减少多人重叠
        const int lane_group = ( wm.self().unum() % 3 );
        double lane_shift = 0.0;
        if ( lane_group == 0 ) lane_shift = -4.0;
        else if ( lane_group == 1 ) lane_shift = 0.0;
        else lane_shift = 4.0;
        target_point.y += lane_shift;
    }

    // 防守倾向：优先盯住球附近最近对手（延迟其转身/出球）
    if ( opp_possession_like )
    {
        double near_opp_dist = 1000.0;
        const PlayerObject * near_opp = wm.getOpponentNearestTo( wm.ball().pos(), 10, &near_opp_dist );

        // 仅由少数“压迫者”去扑球，其他人保持阵型，不再全员追球
        const bool should_press
            = ( self_min <= mate_min + 1
                && self_min <= opp_min + 1
                && wm.ball().distFromSelf() < 18.0 );

        if ( should_press
             && near_opp
             && near_opp->distFromBall() < 10.0
             && wm.self().pos().x < 20.0 )
        {
            // 从“我方球门一侧”贴身盯人，避免被轻松转身推进
            target_point = near_opp->pos();
            target_point.x -= 1.5;
            target_point.y += ( near_opp->pos().y >= 0.0 ? -1.0 : 1.0 );
        }
        else
        {
            // 区域防守：其余球员围绕阵型基准点防守，随球做有限幅度联动
            // x 方向：允许小幅跟随球回撤，但限制过度前压/后缩
            const double zonal_x = std::min( formation_anchor.x,
                                             wm.ball().pos().x - 8.0 );
            target_point.x = std::max( zonal_x, formation_anchor.x - 4.0 );

            // y 方向：只做部分随球，不直接冲向球点，保证横向层次
            const double blended_y = formation_anchor.y * 0.7 + wm.ball().pos().y * 0.3;
            target_point.y = bound( formation_anchor.y - 6.0,
                                    blended_y,
                                    formation_anchor.y + 6.0 );

            // 后卫线额外限制：维持在本方半场防线附近，避免被吸到球附近挤作一团
            if ( wm.self().unum() >= 2 && wm.self().unum() <= 5 )
            {
                target_point.x = std::min( target_point.x, -8.0 );
            }
        }
    }

   
    // 优化：后卫防止“挤作一团”
    // 当 2~5 号（后卫线）与最近后卫距离过近时，自动横向拉开，保持出球通道。
    if ( wm.self().unum() >= 2 && wm.self().unum() <= 5 )
    {
        const AbstractPlayerObject * nearest_defender = nullptr;
        double nearest_dist = 1000.0;

        for ( PlayerObject::Cont::const_iterator it = wm.teammatesFromSelf().begin();
              it != wm.teammatesFromSelf().end();
              ++it )
        {
            if ( ! (*it) )
            {
                continue;
            }

            const int unum = (*it)->unum();
            if ( unum < 2 || unum > 5 || unum == wm.self().unum() )
            {
                continue;
            }

            const double dist = (*it)->distFromSelf();
            if ( dist < nearest_dist )
            {
                nearest_dist = dist;
                nearest_defender = *it;
            }
        }

        if ( nearest_defender && nearest_dist < 6.0 )
        {
            const double spread_sign = ( wm.self().pos().y >= nearest_defender->pos().y
                                         ? 1.0
                                         : -1.0 );
            const double spread_amount = ( 6.0 - nearest_dist ) * 1.2;

            target_point.y += spread_sign * spread_amount;
            target_point.y = bound( -ServerParam::i().pitchHalfWidth() + 3.0,
                                    target_point.y,
                                    +ServerParam::i().pitchHalfWidth() - 3.0 );

            // x 方向也做轻微错位，避免同一竖线重叠
            if ( std::fabs( wm.self().pos().x - nearest_defender->pos().x ) < 2.0 )
            {
                target_point.x -= 0.8;
            }
        }
    }

    // 开场阶段固定左右后卫侧位，避免 2/5 号互换边路
    if ( wm.self().unum() == 2 || wm.self().unum() == 5 )
    {
        const bool opening_phase
            = ( wm.gameMode().type() == GameMode::BeforeKickOff
                || wm.gameMode().type() == GameMode::KickOff_
                || ( wm.gameMode().type() == GameMode::PlayOn
                     && wm.time().cycle() < 300 ) );

        if ( opening_phase )
        {
            double anchor_y = formation_anchor.y;
            if ( std::fabs( anchor_y ) < 0.5 )
            {
                // 阵型锚点不明显时，按球衣号给默认侧位
                anchor_y = ( wm.self().unum() == 2 ? -8.0 : 8.0 );
            }

            const double side_sign = ( anchor_y >= 0.0 ? 1.0 : -1.0 );
            const double center_guard = 1.5;

            if ( side_sign > 0.0 && target_point.y < center_guard )
            {
                target_point.y = center_guard;
            }
            else if ( side_sign < 0.0 && target_point.y > -center_guard )
            {
                target_point.y = -center_guard;
            }

            // 进一步向各自边路锚点回拉，减少交叉换位
            target_point.y = target_point.y * 0.6 + anchor_y * 0.4;
        }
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
