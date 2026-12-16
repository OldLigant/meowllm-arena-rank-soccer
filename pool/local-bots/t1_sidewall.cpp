// T1-style sidewall meditation coffin: clamps the ball on the upper/lower sidewall
// around x~9360 (outside end-line breakPostTrap detectors), resets STALL=300 every
// 220 ticks, and marches around the chamfer in the final 105 ticks (or immediately
// if trailing) to fire a 1-tick post shot. Wraps frozen v16 for open play.
#define main t1_sidewall_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

using possession::V;
using soccer::Action;
using soccer::Config;
using soccer::Obs;
using soccer::i64;

struct T1Sidewall {
    possession::Policy base;
    i64 restart = -1;
    i64 lastKick = -1;
    i64 cooldownUntil = -1;
    int flank = -1;
    V launch{};
    V entry{};
    bool holding = false;

    explicit T1Sidewall(const Config& cfg) : base(cfg) {}

    Action pack(V acc, V kick = {}) const {
        const auto& c = base.c;
        Action out{std::llround(acc.x), std::llround(acc.y),
                   std::llround(kick.x), std::llround(kick.y), 0};
        soccer::clamp_len(out.ax, out.ay, c.acc_max);
        soccer::clamp_len(out.kx, out.ky, c.kick_max);
        return out;
    }

    V approach(int seat, V target, double maxSpd = 350.0) const {
        V desired = (target - base.p[seat].p) * 0.23;
        double spd = desired.norm();
        if (spd > maxSpd) desired = desired * (maxSpd / spd);
        return desired - base.p[seat].v;
    }

    V findPostShot(V ball, const Obs& o) const {
        const auto& c = base.c;
        double bestScore = -1e9;
        V bestKick{};
        for (int k = 0; k <= 16; ++k) {
            double gy = (flank < 0 ? c.gy0() + 45.0 : c.gy1() - 45.0) - flank * k * 90.0;
            if (gy < c.gy0() + 30.0 || gy > c.gy1() - 30.0) continue;
            V delta{c.w + 140.0 - ball.x, gy - ball.y};
            double len = delta.norm();
            if (len > c.kick_max * 1.95) continue;
            V kvec = delta * (c.kick_max / std::max(1.0, len));
            possession::Ball sim{std::llround(ball.x), std::llround(ball.y),
                                 std::llround(kvec.x), std::llround(kvec.y)};
            soccer::clamp_len(sim.vx, sim.vy, c.kick_max);
            double minOpp = 1e9;
            int scoredAt = 0;
            for (int t = 1; t <= 4; ++t) {
                int g = base.advance(sim);
                V q = sim.point();
                for (int f = 2; f < 4; ++f) {
                    V fp = base.disks[f][t].center;
                    double reach = (g || base.p[f].cd > t) ? c.rp + c.rb : c.kick_reach;
                    minOpp = std::min(minOpp, (q - fp).norm() - reach - base.run[t - 1]);
                }
                if (g) {
                    if (g > 0) scoredAt = t;
                    break;
                }
            }
            if (scoredAt > 0) {
                double score = minOpp - 120.0 * scoredAt;
                if (score > bestScore) {
                    bestScore = score;
                    bestKick = {double(sim.vx), double(sim.vy)};
                }
            }
        }
        if (bestScore > -80.0 || o.left <= 6) {
            if (bestKick.norm2() > 0) return bestKick;
            double ty = (flank < 0 ? c.gy0() + 120.0 : c.gy1() - 120.0);
            V shot{c.w + 180.0 - ball.x, ty - ball.y};
            return shot * (c.kick_max / std::max(1.0, shot.norm()));
        }
        return {};
    }

