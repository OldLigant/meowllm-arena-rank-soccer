// Local counterattack sparring variant. The pinned team supplies ordinary
// play; transition decisions below favor a fast shot and an early ball race.
#define main transition_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

using possession::V;
using soccer::Action;
using soccer::BallPt;
using soccer::Config;
using soccer::Obs;
using soccer::i64;

class TransitionPress {
public:
    explicit TransitionPress(const Config& config) : base(config) {
        path.reserve(34);
    }

    Action decide(const Obs& o) {
        Action action = base.act(o);
        const int i = o.idx;
        const int j = 1 - i;
        const bool openPlay = base.phase == possession::Policy::OpenPlay && o.t > base.opening + 1;

        if ((action.kx || action.ky) && openPlay && o.bx > base.c.w * 0.25) {
            const bool wingVacated = std::abs(base.p[3].v.y) >= 90 ||
                                     std::abs(base.p[3].p.y - base.middle) >= base.c.goal * 0.46;
            const bool runnersAdvanced = std::max(base.p[2].p.x, base.p[3].p.x) < o.bx + base.c.w * 0.24;
            if (wingVacated || runnersAdvanced) counterShot(o, action);
        }

        if (!(action.kx || action.ky) && openPlay && base.passReceiver < 0 &&
            o.bx >= base.c.w * 0.44 && o.bx <= base.c.w * 0.95 && o.bvx > 130 &&
            base.p[j].p.x < base.p[i].p.x - 900 && !base.ready(2) && !base.ready(3)) {
            pressureRun(i, o, action);
        }
        return action;
    }

private:
    possession::Policy base;
    std::vector<BallPt> path;

    double shotMargin(const Obs& o, i64 kx, i64 ky) {
        const auto& c = base.c;
        if (kx <= 0 || soccer::predict_ball(c, o.bx, o.by, kx, ky, 32, path) != 1 ||
            path.size() > size_t(o.left)) {
            return -100000;
        }
        double room = 1800;
        for (size_t s = 0; s < path.size(); ++s) {
            const int step = int(s) + 1;
            const V ball{double(path[s].x), double(path[s].y)};
            for (int p = 0; p < 4; ++p) {
                const auto& player = base.p[p];
                const double radius = (p >= 2 && player.cd <= step && s + 1 < path.size())
                    ? c.kick_reach : c.rp + c.rb;
                const bool wrongWay = (ball.y - player.p.y) * player.v.y < 0;
                const int turnDelay = wrongWay && std::abs(player.v.y) >= 100 ? 2 : 1;
                const double stride = p >= 2 ? 0.88 * base.run[std::max(0, step - turnDelay)] : 25.;
                const V position = base.disks[p][step].center;
                const double margin = (ball - position).norm() - stride - radius;
                room = std::min(room, margin);
            }
        }
        return room - 9 * double(path.size());
    }

    void counterShot(const Obs& o, Action& action) {
        const auto& c = base.c;
        // No first-touch override during a contested kick.
        if (base.ready(2) || base.ready(3)) return;
        double best = std::max(18., shotMargin(o, action.kx, action.ky) + 42.);
        const double decay = double(c.bf_n) / c.bf_d;
        for (int lane = 0; lane < 17; ++lane) {
            const double dy = c.gy0() + (0.01 + 0.98 * lane / 16.) * c.goal - o.by;
            const double dx = c.w - o.bx + 1.0;
            const double distance = std::hypot(dx, dy);
            double travel = c.kick_max;
            double speed = c.kick_max;
            while (travel < distance && speed > c.kick_max * 0.36) {
                speed *= decay;
                travel += speed;
            }
            if (travel < distance || std::abs(dy) >= travel) continue;
            const double uy = dy / travel;
            i64 kx = std::llround(c.kick_max * std::sqrt(1 - uy * uy));
            i64 ky = std::llround(c.kick_max * uy);
            soccer::clamp_len(kx, ky, c.kick_max);
            const double value = shotMargin(o, kx, ky);
            if (value > best) {
                best = value;
                action.kx = kx;
                action.ky = ky;
            }
        }
    }

    void pressureRun(int i, const Obs& o, Action& action) {
        const auto& c = base.c;
        const int goal = soccer::predict_ball(c, o.bx, o.by, o.bvx, o.bvy, 14, path);
        if (goal != 0) return;
        for (size_t s = 0; s < path.size(); ++s) {
            const int step = int(s) + 1;
            const V ball{double(path[s].x), double(path[s].y)};
            const double foe = std::min(base.gap(2, ball, step), base.gap(3, ball, step));
            if (foe > 0) continue;
            const double ours = base.gap(i, ball, step);
            if (step >= 3 && step >= base.p[i].cd && ours > -230 && ours < 480 &&
                base.gap(1 - i, ball, step) > 850 && ball.x > base.p[1 - i].p.x + 1000) {
                // Attack the interception point from its inside shoulder so a
                // rival who kicks first has to play around us to find goal.
                const V inside = V{-320, (base.middle - ball.y) * 0.10};
                const V run = base.pursuit(i, {step, ball + inside});
                action.ax = std::llround(run.x);
                action.ay = std::llround(run.y);
            }
            return;
        }
    }
};

}  // namespace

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
    TransitionPress bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& player : o.pl) {
            if (!(std::cin >> player.x >> player.y >> player.vx >> player.vy >> player.cd)) return 0;
        }
        const Action a = bot.decide(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
    return 0;
}
