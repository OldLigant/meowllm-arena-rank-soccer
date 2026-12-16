// Local sparring variant for the forum's wide switch into a one-touch bank.
#define main wide_bank_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {
using possession::Ball;
using possession::V;
using soccer::Action;
using soccer::Obs;
using soccer::i64;

struct Switch {
    V kick;
    possession::Meet arrival{};
    double score = 0;
};

class WideBank : public possession::Policy {
    int lastKicker = -1;
    i64 lastKick = -100;
    double lastKickY = 0;
    double oldY = 0;
    int receiver = -1;
    i64 receiveBy = -1;
    V receiveAt;
    Ball expected{};

    Ball kicked(V direction) const {
        Ball path = ball;
        path.vx = std::llround(direction.x);
        path.vy = std::llround(direction.y);
        soccer::clamp_len(path.vx, path.vy, c.kick_max);
        return path;
    }

    V bankShot(const Action& action, i64 left) const {
        const V original{double(action.kx), double(action.ky)};
        if (clearDirectShot(original)) return original;
        double best = 30;
        V chosen = original;
        for (int side : {-1, 1}) {
            const double wall = side < 0 ? c.rb : c.h - c.rb;
            for (int slot = 0; slot <= 14; ++slot) {
                const double mouth = c.gy0() + (0.04 + 0.92 * slot / 14.) * c.goal;
                const double mirrored = wall + (wall - mouth) * c.e_wall_d / c.e_wall_n;
                const V ray = (V{double(c.w) + 40, mirrored} - ball.point()).scaled(c.kick_max);
                Ball shot = kicked(ray);
                const V kick{double(shot.vx), double(shot.vy)};
                double room = 2400;
                int bounces = 0;
                for (int t = 1; t <= 30 && t <= left; ++t) {
                    const i64 oldVy = shot.vy;
                    const int goal = advance(shot);
                    if (oldVy * shot.vy < 0) {
                        if (shot.y != wall || ++bounces > 1) break;
                    }
                    for (int j = 0; j < 4; ++j) {
                        const double hitRange = j >= 2 && !goal && p[j].cd <= t ? c.kick_reach : c.rp + c.rb;
                        const double reaction = j >= 2 ? 0.80 * run[std::max(0, t - 2)] : 0.;
                        if (j < 2 && t > 3) continue;
                        room = std::min(room, (shot.point() - disks[j][t].center).norm() - reaction - hitRange);
                    }
                    if (room < 0 || goal < 0) break;
                    if (goal > 0) {
                        const double value = room - 5 * t;
                        if (bounces == 1 && value > best) {
                            best = value;
                            chosen = kick;
                        }
                        break;
                    }
                }
            }
        }
        return chosen;
    }

    Switch planSwitch(int passer) const {
        const int mate = 1 - passer;
        const double wing = ball.y < middle ? 1. : -1.;
        Switch best;
        for (double width : {0.25, 0.32, 0.39}) {
            for (double offset : {-800., 0., 800.}) {
                const V aim{std::clamp(p[mate].p.x + p[mate].v.x * 4 + offset, .46*c.w, .61*c.w),
                            middle + wing * c.h * width};
                Ball path = kicked((aim - ball.point()).scaled(.985*c.kick_max));
                const V kick{double(path.vx), double(path.vy)};
                double room = 2200;
                for (int t = 1; t <= 20; ++t) {
                    if (advance(path)) break;
                    const V q = path.point();
                    for (int j : {2, 3}) {
                        room = std::min(room, (q - disks[j][t].center).norm() - c.kick_reach
                                             - 0.88 * run[std::max(0, t - 2)]);
                    }
                    if (room < 175 || (t <= 2 && (q - disks[passer][t].center).norm() < c.rp+c.rb)) break;
                    if (t < p[mate].cd || q.x < .46*c.w || q.x > .64*c.w ||
                        wing * (q.y - middle) < .15*c.h || std::abs(q.y - ball.y) < .35*c.h || gap(mate, q, t) > -120.)
                        continue;
                    const double value = room - 10*t - 0.3*(q-p[mate].p).norm();
                    if (value > best.score) best = {kick,{t,q},value};
                    break;
                }
            }
        }
        return best;
    }

public:
    using possession::Policy::Policy;

