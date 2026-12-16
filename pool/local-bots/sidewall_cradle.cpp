// Sidewall cradle and late release for sparring. The pinned v16 handles
// ordinary play before an entry is available and after either side breaks it.
#define main sidewall_base_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace {

using possession::V;
using soccer::Action;
using soccer::BallPt;
using soccer::Config;
using soccer::Obs;
using soccer::i64;

class SidewallCradle {
    enum class Phase { Open, Entry, Cradle, Shot };
    possession::Policy base;
    Phase phase = Phase::Open;
    i64 entered = 0;
    i64 lastKick = 0;
    i64 blockedUntil = -1;
    i64 matchScore = -1;
    i64 opponentScore = -1;
    int wallSide = -1;
    int tip = 0;
    double latchX = 0;
    bool observedRestart = false;
    std::vector<BallPt> flight;
    possession::Ball expectedShot{};

    const Config& rules() const { return base.c; }

    double edgeY(double y) const { return wallSide < 0 ? y : rules().h - y; }
    double wallY(double edge) const { return wallSide < 0 ? edge : rules().h - edge; }
    double offset() const { return rules().rp + 10.; }

    bool pressure() const { return base.ready(2) || base.ready(3); }

    bool wallShape() const {
        const auto& p = base.p;
        const auto ball = base.ball.point();
        const double spread = std::abs(p[0].p.x - p[1].p.x);
        return edgeY(ball.y) <= rules().rb + 75 && spread >= 2 * rules().rp - 5 &&
            spread <= 2 * rules().rp + 160 && edgeY(p[0].p.y) <= rules().rp + 125 &&
            edgeY(p[1].p.y) <= rules().rp + 125 && (p[0].p.x - ball.x) * (p[1].p.x - ball.x) < 0;
    }

    double flightDistance(int ticks) const {
        double total = 0, step = 1;
        for (int t = 0; t < ticks; ++t) {
            total += step;
            step *= double(rules().bf_n) / rules().bf_d;
        }
        return total;
    }

    V approach(int seat, V spot, double speed = 340) const {
        const auto& p = base.p[seat];
        V target = (spot - p.p) * 0.23;
        if (target.norm() > speed) target = target.scaled(speed);
        return target - p.v;
    }

    Action output(V drive, V shot = {}) const {
        const Config& c = rules();
        Action action{std::llround(drive.x), std::llround(drive.y),
                      std::llround(shot.x), std::llround(shot.y), 0};
        soccer::clamp_len(action.ax, action.ay, c.acc_max);
        soccer::clamp_len(action.kx, action.ky, c.kick_max);
        return action;
    }

    bool beginEntry(i64 tick, bool placed, bool leading, int kicker, V& launch) {
        const Config& c = rules();
        const auto& p = base.p;
        const V point = base.ball.point();
        if (kicker < 0 || pressure() || point.x < c.chamfer + 1450 ||
            point.x > c.w - c.chamfer - 1300 || (!placed && !leading))
            return false;
        double best = 0;
        for (const int side : {-1, 1}) {
            const double targetY = side < 0 ? c.rb : c.h - c.rb;
            const double targetX = placed ? 0.29 * c.w : std::clamp(point.x - 500., 0.23 * c.w, 0.70 * c.w);
            const double distance = std::abs(targetY - point.y);
            const int ticks = std::clamp(int(distance / 155.), 7, 26);
            const V target{targetX, targetY};
            const V kick = (target - point) * (1 / flightDistance(ticks));
            if (kick.norm() > 0.90 * c.kick_max) continue;
            const double enemy = std::min((p[2].p - target).norm(), (p[3].p - target).norm());
            const double friendly = (p[0].p - target).norm() + (p[1].p - target).norm();
            const double utility = enemy - 0.26 * friendly - 250.;
            if (utility > best) {
                best = utility;
                wallSide = side;
                latchX = targetX;
                launch = kick;
            }
        }
        if (best == 0) return false;
        entered = tick;
        phase = Phase::Entry;
        tip = p[0].p.x >= p[1].p.x ? 0 : 1;
        return true;
    }

