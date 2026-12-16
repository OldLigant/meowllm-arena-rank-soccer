// Local reproduction of the forum's goal-line wedge. The server's physics
// applies body displacement before it checks whether the ball crossed.
#define main published_v16_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

struct GoalWedge : possession::Policy {
    using possession::Policy::Policy;
    using V = possession::V;
    using soccer_action = soccer::Action;

    bool finishes(soccer::Game game, const soccer_action (&moves)[4], int wedge) const {
        game.log = true;
        if (game.step(moves) != 0) return false;
        int touches = 0;
        for (const auto& event : game.events) {
            if (event.type != soccer::EV_TOUCH) continue;
            if (event.a != wedge) return false;
            ++touches;
        }
        return touches == 1;
    }

    soccer_action act(const soccer::Obs& o) {
        auto action = possession::Policy::act(o);
        if (ball.x < c.w * 0.78 || ready(2) || ready(3) || phase != OpenPlay)
            return action;

        const int shooter = ready(0) ? 0 : 1;
        if (!ready(shooter)) return action;
        const int wedge = 1 - shooter;
        const double y = std::clamp(double(ball.y), c.gy0() + 180., c.gy1() - 180.);
        if (p[wedge].p.x < ball.x - 1200 || std::abs(p[wedge].p.y - y) > c.goal * 0.85)
            return action;
        const V support = station(wedge, {double(c.w - c.rp - 85), y});
        const soccer_action wedgeMove{std::llround(support.x), std::llround(support.y), 0, 0, 0};
        if (o.idx == wedge) return wedgeMove;

        const V wedgeNext = p[wedge].p + p[wedge].v + support;
        const double reach = c.rp + c.rb;
        if (wedgeNext.x + reach <= c.w + 25 || ball.x + c.kick_max < c.w - 170)
            return action;

        const auto game = currentGame();
        soccer_action moves[4]{};
        moves[wedge] = wedgeMove;
        moves[shooter] = action;
        for (int shortfall : {90, 122, 60, 145, 32, 12}) {
            for (double offset : {0., -42., 42., -85., 85.}) {
                const V landing{double(c.w - shortfall),
                                std::clamp(wedgeNext.y + offset, c.gy0() + 45., c.gy1() - 45.)};
                const V kick = landing - ball.point();
                if (kick.x <= 0 || kick.norm2() > c.kick_max * c.kick_max) continue;
                moves[shooter].kx = std::llround(kick.x);
                moves[shooter].ky = std::llround(kick.y);
                // Also require success when each opponent accelerates toward the landing point.
                for (int opponent = 2; opponent < 4; ++opponent) {
                    const V intercept = station(opponent, landing);
                    moves[opponent] = {-std::llround(intercept.x), std::llround(intercept.y), 0, 0, 0};
                }
                if (!finishes(game, moves, wedge)) continue;
                auto away = game;
                away.px[wedge] = c.w / 2;
                if (away.step(moves) == 0) continue;
                action.kx = moves[shooter].kx;
                action.ky = moves[shooter].ky;
                return action;
            }
        }
        return action;
    }
};

}  // namespace

#ifndef SOCCER_PHYSICS_FIXTURE
int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    soccer::Config c;
    soccer::Obs o;
    std::string magic;
    int version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> c.w >> c.h >> c.goal >> c.chamfer >> c.rp >> c.rb
          >> c.acc_max >> c.pf_n >> c.pf_d >> c.bf_n >> c.bf_d >> c.kick_max >> c.kick_reach
          >> c.kick_cooldown >> c.e_wall_n >> c.e_wall_d >> c.e_ball_n >> c.e_ball_d >> c.e_pp_n
          >> c.e_pp_d >> c.steps >> c.stall >> c.msg_max >> o.idx >> stepMs >> firstMs)) return 0;
    GoalWedge policy(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg
                    >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& p : o.pl)
            if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const auto a = policy.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
    return 0;
}
#endif