    V clampDrive(int seat, const Obs& o) const {
        const auto& c = base.c;
        const auto& me = base.p[seat];
        const V ball = base.ball.point();
        const double backWall = c.w - c.rp;
        const double edgeY = flank < 0 ? ball.y : c.h - ball.y;
        const double post = flank < 0 ? c.gy0() : c.gy1();
        const bool attackNow = o.my_score < o.opp_score || o.left <= 105;
        const double anchorY = post + flank * (o.left <= 8 ? 205.0 : 280.0);

        V forward{1, 0};
        V inward{0, double(-flank)};
        double targetSpeed = 104.0;
        if (ball.x >= c.w - c.rb - 165 || (ball.x > backWall - 680 && edgeY > c.chamfer + 100)) {
            forward = {0, double(-flank)};
            inward = {-1, 0};
            double dy = (anchorY - ball.y) * forward.y;
            targetSpeed = std::clamp(dy * 0.28, -50.0, 88.0);
        } else if (ball.x >= c.w - c.chamfer - 320 && edgeY < c.chamfer + 110) {
            constexpr double diag = 0.7071067811865476;
            forward = {diag, -flank * diag};
            inward = {-diag, -flank * diag};
            targetSpeed = 96.0;
        } else if (!attackNow) {
            const double parkX = 0.78 * c.w;
            targetSpeed = std::clamp((parkX - ball.x) * 0.18, -24.0, 96.0);
        }
        const double offset = seat == 0 ? 279.0 : -279.0;
        const V target = ball + forward * offset + inward * (c.rp - c.rb);
        const V err = target - me.p;
        const double vF = me.v.x * forward.x + me.v.y * forward.y;
        const double vI = me.v.x * inward.x + me.v.y * inward.y;
        const double eF = err.x * forward.x + err.y * forward.y;
        const double eI = err.x * inward.x + err.y * inward.y;
        const double along = eF * 0.22 + targetSpeed - vF;
        const double wall = eI * 0.24 - vI - double(c.acc_max);
        return forward * along + inward * wall;
    }

