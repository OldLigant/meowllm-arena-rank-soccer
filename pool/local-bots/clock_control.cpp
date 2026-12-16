// A standalone sparring bot. In a lead, prefer playable switches and carries
// through open space to speculative shots. Both seats reconstruct the same plan.
#include "soccer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string>

namespace {

using soccer::Action;
using soccer::Config;
using soccer::Obs;
using soccer::i64;

struct Vec {
    double x = 0;
    double y = 0;

    Vec operator+(Vec b) const { return {x + b.x, y + b.y}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y}; }
    Vec operator*(double k) const { return {x * k, y * k}; }
    double norm() const { return std::sqrt(x * x + y * y); }
    Vec limited(double limit) const {
        const double length = norm();
        return length > limit ? *this * (limit / length) : *this;
    }
    Vec scaled(double size) const { return *this * (size / std::max(1., norm())); }
};

struct Player {
    Vec at;
    Vec velocity;
    i64 cooldown;
};

struct Ball {
    i64 x, y, vx, vy;
    Vec at() const { return {double(x), double(y)}; }
};

constexpr int horizon = 44;
struct Reception {
    int tick;
    Vec at;
};

struct Kick {
    Vec speed;
    double score = -100;
    int receiver = -1;
    Reception meet{};
};

class ClockControl {
    const Config c;
    soccer::Wall walls[8];
    const int wallCount;
    std::array<Vec, 24> compass{};
    std::array<double, horizon + 1> drift{}, reach{};
    std::array<std::array<Vec, horizon + 1>, 4> coast{};
    std::array<Player, 4> players{};
    Ball ball{};
    int runner = -1;
    i64 arrival = -1;
    Vec receivingSpot;
    Ball expected{};

    double mid() const { return 0.5 * c.h; }

    int advance(Ball& b) const {
        b.x += b.vx;
        b.y += b.vy;
        if (b.y >= c.gy0() && b.y <= c.gy1()) {
            if (b.x < 0) return -1;
            if (b.x > c.w) return 1;
        }
        if (b.x < c.chamfer + 2 * c.rb || b.x > c.w - c.chamfer - 2 * c.rb ||
            b.y < c.rb || b.y > c.h - c.rb)
            soccer::wall_collide(walls, wallCount, c.gy0(), c.gy1(), true, c.rb,
                                 c.e_wall_n, c.e_wall_d, b.x, b.y, b.vx, b.vy);
        b.vx = b.vx * c.bf_n / c.bf_d;
        b.vy = b.vy * c.bf_n / c.bf_d;
        return 0;
    }

    static i64 rounded(double x) { return std::llround(x); }

    Ball launch(Vec v) const {
        Ball b{ball.x, ball.y, rounded(v.x), rounded(v.y)};
        soccer::clamp_len(b.vx, b.vy, c.kick_max);
        return b;
    }

    double gap(int seat, Vec point, int tick, int delay = 0, double radius = -1.) const {
        if (radius < 0)
            radius = players[seat].cooldown > tick ? c.rp + c.rb : c.kick_reach;
        return (point - coast[seat][tick]).norm() - reach[std::max(0, tick - delay)] - radius;
    }

    bool ready(int seat) const {
        return players[seat].cooldown == 0 && (players[seat].at - ball.at()).norm() <= c.kick_reach;
    }

    void observe(const Obs& obs) {
        ball = {obs.bx, obs.by, obs.bvx, obs.bvy};
        for (int i = 0; i < 4; ++i) {
            const auto& p = obs.pl[i < 2 ? i ^ obs.idx : i];
            players[i] = {{double(p.x), double(p.y)}, {double(p.vx), double(p.vy)}, p.cd};
            for (int tick = 0; tick <= horizon; ++tick)
                coast[i][tick] = players[i].at + players[i].velocity * drift[tick];
        }
    }

