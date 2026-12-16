// Local siege opponent: bank the ball back to the same player to move a deep
// defense sideways, then take the open near post on the next touch.
#define main wall_yoyo_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {
using possession::Ball;
using possession::Meet;
using possession::V;
using soccer::Action;
using soccer::Obs;
using soccer::i64;

class WallYoyo : public possession::Policy {
    int siegeTicks = 0;
    int runner = -1;
    i64 deadline = -1;
    Ball predicted{};
    Meet receive{};

    possession::Choice bounce(int k) const {
        const double side = ball.y < middle ? -1. : 1.;
        const double boundary = side < 0 ? c.rb : c.h - c.rb;
        possession::Choice best;
        for (int drift : {-88, -42, 0, 42, 88}) {
            Ball path = ball;
            path.vx = drift;
            path.vy = std::llround(side * std::sqrt(c.kick_max*c.kick_max - drift*drift));
            soccer::clamp_len(path.vx,path.vy,c.kick_max);
            const V kick{double(path.vx), double(path.vy)};
            bool rebounded = false;
            double room = 1800;
            for (int t = 1; t <= 20; ++t) {
                const i64 oldVy = path.vy;
                if (advance(path)) break;
                if (oldVy * path.vy < 0) {
                    if (rebounded || path.y != boundary) break;
                    rebounded = true;
                }
                const V q = path.point();
                for (int j : {2, 3}) {
                    room = std::min(room, (q-disks[j][t].center).norm()-c.kick_reach
                                       -0.78*run[std::max(0,t-2)]);
                }
                if (room < 60 || (t <= 2 && (q-disks[k][t].center).norm()<c.rp+c.rb)) break;
                if (!rebounded || t < c.kick_cooldown+1 || gap(k,q,t)>-85 ||
                    q.x < .80*c.w || q.x > .91*c.w || std::abs(q.y-middle)<.55*c.goal) continue;
                const double lateralGain = std::abs(ball.y-middle)-std::abs(q.y-middle);
                const double value = room + 0.35*lateralGain - 17*t;
                if (value > best.value) best = {value,kick,{t,q},k};
            }
        }
        return best;
    }

public:
    using possession::Policy::Policy;

    Action act(const Obs& o) {
        auto a = possession::Policy::act(o);
        const int i = o.idx;
        const bool wing = ball.x >= .80*c.w && ball.x <= .91*c.w &&
                          std::abs(ball.y-middle) > .59*c.goal && std::abs(ball.y-middle) < .45*c.h;
        const bool deep = std::min(p[2].p.x,p[3].p.x)>.79*c.w;
        siegeTicks = wing && deep ? std::min(80,siegeTicks+1) : 0;
        const auto steer = [&](V v) { a.ax = std::llround(v.x); a.ay = std::llround(v.y); };
        const int k = ready(0) ? 0 : ready(1) ? 1 : -1;
        const bool returning = runner >= 0 && o.t <= deadline && ball.x == predicted.x && ball.y == predicted.y &&
                               ball.vx == predicted.vx && ball.vy == predicted.vy && !ready(2) && !ready(3);
        if (returning) {
            if (k == runner) {
                runner = -1;
                return a;
            }
            if (k < 0 && o.t < deadline) {
                if (i == runner) steer(pursuit(i,{int(deadline-o.t),receive.point}));
                else {
                    const double far = ball.y < middle ? 1. : -1.;
                    steer(station(i,{.95*c.w,middle+far*.36*c.goal}));
                }
                advance(predicted);
                return a;
            }
        }
        runner = -1;
        if (k < 0 || !wing || !deep || siegeTicks < 7 || o.left < 24 ||
            o.my_score > o.opp_score || ready(2) || ready(3)) return a;

        const auto shot = bounce(k);
        if (shot.receiver < 0 || shot.value < 25) return a;
        runner = k;
        receive = shot.meet;
        deadline = o.t + receive.tick;
        predicted = {ball.x,ball.y,std::llround(shot.kick.x),std::llround(shot.kick.y)};
        advance(predicted);
        if (i == k) {
            if (clearDirectShot({double(a.kx),double(a.ky)})) return a;
            a.kx = std::llround(shot.kick.x);
            a.ky = std::llround(shot.kick.y);
            steer(pursuit(i,receive));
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
    WallYoyo bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& p : o.pl) if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const auto a = bot.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
}