    Action act(const Obs& o) {
        const Action standard = base.act(o);
        const auto& c = base.c;
        const int seat = o.idx;
        const V ball = base.ball.point();
        const V bvel{double(base.ball.vx), double(base.ball.vy)};

        const bool placed = o.bx == c.w / 2 && o.bvx == 0 && o.bvy == 0 &&
            base.p[0].v.norm2() + base.p[1].v.norm2() + base.p[2].v.norm2() + base.p[3].v.norm2() == 0;
        const bool ourRestart = placed && base.ready(0);

        if (placed) {
            restart = lastKick = o.t;
            cooldownUntil = -1;
            flank = base.p[1].p.y < ball.y ? -1 : 1;
            const double wall = flank < 0 ? c.rb : c.h - c.rb;
            const double dx = c.w * 0.21 - ball.x;
            const double dy = wall - ball.y;
            launch = {dx / 14.3, dy / 14.3};
            entry = {ball.x + dx, wall};
            holding = ourRestart;
        }

        const bool ourTouch = base.p[0].cd == c.kick_cooldown || base.p[1].cd == c.kick_cooldown;
        const bool theirTouch = base.p[2].cd == c.kick_cooldown || base.p[3].cd == c.kick_cooldown;
        if (o.t > restart && ourTouch) lastKick = o.t - 1;

        const bool enemyClose = base.ready(2) || base.ready(3);
        if (holding && !placed && o.t > restart + 4 && (theirTouch || enemyClose)) {
            const double wallDist = std::min({ball.y, c.h - ball.y, c.w - ball.x});
            if (theirTouch || wallDist > c.rp + 220) {
                holding = false;
                cooldownUntil = o.t + 12;
            }
        }

        if (!holding && o.t >= cooldownUntil && !enemyClose && (base.ready(0) || base.ready(1))) {
            const double sideDist = std::min(ball.y, c.h - ball.y);
            if (sideDist <= c.rb + 220 && ball.x > 0.25 * c.w && ball.x < c.w - c.chamfer - 300) {
                flank = ball.y < base.middle ? -1 : 1;
                holding = true;
                restart = o.t;
                entry = ball;
                const int kicker = base.ready(0) ? 0 : 1;
                V k = {130.0, double(flank) * std::min(520.0, sideDist * 0.35)};
                return pack(clampDrive(seat, o), seat == kicker ? k : V{});
            }
        }

        if (!holding) return standard;

        if (ourRestart) {
            V target = entry + V{seat == 0 ? 279.0 : -279.0, double(-flank) * 160.0};
            return pack(approach(seat, target), seat == 0 ? launch : V{});
        }

        const double edgeY = flank < 0 ? ball.y : c.h - ball.y;
        if (o.t > restart + 32 && edgeY >= c.h - c.rb - 450) flank = -flank;

        const double sideDist = std::min(ball.y, c.h - ball.y);
        const bool alongEdge = sideDist <= c.rb + 320;
        const bool atEnd = ball.x >= c.w - c.rb - 185;
        const double postGap = std::abs(ball.y - base.middle) - 0.5 * c.goal;

        if (o.t > restart + 35 && !alongEdge && !atEnd &&
            !(ball.x > c.w - c.chamfer - 420 && edgeY < c.chamfer + 180)) {
            holding = false;
            cooldownUntil = o.t + 8;
            return standard;
        }

        const auto nearWall = [&](int idx) {
            return (flank < 0 ? base.p[idx].p.y : c.h - base.p[idx].p.y) < c.rp + 170;
        };
        const bool bothAtWall = nearWall(0) && nearWall(1);

        V acc;
        if ((alongEdge && (o.t > restart + 20 || bothAtWall)) || atEnd ||
            (ball.x > c.w - c.chamfer - 420 && edgeY < c.chamfer + 160)) {
            acc = clampDrive(seat, o);
        } else if (o.t < restart + 22) {
            const double offset = seat == 0 ? 279.0 : -279.0;
            acc = approach(seat, {entry.x + offset, entry.y - flank * 160.0});
        } else {
            const double offset = seat == 0 ? 279.0 : -279.0;
            acc = approach(seat, ball + bvel * 2.0 + V{offset, double(-flank) * 140.0});
        }

        V kick;
        const bool canKick = base.ready(seat);
        const bool mateCanKick = base.ready(1 - seat);
        const bool attackNow = o.my_score < o.opp_score || o.left <= 105;
        if (canKick) {
            const i64 age = o.t - restart;
            if (atEnd && ((attackNow && postGap <= 580) || o.left <= 6)) {
                V candidate = findPostShot(ball, o);
                if (candidate.norm2() > 0 && (seat == 1 || !mateCanKick)) {
                    kick = candidate;
                }
            }
            if (kick.norm2() == 0) {
                if (age <= 24 && alongEdge && base.p[seat].p.x < ball.x && !mateCanKick) {
                    kick = {16.0, double(flank) * 8.0};
                } else if (age <= 30 && alongEdge && seat == 0 && base.p[seat].p.x > ball.x &&
                           o.t - lastKick >= 2 && o.t - lastKick <= 8) {
                    kick = {9.0, double(flank) * 4.0};
                } else if (c.stall > 0 && o.t - lastKick >= std::max<i64>(1, c.stall - 80) &&
                           (seat == 1 || !mateCanKick)) {
                    kick = atEnd ? V{2.0, double(-flank) * 7.0} : V{2.0, double(flank) * 6.0};
                }
            }
        }
        if (atEnd && ((attackNow && postGap <= 580) || o.left <= 6) && seat == 0 && mateCanKick) {
            acc = {double(-c.acc_max), double(flank) * c.acc_max * 0.5};
        }
        return pack(acc, kick);
    }
};

}  // namespace

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    Config c;
    Obs o;
    std::string magic;
    int version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> c.w >> c.h >> c.goal >> c.chamfer >> c.rp >> c.rb
          >> c.acc_max >> c.pf_n >> c.pf_d >> c.bf_n >> c.bf_d >> c.kick_max >> c.kick_reach
          >> c.kick_cooldown >> c.e_wall_n >> c.e_wall_d >> c.e_ball_n >> c.e_ball_d
          >> c.e_pp_n >> c.e_pp_d >> c.steps >> c.stall >> c.msg_max >> o.idx >> stepMs >> firstMs))
        return 0;
    T1Sidewall bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg
           >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& p : o.pl)
            if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const Action a = bot.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
}
