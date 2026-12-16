// Local replay-inspired defender for a two-player wall cradle. The inside
// runner hits the back of the wedge; the wedge then plays the runner in.
#define main published_v16_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

struct WallPiledriver : possession::Policy {
    using possession::Policy::Policy;
    using V = possession::V;
    using soccer_action = soccer::Action;
    using i64 = soccer::i64;

    i64 relayUntil = -1;
    int receiver = -1;

    V drive(int player, int wall) const {
        const auto& car = p[player];
        const double ax = 0.17 * (ball.x - car.p.x) + 0.30 * (ball.vx - car.v.x);
        V direction{ax, double(wall * c.acc_max)};
        return direction.scaled(c.acc_max);
    }

    soccer_action movement(V acceleration) const {
        return {std::llround(acceleration.x), std::llround(acceleration.y), 0, 0, 0};
    }

    V release(int wedge, int runner, const soccer_action (&motion)[4]) const {
        const auto game = currentGame();
        const V outlet = p[runner].p + p[runner].v;
        const V line = outlet - ball.point();
        const int side = ball.y > middle ? 1 : -1;
        double best = -1;
        V selected;
        for (double pace : {710., 780., 640., 570.}) {
            for (double lateral : {0., -65., 65., -145., 145., -230., 230., -330., 330., -450., 450.}) {
                const V kick = (line + V{lateral, 0}).scaled(pace);
                soccer_action actions[4]{motion[0], motion[1], motion[2], motion[3]};
                actions[wedge].kx = std::llround(kick.x);
                actions[wedge].ky = std::llround(kick.y);
                double safety = 1000;
                // The two wall players may hold their positions or spread
                // sideways as the wedge forces them apart.
                for (i64 spread : {i64{0}, c.acc_max}) {
                    for (int i = 2; i < 4; ++i)
                        actions[i] = {(p[i].p.x < ball.x ? 1 : -1) * spread, 0, 0, 0, 0};
                    auto next = game;
                    if (next.step(actions) != -1 || (ball.y - next.by) * side < 270 || next.cd[runner] != 0) {
                        safety = -1;
                        break;
                    }
                    const auto distance = [&](int i) {
                        return std::hypot(next.px[i] - next.bx, next.py[i] - next.by);
                    };
                    safety = std::min({safety, 480 - distance(runner), distance(2) - 510, distance(3) - 510});
                }
                if (safety > best && safety > 0) {
                    best = safety;
                    selected = kick;
                }
            }
        }
        return selected;
    }

    soccer_action act(const soccer::Obs& o) {
        auto action = possession::Policy::act(o);
        const int side = ball.y > middle ? 1 : -1;
        const double edge = side > 0 ? c.h - ball.y : ball.y;
        const V point = ball.point();

        if (o.idx == receiver && o.t <= relayUntil && ready(receiver) && !ready(2) && !ready(3)) {
            // The exposed goal is directly reachable from the inside shoulder.
            const V shot = (V{double(c.w + 100), middle} - point).scaled(c.kick_max);
            action.kx = std::llround(shot.x);
            action.ky = std::llround(shot.y);
            return action;
        }
        if (edge > c.rb + 65 || std::abs(ball.vx) > 215 || std::abs(ball.vy) > 215 ||
            (p[2].p.x - ball.x) * (p[3].p.x - ball.x) >= 0 ||
            (p[2].p - point).norm2() > 800 * 800 || (p[3].p - point).norm2() > 800 * 800 ||
            std::abs(p[2].p.y - p[3].p.y) > 350) return action;

        const int wedge = side * (p[0].p.y - p[1].p.y) > 0 ? 0 : 1;
        const int runner = 1 - wedge;
        if (std::abs(p[wedge].p.x - ball.x) > 650 || std::abs(p[runner].p.x - ball.x) > 900 ||
            (point.y - p[wedge].p.y) * side > 1100) return action;
        soccer_action motion[4]{};
        motion[wedge] = movement(drive(wedge, side));
        motion[runner] = movement(drive(runner, side));
        if (ready(wedge) && p[runner].cd <= 1) {
            motion[wedge] = movement({0., -17. * side});
            const V kick = release(wedge, runner, motion);
            if (kick.norm2() > 0) {
                receiver = runner;
                relayUntil = o.t + 2;
                motion[wedge].kx = std::llround(kick.x);
                motion[wedge].ky = std::llround(kick.y);
                return motion[o.idx];
            }
            return action;
        }
        return motion[o.idx];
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
    WallPiledriver policy(c);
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