    Action act(const Obs& o) {
        auto a = possession::Policy::act(o);
        const int i = o.idx;
        if (p[2].cd == c.kick_cooldown || p[3].cd == c.kick_cooldown || o.t == opening) lastKicker = -1;
        else if (p[0].cd == c.kick_cooldown || p[1].cd == c.kick_cooldown) {
            lastKicker = p[0].cd == c.kick_cooldown ? 0 : 1;
            lastKick = o.t-1;
            lastKickY = oldY;
        }
        oldY = ball.y;

        if (phase != OpenPlay || o.t <= opening + 8 || ready(2) || ready(3)) {
            receiver = -1;
            return a;
        }
        const auto steer = [&](V v) { a.ax = std::llround(v.x); a.ay = std::llround(v.y); };
        const int passer = ready(0) ? 0 : ready(1) ? 1 : -1;
        const bool isReception = passer >= 0 && lastKicker == 1 - passer && o.t - lastKick <= 32 &&
                                 std::abs(ball.y - lastKickY) > .31*c.h;
        if (passer >= 0) {
            receiver = -1;
            if (isReception && ball.x >= .43*c.w && ball.x <= .65*c.w) {
                if (i == passer && (a.kx || a.ky)) {
                    const V shot = bankShot(a, o.left);
                    a.kx = std::llround(shot.x);
                    a.ky = std::llround(shot.y);
                }
                return a;
            }
            if (o.my_score <= o.opp_score && ball.x >= .42*c.w && ball.x <= .62*c.w &&
                (ball.y-middle) * (p[1-passer].p.y-middle) < -.027*c.h*c.h) {
                const Switch pass = planSwitch(passer);
                if (pass.score > 180) {
                    receiver = 1 - passer;
                    receiveBy = o.t + pass.arrival.tick;
                    receiveAt = pass.arrival.point;
                    expected = kicked(pass.kick);
                    advance(expected);
                    if (i == passer && !clearDirectShot({double(a.kx),double(a.ky)})) {
                        a.kx = std::llround(pass.kick.x);
                        a.ky = std::llround(pass.kick.y);
                    }
                }
            }
            return a;
        }
        if (receiver >= 0 && o.t < receiveBy && ball.x == expected.x && ball.y == expected.y &&
            ball.vx == expected.vx && ball.vy == expected.vy) {
            if (i == receiver) steer(pursuit(i,{int(receiveBy-o.t),receiveAt}));
            advance(expected);
            return a;
        }
        receiver = -1;
        if (o.my_score <= o.opp_score && ball.x > .43*c.w && ball.x < .64*c.w && passReceiver < 0) {
            possession::Meet arrival[4];
            int goal;
            V cross;
            freeRace(arrival,goal,cross);
            if (goal >= 0 && arrival[1-i].tick+3 < std::min({arrival[i].tick,arrival[2].tick,arrival[3].tick})) {
                const double flank = ball.y < middle ? 1. : -1.;
                steer(station(i,{.54*c.w,middle+flank*.32*c.h}));
            }
        }
        return a;
    }
};
}

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    soccer::Config c;
    soccer::Obs o;
    std::string magic;
    int version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> c.w >> c.h >> c.goal >> c.chamfer >> c.rp >> c.rb
          >> c.acc_max >> c.pf_n >> c.pf_d >> c.bf_n >> c.bf_d >> c.kick_max >> c.kick_reach
          >> c.kick_cooldown >> c.e_wall_n >> c.e_wall_d >> c.e_ball_n >> c.e_ball_d >> c.e_pp_n >> c.e_pp_d
          >> c.steps >> c.stall >> c.msg_max >> o.idx >> stepMs >> firstMs)) return 0;
    WideBank bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& p : o.pl) if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const auto a = bot.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
}