    std::array<Reception, 4> forecast(int& goal, Vec& goalPoint) const {
        Ball current = ball;
        std::array<Reception, 4> touches;
        touches.fill({horizon, ball.at()});
        for (int tick = 0; tick <= horizon; ++tick) {
            if (tick) goal = advance(current);
            const Vec point = current.at();
            for (int i = 0; i < 4; ++i) {
                if (touches[i].tick == horizon) {
                    touches[i].at = point;
                    if (players[i].cooldown <= tick && gap(i, point, tick) <= -8)
                        touches[i].tick = tick;
                }
            }
            if (goal) {
                goalPoint = point;
                break;
            }
        }
        return touches;
    }

    Vec move(int seat, Vec target) const {
        const Vec error = target - players[seat].at;
        const Vec desired = (error * 0.23).limited(3.4 * c.acc_max + 190.);
        return (desired - players[seat].velocity).limited(c.acc_max);
    }

    Vec meet(int seat, Reception reception) const {
        // Aim with momentum only as far ahead as the interception allows.
        if (reception.tick <= 2 && (reception.at - players[seat].at).norm() < c.kick_reach)
            return move(seat, reception.at);
        const int tick = std::max(2, reception.tick);
        return (reception.at - coast[seat][tick]).scaled(c.acc_max);
    }

    Vec outlet(Vec from, bool closing) const {
        Vec best{};
        double bestScore = -1e9;
        const double forward = closing ? -650 : 2050;
        for (double lane : {0.18, 0.38, 0.62, 0.82}) {
            const Vec target{std::clamp(from.x + forward, 0.28 * c.w, 0.81 * c.w), lane * c.h};
            const double spacing = std::abs(target.y - from.y);
            const double open = std::min((target - players[2].at).norm(), (target - players[3].at).norm());
            const double score = std::min(3100., spacing) + 0.85 * open - 0.25 * std::max(0., spacing - 4200.);
            if (score > bestScore) {
                bestScore = score;
                best = target;
            }
        }
        return best;
    }

    Vec defensivePoint(Vec from, bool closing) const {
        const double depth = std::clamp(from.x * (closing ? 0.18 : 0.25), 580., closing ? 1640. : 2370.);
        const double line = mid() + (from.y - mid()) * std::min(0.94, depth / std::max(1., from.x));
        return {depth, std::clamp(line, c.gy0() - 320., c.gy1() + 320.)};
    }

    double clearSpace(Vec point, int tick) const {
        return std::min(gap(2, point, tick, 2), gap(3, point, tick, 2));
    }

    void evaluate(int kicker, Vec requested, bool closing, Kick& best) const {
        Ball path = launch(requested);
        const Vec speed{double(path.vx), double(path.vy)};
        if (speed.norm() == 0) return;
        double margin = 4000;
        for (int tick = 1; tick <= 34; ++tick) {
            const int goal = advance(path);
            const Vec point = path.at();
            if (tick == 1) {
                // Do not treat an immediate rebound off either teammate as an open pass.
                const double contact = c.rp + c.rb - 40;
                if (gap(0, point, 1, 1, contact) < 0 || gap(1, point, 1, 1, contact) < 0)
                    return;
            }
            margin = std::min(margin, clearSpace(point, tick));
            if (goal) {
                if (goal > 0) {
                    const double quality = std::clamp(0.55 + margin / 750., 0., 1.);
                    const double score = (closing ? 2.25 : 3.3) * quality - 0.012 * tick;
                    if (score > best.score)
                        best = {speed, score};
                }
                return;
            }
            for (int receiver = 0; receiver < 2; ++receiver) {
                // The launching seat cannot touch for the following five steps.
                if ((receiver == kicker && tick <= c.kick_cooldown) ||
                    players[receiver].cooldown > tick || gap(receiver, point, tick, 1) >= -65)
                    continue;
                if (clearSpace(point, tick) < 100) continue;
                const double safe = std::clamp(margin / 1100., -0.7, 1.);
                const double headroom = std::clamp(clearSpace(point, tick) / 2250., 0., 1.);
                const double edge = std::min(point.y, c.h - point.y);
                const double central = std::min(1., edge / (0.19 * c.h));
                const double forward = (point.x - ball.x) / c.w;
                const double lateral = std::abs(point.y - ball.y) / c.h;
                const double goalSide = std::max(0., 0.32 - point.x / c.w);
                const double wait = std::min(18, tick) * 0.012;
                double score;
                if (closing) {
                    score = 0.57 + 0.74 * safe + 0.62 * headroom + 0.47 * lateral + wait +
                            0.15 * central - 2.7 * goalSide + 0.10 * forward;
                    if (receiver != kicker) score += 0.19;
                } else {
                    score = 0.33 + 0.55 * safe + 0.30 * headroom + 2.15 * forward +
                            0.22 * central - 2.4 * goalSide - wait;
                    if (receiver != kicker) score += 0.04;
                }
                if (score > best.score)
                    best = {speed, score, receiver, {tick, point}};
            }
            if (margin < -625) return;
        }
    }

