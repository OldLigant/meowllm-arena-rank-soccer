// Local #11 sparring policy. The sealed v16 supplies normal team play.
// A recovered ball in our own half is a shooting chance whenever the flight
// clears the keeper's reach, even if the opponent has kept one player back.
#define main empty_net_sniper_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

using possession::V;
using soccer::Action;
using soccer::Config;
using soccer::Obs;
using soccer::i64;

struct Lane {
    i64 kx = 0;
    i64 ky = 0;
    double value = -1e9;
};

class EmptyNetSniper {
public:
    explicit EmptyNetSniper(const Config& config) : base(config) {}

    Action act(const Obs& o) {
        Action action = base.act(o);
        if (o.bx >= base.c.w / 2 || base.ready(2) || base.ready(3) ||
            (!base.ready(0) && !base.ready(1))) return action;

        const Lane lane = shot(o.left);
        if (!lane.kx) return action;

        // Both players reconstruct the same shot. Cancel the fallback's
        // intended pass or dribble so its receiver does not keep following it.
        base.phase = possession::Policy::OpenPlay;
        base.passReceiver = -1;
        base.driveUntil = -1;
        base.returnDue = -1;
        const int shooter = base.ready(0) ? 0 : 1;
        if (o.idx == shooter) {
            action.kx = lane.kx;
            action.ky = lane.ky;
        }
        return action;
    }

private:
    possession::Policy base;
    static constexpr int horizon = 34;

    double laneValue(i64 kx, i64 ky, int limit, int expectedBounces) const {
        const auto& c = base.c;
        i64 x = base.ball.x, y = base.ball.y, vx = kx, vy = ky;
        double strict = 2400, turning = 2400;
        int bounces = 0;
        constexpr unsigned sideWalls = (1u << 2) | (1u << 3);

        for (int step = 1; step <= limit; ++step) {
            x += vx;
            y += vy;
            const bool goal = x > c.w && y >= c.gy0() && y <= c.gy1();
            if (!goal) {
                const unsigned walls = soccer::wall_collide(
                    base.walls, base.nw, c.gy0(), c.gy1(), true, c.rb,
                    c.e_wall_n, c.e_wall_d, x, y, vx, vy);
                if ((walls & ~sideWalls) || vx <= 0) return -1e9;
                if (walls & sideWalls) ++bounces;
                if (bounces > expectedBounces) return -1e9;
            }
            const V point{double(x), double(y)};
            for (int p = 0; p < 4; ++p) {
                const auto& player = base.p[p];
                const double distance = (point - base.disks[p][step].center).norm();
                const double body = c.rp + c.rb;
                const double radius = p >= 2 && !goal && player.cd <= step ? c.kick_reach : body;
                const double endWall = double(x - (c.w - c.rp)) - radius;

                if (p < 2) {
                    // Leave room for either teammate's current acceleration.
                    const double clearance = distance - body - base.run[std::min(step, 3)];
                    if (clearance < 15) return -1e9;
                    continue;
                }

                const bool wrongWay = (point.y - player.p.y) * player.v.y < 0 &&
                                      std::abs(player.v.y) >= 95.;
                const int reaction = wrongWay ? 2 : 1;
                strict = std::min(strict, std::max(distance - base.run[step] - radius, endWall));
                turning = std::min(turning,
                    std::max(distance - base.run[std::max(0, step - reaction)] - radius, endWall));
                if (strict < -220 || turning < 30) return -1e9;
            }

            if (goal) {
                if (bounces != expectedBounces) return -1e9;
                if (strict < 35 && turning < 140) return -1e9;
                const double post = std::min(y - c.gy0(), c.gy1() - y);
                return 0.64 * strict + 0.36 * turning - 14 * step - 45 * bounces + 0.07 * post;
            }
            vx = soccer::tdiv(vx * c.bf_n, c.bf_d);
            vy = soccer::tdiv(vy * c.bf_n, c.bf_d);
        }
        return -1e9;
    }

    Lane shot(i64 left) const {
        const auto& c = base.c;
        const int limit = int(std::min<i64>(horizon, left));
        if (limit < 7) return {};
        const double dx = c.w - base.ball.x + 170.;
        Lane best;
        for (int side : {0, -1, 1}) {
            const double wall = side < 0 ? c.rb : c.h - c.rb;
            for (int slot = 0; slot <= 20; ++slot) {
                const double yGoal = c.gy0() + (0.03 + 0.94 * slot / 20.) * c.goal;
                const double aim = side == 0 ? yGoal :
                                   wall + (wall - yGoal) * c.e_wall_d / c.e_wall_n;
                const double dy = aim - base.ball.y;
                const double gain = c.kick_max / std::hypot(dx, dy);
                i64 kx = std::llround(dx * gain);
                i64 ky = std::llround(dy * gain);
                soccer::clamp_len(kx, ky, c.kick_max);
                const double value = laneValue(kx, ky, limit, side != 0);
                if (value > best.value) best = {kx, ky, value};
            }
        }
        return best;
    }
};

}  // namespace

#ifndef SNIPER_NO_MAIN
int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    Config c;
    Obs o;
    std::string magic;
    i64 version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> c.w >> c.h >> c.goal >> c.chamfer >> c.rp >> c.rb
          >> c.acc_max >> c.pf_n >> c.pf_d >> c.bf_n >> c.bf_d >> c.kick_max >> c.kick_reach >> c.kick_cooldown
          >> c.e_wall_n >> c.e_wall_d >> c.e_ball_n >> c.e_ball_d >> c.e_pp_n >> c.e_pp_d
          >> c.steps >> c.stall >> c.msg_max >> o.idx >> stepMs >> firstMs)) return 0;
    EmptyNetSniper bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& player : o.pl) {
            if (!(std::cin >> player.x >> player.y >> player.vx >> player.vy >> player.cd)) return 0;
        }
        const Action a = bot.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
    return 0;
}
#endif