    V entryMove(int seat, V kick) {
        const Config& c = rules();
        const auto ball = base.ball;
        soccer::predict_ball(c, ball.x, ball.y,
                             kick.norm2() ? std::llround(kick.x) : ball.vx,
                             kick.norm2() ? std::llround(kick.y) : ball.vy,
                             25, flight);
        const double sign = seat == tip ? 1. : -1.;
        double best = 1e9;
        V target{latchX + sign * offset(), wallY(c.rp + 4.)};
        for (std::size_t i = 0; i < flight.size(); ++i) {
            const auto& b = flight[i];
            const double edge = edgeY(b.y);
            if (edge > c.rp + 620 || b.x < c.chamfer + 680 || b.x > c.w - c.chamfer - 680)
                continue;
            const double cost = std::abs(b.x - latchX) * 0.43 + 1.32 * std::abs(edge - c.rb) + 15 * i;
            if (cost < best) {
                best = cost;
                target.x = b.x + sign * offset();
            }
        }
        if (edgeY(ball.y) <= c.rp + 310)
            target.x = std::clamp(ball.x + 0.85 * ball.vx + sign * offset(), 1750., c.w - 1750.);
        return approach(seat, target);
    }

    V carryMove(int seat, bool leading) const {
        const Config& c = rules();
        const auto& me = base.p[seat];
        const auto& ball = base.ball;
        const double sign = seat == tip ? 1. : -1.;
        const double positionError = ball.x + sign * offset() - me.p.x;
        const int foe = (base.p[2].p - ball.point()).norm2() < (base.p[3].p - ball.point()).norm2() ? 2 : 3;
        const V worry = base.p[foe].p - ball.point();
        const double enemyDistance = worry.norm();
        const bool squeezed = leading && enemyDistance < 1300 && std::abs(worry.x) >= 380;
        const double holdSpeed = squeezed ? (worry.x > 0 ? -30 : 30) : 0;
        const double boundarySpeed = 0.15 * (std::clamp(double(ball.x), 2300., c.w - 2220.) - ball.x);
        // The rear player adds enough forward pressure to move the ball, while
        // the front player holds the pocket one player-diameter ahead of it.
        const double march = leading ? holdSpeed : std::clamp((0.805 * c.w - ball.x) * 0.18, -31., 32.);
        const double targetVelocity = std::clamp(0.19 * positionError + 0.38 * ball.vx +
                                                 march + boundarySpeed, -135., 135.);
        return {targetVelocity - me.v.x, 0.38 * (wallY(c.rp + 4.) - me.p.y) - me.v.y};
    }

    // Scan direct and chamfer-bank releases while both players still clamp the wall.
    V lateShot(i64 left) const {
        const Config& c = rules();
        const int horizon = std::min<i64>(19, left - 1);
        V bestKick;
        double best = -1e9;
        for (int angle = -178; angle <= 178; angle += 2) {
            const double radians = angle * 0.017453292519943295;
            const double vx = c.kick_max * std::cos(radians);
            const double vy = c.kick_max * std::sin(radians) * -wallSide;
            if (vx < 0 && std::abs(vy) > 240) continue;
            possession::Ball ball{base.ball.x, base.ball.y, std::llround(vx), std::llround(vy)};
            double margin = 1200;
            for (int t = 1; t <= horizon; ++t) {
                const int goal = base.advance(ball);
                for (int i : {2, 3}) {
                    const double radius = goal || base.p[i].cd > t ? c.rp + c.rb : c.kick_reach;
                    const V assumed = base.disks[i][t].center;
                    const V center{std::clamp(assumed.x, double(c.rp), double(c.w - c.rp)),
                                   std::clamp(assumed.y, double(c.rp), double(c.h - c.rp))};
                    const double threat = radius + 0.58 * base.run[std::max(0, t - 2)];
                    margin = std::min(margin, (ball.point() - center).norm() - threat);
                }
                if (t == 1)
                    for (int i : {0, 1})
                        margin = std::min(margin, (ball.point() - base.disks[i][t].center).norm() - c.rp - c.rb);
                if (goal) {
                    const double value = margin - 8. * t;
                    if (goal > 0 && value > best) {
                        best = value;
                        bestKick = {vx, vy};
                    }
                    break;
                }
            }
        }
        // When time allows, wait for a wider shot rather than opening the cradle
        // on a route the keeper can likely save.
        return left > 13 && best < 0 ? V{} : bestKick;
    }


public:
    explicit SidewallCradle(const Config& config) : base(config) { flight.reserve(25); }