    Kick choose(int kicker, bool closing) const {
        Kick best;
        const Vec point = ball.at();
        // Use actual discrete goal crossings when comparing direct and off-wall shots.
        double travel = 0;
        double step = c.kick_max;
        for (int tick = 1; tick <= 34; ++tick) {
            travel += step;
            step *= double(c.bf_n) / c.bf_d;
            if (travel < c.w - point.x) continue;
            for (double fraction : {0.025, 0.13, 0.27, 0.50, 0.73, 0.87, 0.975}) {
                const double dy = c.gy0() + fraction * c.goal - point.y;
                if (std::abs(dy) < travel) {
                    const double sy = c.kick_max * dy / travel;
                    const double sx = std::sqrt(c.kick_max * c.kick_max - sy * sy);
                    evaluate(kicker, {sx, sy}, closing, best);
                }
            }
            if (travel > c.w - point.x + c.kick_max) break;
        }
        if (!closing && best.score > 2.82) return best;

        const Player& teammate = players[1 - kicker];
        for (int tick : {6, 10, 14, 20}) {
            const Vec target = teammate.at + teammate.velocity *
                std::min(6., drift[tick]) + Vec{closing ? 0. : tick * 45., 0.};
            double totalTravel = 0;
            double factor = 1;
            for (int i = 0; i < tick; ++i) {
                totalTravel += factor;
                factor *= double(c.bf_n) / c.bf_d;
            }
            for (double offset : {-275., 0., 275.})
                evaluate(kicker, ((target + Vec{0., offset} - point) * (1. / totalTravel)).limited(c.kick_max),
                         closing, best);
        }
        for (Vec direction : compass) {
            for (double power : {0.19, 0.31, 0.47, 0.66, 0.85, 1.})
                evaluate(kicker, direction * (power * c.kick_max), closing, best);
        }
        if (best.score > 0.36) return best;

        // Under immediate pressure clear toward the flank with more room.
        const Vec upper{double(c.w), 0.13 * c.h};
        const Vec lower{double(c.w), 0.87 * c.h};
        const Vec option = clearSpace((upper + point) * 0.5, 4) >
                           clearSpace((lower + point) * 0.5, 4) ? upper : lower;
        return {(option - point).scaled(c.kick_max)};
    }

public:
    explicit ClockControl(const Config& config) : c(config), wallCount(soccer::make_walls(c, walls)) {
        const double friction = double(c.pf_n) / c.pf_d;
        for (int tick = 1; tick <= horizon; ++tick) {
            drift[tick] = 1 + friction * drift[tick - 1];
            reach[tick] = reach[tick - 1] + (c.acc_max - 1.) * drift[tick];
        }
        for (std::size_t i = 0; i < compass.size(); ++i) {
            const double angle = 6.283185307179586 * i / compass.size();
            compass[i] = {std::cos(angle), std::sin(angle)};
        }
    }