    Action act(const Obs& o) {
        const Config& c = rules();
        const Action standard = base.act(o);
        const bool leading = o.my_score > o.opp_score;
        const bool tied = o.my_score == o.opp_score;
        const bool placed = o.bx == c.w / 2 && o.bvx == 0 && o.bvy == 0 &&
            base.p[0].v.norm2() + base.p[1].v.norm2() + base.p[2].v.norm2() + base.p[3].v.norm2() == 0;
        if (o.my_score != matchScore || o.opp_score != opponentScore || (placed && !observedRestart)) {
            matchScore = o.my_score;
            opponentScore = o.opp_score;
            lastKick = o.t;
            blockedUntil = -1;
            phase = Phase::Open;
        }
        observedRestart = placed;
        for (const auto& p : base.p)
            if (p.cd == c.kick_cooldown)
                lastKick = o.t - 1;
        const bool foil = std::min((base.p[2].p - base.ball.point()).norm(),
                                   (base.p[3].p - base.ball.point()).norm()) < c.kick_reach + 25;
        const bool routed = o.t > entered && (base.p[2].cd == c.kick_cooldown ||
                                              base.p[3].cd == c.kick_cooldown);
        if ((!leading && !tied) || (phase != Phase::Open && (pressure() || (routed && foil)))) {
            blockedUntil = o.t + 90;
            phase = Phase::Open;
            return standard;
        }
        if (phase == Phase::Shot) {
            const auto& ball = base.ball;
            if (ball.x == expectedShot.x && ball.y == expectedShot.y &&
                ball.vx == expectedShot.vx && ball.vy == expectedShot.vy) {
                base.advance(expectedShot);
                return {standard.ax, standard.ay, 0, 0, standard.msg};
            }
            phase = Phase::Open;
        }

        const int kicker = base.ready(1 - tip) ? 1 - tip : (base.ready(tip) ? tip : -1);
        V launch;
        if (phase == Phase::Open && o.t >= blockedUntil) {
            wallSide = o.by < c.h / 2 ? -1 : 1;
            if (leading && wallShape()) {
                tip = base.p[0].p.x >= base.p[1].p.x ? 0 : 1;
                entered = o.t;
                phase = Phase::Cradle;
            } else if ((leading && o.left > 90 && (!foil || placed)) || (tied && o.t == 0 && placed)) {
                const int opener = base.ready(0) ? 0 : (base.ready(1) ? 1 : -1);
                if (beginEntry(o.t, placed, leading, opener, launch))
                    return output(entryMove(o.idx, launch), o.idx == opener ? launch : V{});
            }
        }
        if (phase == Phase::Open) return standard;
        if (phase == Phase::Entry) {
            if (wallShape()) phase = Phase::Cradle;
            else if (o.t - entered > 63 || (routed && edgeY(o.by) > c.rp + 700)) {
                phase = Phase::Open;
                blockedUntil = o.t + 135;
                return standard;
            } else {
                V tap;
                if (kicker >= 0 && !foil && edgeY(o.by) <= c.rp + 610 && o.t - entered >= 11 &&
                    o.t - lastKick >= c.kick_cooldown + 2 && edgeY(o.by) > c.rb + 80) {
                    const double dragX = (latchX - o.bx) / 11.;
                    tap = {std::clamp(dragX, -60., 60.), wallSide * (edgeY(o.by) - c.rb) / 8.};
                }
                return output(entryMove(o.idx, tap), o.idx == kicker ? tap : V{});
            }
        }
        if (edgeY(o.by) > c.rp + 305 || o.bx < c.chamfer + 550 ||
            o.bx > c.w - c.chamfer - 550 || std::abs(base.p[0].p.x - base.p[1].p.x) > 1360.) {
            phase = Phase::Open;
            blockedUntil = o.t + 135;
            return standard;
        }
        V tap;
        if (tied && kicker >= 0 && o.left <= 22 && o.left >= 6 && o.bx >= c.w * 0.72) {
            tap = lateShot(o.left);
            if (tap.norm2()) {
                phase = Phase::Shot;
                blockedUntil = c.steps;
                const auto kick = output({}, tap);
                expectedShot = {base.ball.x, base.ball.y, kick.kx, kick.ky};
                base.advance(expectedShot);
                return output(carryMove(o.idx, false), o.idx == kicker ? tap : V{});
            }
        }
        if (kicker >= 0 && c.stall > 0 && o.t - lastKick >= std::max<i64>(1, c.stall - 90))
            tap = {0, double(wallSide * 26)};
        return output(carryMove(o.idx, leading), o.idx == kicker ? tap : V{});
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
    SidewallCradle bot(c);
    while (std::cin >> o.t >> o.left >> o.my_score >> o.opp_score >> o.mate_msg
           >> o.bx >> o.by >> o.bvx >> o.bvy) {
        for (auto& p : o.pl)
            if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const auto a = bot.act(o);
        std::cout << a.ax << ' ' << a.ay << ' ' << a.kx << ' ' << a.ky << ' ' << a.msg << '\n' << std::flush;
    }
}