    Action play(const Obs& obs) {
        observe(obs);
        const int seat = obs.idx;
        const bool closing = obs.my_score > obs.opp_score;
        int goal = 0;
        Vec goalPoint;
        const auto race = forecast(goal, goalPoint);
        const int leadRunner = race[0].tick <= race[1].tick ? 0 : 1;
        const int opponent = race[2].tick <= race[3].tick ? 2 : 3;
        const int keeper = players[0].at.x < players[1].at.x - 220 ? 0 : 1;
        const Vec threat = race[opponent].at;

        if (obs.t > arrival || (ball.at() - expected.at()).norm() > 40 ||
            std::abs(ball.vx - expected.vx) + std::abs(ball.vy - expected.vy) > 32 ||
            race[opponent].tick + 1 < race[runner >= 0 ? runner : leadRunner].tick)
            runner = -1;

        const int kicker = ready(leadRunner) ? leadRunner : (ready(1 - leadRunner) ? 1 - leadRunner : -1);
        Vec acceleration, speed;
        if (kicker >= 0) {
            runner = -1;
            const Kick plan = choose(kicker, closing && !ready(2) && !ready(3));
            if (plan.receiver >= 0) {
                runner = plan.receiver;
                arrival = obs.t + plan.meet.tick;
                receivingSpot = plan.meet.at;
                expected = launch(plan.speed);
                advance(expected);
            }
            if (seat == kicker) speed = plan.speed;
            if (seat == runner)
                acceleration = meet(seat, plan.meet);
            else if (seat == kicker)
                acceleration = move(seat, ball.at() + Vec{450., 0.});
            else
                acceleration = move(seat, outlet(ball.at(), closing));
        } else if (goal < 0) {
            if (race[seat].tick < horizon)
                acceleration = meet(seat, race[seat]);
            else
                acceleration = move(seat, {double(c.rp), goalPoint.y});
        } else if (runner >= 0) {
            if (seat == runner)
                acceleration = meet(seat, {int(arrival - obs.t), receivingSpot});
            else
                acceleration = move(seat, outlet(receivingSpot, closing));
            advance(expected);
        } else if (race[leadRunner].tick + 1 < race[opponent].tick) {
            if (seat == leadRunner)
                acceleration = meet(seat, race[seat]);
            else
                acceleration = move(seat, outlet(race[leadRunner].at, closing));
        } else if (seat == keeper && !(threat.x < 0.19 * c.w && seat == leadRunner &&
                                      race[seat].tick <= race[opponent].tick + 1)) {
            acceleration = move(seat, defensivePoint(threat, closing));
        } else if (race[opponent].tick + 2 < race[seat].tick) {
            // Approach from the goal side so the carrier cannot shoot through the press.
            const Vec lane = (Vec{0, mid()} - threat).scaled(610.);
            acceleration = move(seat, threat + lane);
        } else {
            acceleration = meet(seat, race[seat]);
        }
        return {rounded(acceleration.x), rounded(acceleration.y), rounded(speed.x), rounded(speed.y), 0};
    }
};

}  // namespace

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    Config c;
    Obs obs;
    std::string magic;
    int version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> c.w >> c.h >> c.goal >> c.chamfer >> c.rp >> c.rb
          >> c.acc_max >> c.pf_n >> c.pf_d >> c.bf_n >> c.bf_d >> c.kick_max >> c.kick_reach
          >> c.kick_cooldown >> c.e_wall_n >> c.e_wall_d >> c.e_ball_n >> c.e_ball_d >> c.e_pp_n
          >> c.e_pp_d >> c.steps >> c.stall >> c.msg_max >> obs.idx >> stepMs >> firstMs))
        return 0;

    ClockControl policy(c);
    while (std::cin >> obs.t >> obs.left >> obs.my_score >> obs.opp_score >> obs.mate_msg
           >> obs.bx >> obs.by >> obs.bvx >> obs.bvy) {
        for (auto& p : obs.pl)
            if (!(std::cin >> p.x >> p.y >> p.vx >> p.vy >> p.cd)) return 0;
        const Action action = policy.play(obs);
        std::cout << action.ax << ' ' << action.ay << ' ' << action.kx << ' ' << action.ky
                  << ' ' << action.msg << '\n' << std::flush;
    }
}
