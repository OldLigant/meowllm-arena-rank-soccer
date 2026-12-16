// meow soccer — v7: trajectory planner with second-touch lookahead
#include "soccer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace soccer;
using i64 = long long;

#ifndef HOLD_X
#define HOLD_X 7600.0
#endif
#ifndef HOLD_REL
#define HOLD_REL 0
#endif
#ifndef HOLD_BX
#define HOLD_BX 3600
#endif
#ifndef KEEPER_MAX
#define KEEPER_MAX 1800.0
#endif
#ifndef KEEPER_OUT
#define KEEPER_OUT 0.60
#endif
#ifndef KEEPER_FORM
#define KEEPER_FORM 1
#endif
#ifndef ND_KEEPER_A
#define ND_KEEPER_A 1900.0
#endif
#ifndef ND_KEEPER_B
#define ND_KEEPER_B 0.30
#endif
#ifndef PLAN_ND
#define PLAN_ND 72
#endif
#ifndef PLAN_PMAX
#define PLAN_PMAX 800.0
#endif
#ifndef POSS_BASE
#define POSS_BASE 24000.0
#endif
#ifndef GOAL_CERT
#define GOAL_CERT 120000.0
#endif
#ifndef GOAL_DECAY
#define GOAL_DECAY 2.0
#endif
// ---- r2 keeper 实验参数（默认 = 当前基准行为） ----
#ifndef KP_STANCE_MAX
#define KP_STANCE_MAX 1400.0
#endif
#ifndef KP_STANCE_B
#define KP_STANCE_B 0.45
#endif
#ifndef KP_CHASE_X
#define KP_CHASE_X 1500.0
#endif
#ifndef KP_FIRST
#define KP_FIRST 0
#endif
#ifndef KP_FIRST_M
#define KP_FIRST_M 1
#endif
#ifndef KP_INBOX_R
#define KP_INBOX_R 1700.0
#endif
#ifndef KP_SWEEP_R
#define KP_SWEEP_R 4600.0
#endif
#ifndef KP_SWEEP_X
#define KP_SWEEP_X 4200.0
#endif
#ifndef KP_THREAT_UNCAPPED
#define KP_THREAT_UNCAPPED 0
#endif
#ifndef KP_CHASE_MODE
#define KP_CHASE_MODE 0
#endif
#ifndef KP_YD_ON
#define KP_YD_ON 0
#endif
#ifndef KP_YD
#define KP_YD 3000.0
#endif
#ifndef KP_CTRL
#define KP_CTRL 1
#endif
#ifndef KP_TME_SWEEP
#define KP_TME_SWEEP 59
#endif
#ifndef KP_CHASE_X_SWEEP
#define KP_CHASE_X_SWEEP 1800.0
#endif
#ifndef KP_KICK_MIN
#define KP_KICK_MIN 0.0
#endif

static Config CFG;
static i64 W, H, GY0, GY1, RP, RB, ACC, KMAX, KREACH, CDMAX;
#ifdef DBG
int g_kicks = 0, g_shots = 0;
#endif
static int IDX = 0;
static double INERTIA[120];
static i64 RADIUS[120];

static void init_tables() {
    for (int n = 0; n < 120; ++n) {
        INERTIA[n] = 9.0 * (1.0 - std::pow(0.9, (double)n));
        RADIUS[n] = (i64)(400.0 * n - 3600.0 * (1.0 - std::pow(0.9, (double)n)));
    }
    RADIUS[0] = 0;
    INERTIA[0] = 0;
}
static inline i64 d2(i64 x1, i64 y1, i64 x2, i64 y2) { i64 dx = x1 - x2, dy = y1 - y2; return dx * dx + dy * dy; }
static inline i64 dist(i64 x1, i64 y1, i64 x2, i64 y2) { return isqrt(d2(x1, y1, x2, y2)); }
static inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct V2 { double x = 0, y = 0; };
struct PV { double x, y, vx, vy; int cd; };
struct State {
    i64 t, left, my, opp, msg, bx, by, bvx, bvy;
    PV pl[4];  // 0 me, 1 mate, 2/3 opp
};
struct Traj {
    std::vector<V2> p;  // p[0] = 当前, p[k] = k 步后
    int goal = 0;       // +1 进对方门, -1 进我方门
    int gstep = -1;     // 进球发生在第几步
};

static Traj build_traj(i64 bx, i64 by, i64 vx, i64 vy, int horizon) {
    std::vector<BallPt> tail;
    int g = predict_ball(CFG, bx, by, vx, vy, horizon, tail);
    Traj tr;
    tr.p.reserve(tail.size() + 2);
    tr.p.push_back(V2{(double)bx, (double)by});
    for (const auto& q : tail) tr.p.push_back(V2{(double)q.x, (double)q.y});
    tr.goal = g;
    if (g) {
        tr.gstep = (int)tr.p.size() - 1;
    } else {
        while ((int)tr.p.size() <= horizon) tr.p.push_back(tr.p.back());
    }
    return tr;
}
// 到达球路上第 n 点的最快步数（考虑当前速度惯性与加速度上限）
static int tau_of(const PV& p, const Traj& tr, int kmax, int minT = 0) {
    int start = std::max(0, minT);
    int hi = std::min(kmax, (int)tr.p.size() - 1);
    for (int n = start; n <= hi; ++n) {
        double dx = tr.p[n].x - p.x - p.vx * INERTIA[n];
        double dy = tr.p[n].y - p.y - p.vy * INERTIA[n];
        double lim = (double)RADIUS[n] + (double)KREACH;
        if (dx * dx + dy * dy <= lim * lim) return n;
    }
    return hi + 1000;
}
static double norm2(double x, double y) { return std::sqrt(x * x + y * y); }

// 一条球路的价值（从"我方"视角）
static double value_traj(const State& o, const Traj& tr, int kicker_cd) {
    const int T = (int)tr.p.size() - 1;
    const int lim = tr.goal ? tr.gstep + 1 : T;
    int t_me = tau_of(o.pl[0], tr, lim, std::max(0, kicker_cd));
    int t_mate = tau_of(o.pl[1], tr, lim, 0);
    int t_opp = std::min(tau_of(o.pl[2], tr, lim), tau_of(o.pl[3], tr, lim));
    int t_us = std::min(t_me, t_mate);
    if (tr.goal == 1) {
        // 对手能否在球过线前碰到
        if (t_opp >= tr.gstep) return GOAL_CERT - tr.gstep * 8.0;
        double p = std::exp(-GOAL_DECAY * (double)(tr.gstep - t_opp));
        const V2& q = tr.p[std::min(t_opp, T)];
        return p * (GOAL_CERT - tr.gstep * 8.0) + (1.0 - p) * (-18000.0 + q.x);
    }
    if (tr.goal == -1) {
        // 任何通向自家球门的球路都必须重罚；只是"我们可能追上"不能洗白
        if (t_us >= tr.gstep) return -140000.0;
        return -95000.0 + (double)t_us * 40.0;
    }
    if (t_us < t_opp) {
        const V2& q = tr.p[std::min(t_us, T)];
        return POSS_BASE + q.x * 1.0 + std::min(t_opp - t_us, 24) * 110.0 - t_us * 6.0;
    }
    const V2& q = tr.p[std::min(t_opp, T)];
    return -18000.0 + q.x * 0.9 - std::min(t_us - t_opp, 24) * 55.0;
}

// 第二脚：假设我们在 t_us 步后踢到球，枚举射门方向再评估
static double second_touch(const State& o, const Traj& tr, int t_us, double& best) {
    bool any = false;
    const V2 q = tr.p[std::min(t_us, (int)tr.p.size() - 1)];
    if (std::fabs(q.y - H * 0.5) > H * 0.75) return false;
    for (int i = 0; i <= 10; ++i) {
        double ay = (double)GY0 + 60.0 + ((double)(GY1 - GY0) - 120.0) * i / 10.0;
        for (int refl = 0; refl < 2; ++refl) {
            double ty = ay;
            if (refl) ty = (ay < H * 0.5) ? -ay : 2.0 * H - ay;
            double dx = (double)W + 150.0 - q.x, dy = ty - q.y;
            double dd = norm2(dx, dy);
            if (dd < 1) continue;
            i64 kx = (i64)llround(dx * (double)KMAX / dd), ky = (i64)llround(dy * (double)KMAX / dd);
            Traj t2 = build_traj((i64)llround(q.x), (i64)llround(q.y), kx, ky, 45);
            if (t2.goal != 1) continue;
            // 把两段拼起来：第一段到我方触球点，第二段从那里开始
            Traj joined;
            joined.p.assign(tr.p.begin(), tr.p.begin() + std::min(t_us + 1, (int)tr.p.size()));
            for (size_t k = 1; k < t2.p.size(); ++k) joined.p.push_back(t2.p[k]);
            joined.goal = 1;
            joined.gstep = (int)joined.p.size() - 1;
            double v = value_traj(o, joined, (int)CFG.kick_cooldown);
            if (!any || v > best) best = v;
            any = true;
        }
    }
    return any;
}

struct Decision { i64 ax = 0, ay = 0, kx = 0, ky = 0, msg = 0; };

static void steer(const PV& p, double tx, double ty, double tvx, double tvy, double maxv, Decision& d) {
    double dx = tx - p.x, dy = ty - p.y;
    double dd = norm2(dx, dy);
    double want = std::min(dd * 0.33, maxv);
    double wx = 0, wy = 0;
    if (dd > 1e-6) { wx = dx / dd * want; wy = dy / dd * want; }
    double ax = (wx + tvx - p.vx) * 0.55;
    double ay = (wy + tvy - p.vy) * 0.55;
    double m = norm2(ax, ay);
    if (m > (double)ACC) { ax *= (double)ACC / m; ay *= (double)ACC / m; }
    d.ax = (i64)llround(ax);
    d.ay = (i64)llround(ay);
}

static void choose_kick(const State& o, const Traj& base, Decision& d) {
    struct Cand { double v; i64 kx, ky; int t_us; };
    std::vector<Cand> pool;
    double best = -1e18;
    i64 bkx = 0, bky = 0;
    bool have = false;

    auto consider = [&](i64 kx, i64 ky, bool allow_second) {
        Traj tr = build_traj(o.bx, o.by, kx, ky, 42);
        double v = value_traj(o, tr, (int)CFG.kick_cooldown);
        int t_us = tau_of(o.pl[0], tr, (int)tr.p.size() - 1, (int)CFG.kick_cooldown);
        if (allow_second) pool.push_back({v, kx, ky, t_us});
        if (!have || v > best) { best = v; bkx = kx; bky = ky; have = true; }
    };
    // 1) 全方向 × 力度
    const int ND = PLAN_ND;
    const double powers[4] = {PLAN_PMAX, 620.0, 440.0, 280.0};
    for (double pw : powers) {
        if (IDX == 1 && pw < KP_KICK_MIN) continue;
        for (int i = 0; i < ND; ++i) {
            double a = 2.0 * M_PI * i / ND;
            consider((i64)llround(pw * std::cos(a)), (i64)llround(pw * std::sin(a)), true);
        }
    }
    // 2) 直接瞄门 + 撞墙反弹
    for (int i = 0; i <= 14; ++i) {
        double ay = (double)GY0 + 40.0 + ((double)(GY1 - GY0) - 80.0) * i / 14.0;
        for (int refl = 0; refl < 2; ++refl) {
            double ty = ay;
            if (refl) ty = (ay < H * 0.5) ? -ay : 2.0 * H - ay;
            double dx = (double)W + 120.0 - (double)o.bx, dy = ty - (double)o.by;
            double dd = norm2(dx, dy);
            if (dd < 1) continue;
            consider((i64)llround(dx * (double)KMAX / dd), (i64)llround(dy * (double)KMAX / dd), true);
        }
    }
    // 3) 传给队友（按到达时间）
    for (int n = 4; n <= 10; n += 2) {
        double scale = (1.0 - std::pow(0.97, (double)n)) / 0.03;
        double tx = o.pl[1].x + o.pl[1].vx * INERTIA[n];
        double ty = o.pl[1].y + o.pl[1].vy * INERTIA[n];
        double dx = (tx - (double)o.bx) / scale, dy = (ty - (double)o.by) / scale;
        double dd = norm2(dx, dy);
        if (dd > (double)KMAX) { dx *= (double)KMAX / dd; dy *= (double)KMAX / dd; }
        consider((i64)llround(dx), (i64)llround(dy), true);
    }
    // 4) 不踢
    {
        double v = value_traj(o, base, 0) - 80.0;
        if (!have || v > best) { best = v; bkx = 0; bky = 0; have = true; }
    }
    // 5) 第二脚前瞻：对前若干候选
    if (best < 100000.0) {
        std::stable_sort(pool.begin(), pool.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
        int top = std::min<int>(8, (int)pool.size());
        for (int i = 0; i < top; ++i) {
            double v2 = best;
            if (second_touch(o, build_traj(o.bx, o.by, pool[i].kx, pool[i].ky, 42), pool[i].t_us, v2) && v2 > best) {
                best = v2; bkx = pool[i].kx; bky = pool[i].ky;
            }
        }
    }
    d.kx = bkx;
    d.ky = bky;
#ifdef DBG
    extern int g_kicks, g_shots;
    if (bkx || bky) {
        ++g_kicks;
        Traj chk = build_traj(o.bx, o.by, bkx, bky, 45);
        if (chk.goal == 1) ++g_shots;
        fprintf(stderr, "t=%lld kick=(%lld,%lld) v=%.0f goal=%d gstep=%d bx=%lld by=%lld\n",
                o.t, bkx, bky, best, chk.goal, chk.gstep, o.bx, o.by);
    }
#endif
}

// ============================ setpiece restart module (exp/setpiece) ============================
// A pro-style kickoff-restart planner used ONLY while a restart we serve is in progress.
// Mechanism: enumerate many kick directions x powers, forward-simulate the free ball, score each
// trajectory by who reaches it first / whether it ends in a goal, then let the closest player chase.
// Written for this experiment (different structure/constants from kit bots); tuned against
// sparring/baseline/midfield/planner defenses.
namespace spl {

struct sv2 { double x = 0, y = 0; };
struct spv { double x, y, vx, vy; int cd; };


struct SPhys {
    double W, H, A, f, reach, gy0, gy1, vmax;
    std::vector<double> S1, S2;
    explicit SPhys(const soccer::Config& c) {
        W = double(c.w);
        H = double(c.h);
        A = double(c.acc_max);
        f = double(c.pf_n) / double(c.pf_d);
        const int N = 200;
        S1.assign(N, 0.0);
        S2.assign(N, 0.0);
        double s1 = 0, s2 = 0;
        for (int t = 1; t < N; ++t) {
            s1 += std::pow(f, t - 1);
            s2 += (1.0 - std::pow(f, t)) / (1.0 - f);
            S1[size_t(t)] = s1;
            S2[size_t(t)] = s2;
        }
        reach = double(c.kick_reach - 30);
        gy0 = (H - double(c.goal)) / 2.0;
        gy1 = gy0 + double(c.goal);
        vmax = A * f / (1.0 - f) + A;
    }
    int tau(const spv& p, const std::vector<sv2>& traj, int maxT, int cd) const {
        const int L = int(traj.size());
        for (int t = cd; t < maxT; ++t) {
            const sv2& q = t < L ? traj[size_t(t)] : traj[size_t(L - 1)];
            const double dx = q.x - p.x - S1[size_t(t)] * p.vx;
            const double dy = q.y - p.y - S1[size_t(t)] * p.vy;
            if (std::hypot(dx, dy) - reach <= A * S2[size_t(t)]) return t;
        }
        return maxT;
    }
    int tau(const spv& p, const std::vector<sv2>& traj, int maxT) const { return tau(p, traj, maxT, p.cd); }
    sv2 steer_to(const spv& p, double qx, double qy, int t) const {
        t = std::max(1, std::min(t, int(S1.size()) - 1));
        const double ax = (qx - p.x - S1[size_t(t)] * p.vx) / S2[size_t(t)];
        const double ay = (qy - p.y - S1[size_t(t)] * p.vy) / S2[size_t(t)];
        return limv(ax, ay, A);
    }
    sv2 arrive(const spv& p, double qx, double qy, double gain) const {
        sv2 v = limv((qx - p.x) * gain, (qy - p.y) * gain, vmax);
        return limv(v.x - p.vx, v.y - p.vy, A);
    }
    static sv2 limv(double x, double y, double m) {
        const double d = std::hypot(x, y);
        if (d > m && d > 0) return {x * m / d, y * m / d};
        return {x, y};
    }
};

struct SOpt {
    int ndir = 128;
    std::vector<int> powers;
    int depth2 = 6;
    double bias = 0.0;
    bool safe = false, goalside = false, push = true;
    double keep = 900.0;
    int horizon = 90;
};

struct SAct {
    long long ax = 0, ay = 0, kx = 0, ky = 0, msg = 0;
};

struct SBot {
    soccer::Config cfg;
    SPhys ph;
    SOpt opt;
    std::vector<std::pair<long long, long long>> cands;
    std::vector<sv2> traj;
    int goal_ = 0, gstep_ = -1, own_threat_ = -1;
    bool has_last_ = false;
    int last_us_ = 0, last_opp_ = 0;

    SBot(const soccer::Config& c, const SOpt& o) : cfg(c), ph(c), opt(o) {
        auto P = [&](double fr) { return int(std::nearbyint(double(cfg.kick_max) * fr)); };
        for (int i = 0; i < opt.ndir; ++i) {
            const double ang = 2.0 * 3.14159265358979323846 * i / opt.ndir;
            for (int pw : opt.powers) cands.push_back({(long long)std::nearbyint(pw * std::cos(ang)), (long long)std::nearbyint(pw * std::sin(ang))});
        }
        (void)P;
    }
    static spv pvof(const soccer::PlayerView& p) { return {double(p.x), double(p.y), double(p.vx), double(p.vy), int(p.cd)}; }
    void ball_traj(const soccer::Obs& o, int n) {
        static std::vector<soccer::BallPt> out;
        goal_ = soccer::predict_ball(cfg, o.bx, o.by, o.bvx, o.bvy, n, out);
        traj.clear();
        traj.push_back({double(o.bx), double(o.by)});
        for (auto& q : out) traj.push_back({double(q.x), double(q.y)});
        gstep_ = goal_ ? int(out.size()) : -1;
    }
    bool chaser(const soccer::Obs& o, const int* taus) const {
        const int idx = o.idx;
        return taus[0] < taus[1] || (taus[0] == taus[1] && idx < 1 - idx);
    }
    sv2 support(const soccer::Obs& o, const int* taus, bool ours) const {
        const spv me = pvof(o.pl[0]);
        const double bx = double(o.bx), by = double(o.by);
        const double W = ph.W, H = ph.H;
        const int L = int(traj.size());
        if (own_threat_ >= 0 && taus[0] <= own_threat_) {
            const int t = std::max(1, taus[0]);
            const sv2 q = traj[size_t(std::min(t, L - 1))];
            return ph.steer_to(me, q.x, q.y, t);
        }
        if (opt.safe) {
            const int lead = std::min(taus[2], taus[3]) - std::min(taus[0], taus[1]);
            if (!(lead >= 8 && bx > W * 0.6)) ours = false;
        }
        if (ours && o.idx == 0 && bx > W * 0.55 && opt.push) {
            const double tx = std::min(bx + 1500.0, W - 1500.0);
            const double ty = H * 0.5 + (by < H * 0.5 ? 1800.0 : -1800.0);
            return ph.arrive(me, tx, ty, 0.12);
        }
        const int k = std::min(std::min(taus[2], taus[3]), L - 1);
        const sv2 q = traj[size_t(std::min(k, L - 1))];
        const double gx = 0, gy = H * 0.5;
        const double dx = q.x - gx, dy = q.y - gy;
        double d = std::hypot(dx, dy);
        if (d == 0) d = 1;
        const double r = std::min(opt.keep, d * 0.5);
        return ph.arrive(me, gx + dx * r / d, gy + dy * r / d, 0.25);
    }
    double evaluate(const soccer::Obs& o, const std::vector<sv2>& tr, int goal, int gstep, int kicker_cd) {
        const int T = opt.horizon;
        const int lim_t = goal ? gstep + 1 : T;
        const int t_me = ph.tau(pvof(o.pl[0]), tr, lim_t, std::max(1, kicker_cd));
        const int t_mate = ph.tau(pvof(o.pl[1]), tr, lim_t);
        const int t_opp = std::min(ph.tau(pvof(o.pl[2]), tr, lim_t), ph.tau(pvof(o.pl[3]), tr, lim_t));
        const int t_us = std::min(t_me, t_mate);
        const int L = int(tr.size());
        has_last_ = false;
        if (goal == 1) {
            if (t_opp >= gstep) return 100000.0 - gstep * 10.0;
            const double pr = 1.0 / (1.0 + std::exp(-(double(t_opp - gstep) + opt.bias) / 1.5));
            const sv2 q = tr[size_t(std::min(t_opp, L - 1))];
            return pr * (100000.0 - gstep * 10.0) + (1.0 - pr) * (-20000.0 + q.x);
        }
        if (goal == -1 && t_us >= gstep) return -100000.0;
        has_last_ = true;
        last_us_ = t_us;
        last_opp_ = t_opp;
        if (t_us < t_opp) {
            const sv2 q = tr[size_t(std::min(t_us, L - 1))];
            return 20000.0 + q.x + std::min(t_opp - t_us, 25) * 120.0 - t_us * 5.0;
        }
        const sv2 q = tr[size_t(std::min(t_opp, L - 1))];
        return -20000.0 + q.x - std::min(t_us - t_opp, 25) * 60.0;
    }
    // ---- finish assist (task-10/11): from the attacking corner, prefer a cut-back/cross to the
    // goal-mouth centre over parking the ball wide; shoot only if the projected crossing is inside the
    // mouth and the lane is clear. ----
    bool finish_assist(const soccer::Obs& o, double& bv, long long& bkx, long long& oky) {
        const double W = ph.W, H = ph.H;
        const double bx = double(o.bx), by = double(o.by);
        if (!(bx > 0.85 * W && std::fabs(by - H * 0.5) > 1200.0)) return false;
        const double K = double(cfg.kick_max);
        bool have = false;
        double best = 0;
        long long bk = 0, bky2 = 0;
        static std::vector<soccer::BallPt> out;
        auto push = [&](long long kx, long long ky) {
            const int goal = soccer::predict_ball(cfg, o.bx, o.by, kx, ky, opt.horizon, out);
            traj.clear();
            traj.push_back({bx, by});
            for (auto& q : out) traj.push_back({double(q.x), double(q.y)});
            const int g = goal ? int(out.size()) : -1;
            if (goal == 1) {
                const int t_opp = std::min(ph.tau(pvof(o.pl[2]), traj, g + 1), ph.tau(pvof(o.pl[3]), traj, g + 1));
                if (t_opp < g) return;
            } else if (goal == 0) {
                const sv2 end = traj.back();
                if (!(end.x > W - 1600.0 && std::fabs(end.y - H * 0.5) < 1100.0)) return;
            } else {
                return;
            }
            double v = evaluate(o, traj, goal, g, int(cfg.kick_cooldown));
            if (goal == 0) v += 2500.0;
            if (!have || v > best) { have = true; best = v; bk = kx; bky2 = ky; }
        };
        const double fr[6] = {0.45, 0.6, 0.75, 0.9, 1.0, 0.35};
        for (int i = 0; i < 6; ++i) {
            for (int j = 0; j < 5; ++j) {
                const double ty = H * 0.5 + (j - 2) * 300.0;
                const double tx = W - 400.0;
                double dx = tx - bx, dy = ty - by, dd = std::hypot(dx, dy) + 1e-9;
                const double pw = fr[i] * K;
                push((long long)std::nearbyint(dx / dd * pw), (long long)std::nearbyint(dy / dd * pw));
            }
            for (int s = 0; s < 2; ++s) {
                const double ty = (s == 0) ? ph.gy0 + 220.0 : ph.gy1 - 220.0;
                double dx = W + 250.0 - bx, dy = ty - by, dd = std::hypot(dx, dy) + 1e-9;
                const double pw = fr[i] * K;
                push((long long)std::nearbyint(dx / dd * pw), (long long)std::nearbyint(dy / dd * pw));
            }
        }
        if (have && best > bv) { bv = best; bkx = bk; oky = bky2; return true; }
        return false;
    }

    bool second_touch(const soccer::Obs& o, const std::vector<sv2>& tr, int t_us, double& best) {
        const double W = ph.W, H = ph.H;
        const sv2 q = tr[size_t(std::min(t_us, int(tr.size()) - 1))];
        const double K = double(cfg.kick_max);
        bool any = false;
        static std::vector<soccer::BallPt> out;
        static std::vector<sv2> full;
        const double fr[5] = {0.15, 0.35, 0.5, 0.65, 0.85};
        for (double frac : fr) {
            const double ty = ph.gy0 + (ph.gy1 - ph.gy0) * frac;
            const double aims[3] = {ty, -ty, 2 * H - ty};
            for (double aim_y : aims) {
                const double dx = W + 200 - q.x, dy = aim_y - q.y;
                double d = std::hypot(dx, dy);
                if (d == 0) d = 1;
                const long long kx = (long long)std::nearbyint(dx * K / d), ky = (long long)std::nearbyint(dy * K / d);
                const int goal = soccer::predict_ball(cfg, (long long)std::nearbyint(q.x), (long long)std::nearbyint(q.y), kx, ky, 60, out);
                if (goal != 1) continue;
                full.assign(tr.begin(), tr.begin() + std::min(size_t(t_us + 1), tr.size()));
                for (auto& x : out) full.push_back({double(x.x), double(x.y)});
                const int gt = int(full.size()) - 1;
                const int t_opp = std::min(ph.tau(pvof(o.pl[2]), full, gt + 1), ph.tau(pvof(o.pl[3]), full, gt + 1));
                const double pg = t_opp >= gt ? 1.0 : 1.0 / (1.0 + std::exp(-(double(t_opp - gt) + opt.bias) / 1.5));
                const sv2 qq = full[size_t(std::min(t_opp, gt))];
                const double v = pg * (100000.0 - gt * 10.0 - 3000.0) + (1.0 - pg) * (-20000.0 + qq.x);
                if (!any || v > best) best = v;
                any = true;
            }
        }
        return any;
    }
    void choose_kick(const soccer::Obs& o, long long& okx, long long& oky) {
        struct Cand { double v; long long kx, ky; std::vector<sv2> tr; int t_us; };
        std::vector<Cand> pool;
        double bv = 0;
        long long bkx = 0, bky = 0;
        bool have = false;
        std::vector<sv2> tr;
        int goal = 0, g = -1;
        for (auto& c : cands) {
            goal = soccer::predict_ball(cfg, o.bx, o.by, c.first, c.second, opt.horizon, s_ballout);
            traj.clear();
            traj.push_back({double(o.bx), double(o.by)});
            for (auto& q : s_ballout) traj.push_back({double(q.x), double(q.y)});
            g = goal ? int(s_ballout.size()) : -1;
            const double v = evaluate(o, traj, goal, g, int(cfg.kick_cooldown));
            if (opt.depth2 && has_last_ && last_us_ < last_opp_) pool.push_back({v, c.first, c.second, traj, last_us_});
            if (!have || v > bv) bv = v, bkx = c.first, bky = c.second, have = true;
        }
        if (opt.depth2 && bv < 95000) {
            std::stable_sort(pool.begin(), pool.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
            for (size_t i = 0; i < pool.size() && int(i) < opt.depth2; ++i) {
                double v2 = 0;
                if (second_touch(o, pool[i].tr, pool[i].t_us, v2) && v2 > bv) bv = v2, bkx = pool[i].kx, bky = pool[i].ky;
            }
        }
        bool opp_reach = false;
        for (int k = 2; k < 4; ++k) {
            const long long dx = o.bx - o.pl[k].x, dy = o.by - o.pl[k].y;
            if (dx * dx + dy * dy <= cfg.kick_reach * cfg.kick_reach) opp_reach = true;
        }
        if (!opp_reach) {
            goal = soccer::predict_ball(cfg, o.bx, o.by, o.bvx, o.bvy, opt.horizon, s_ballout);
            traj.clear();
            traj.push_back({double(o.bx), double(o.by)});
            for (auto& q : s_ballout) traj.push_back({double(q.x), double(q.y)});
            g = goal ? int(s_ballout.size()) : -1;
            const double v = evaluate(o, traj, goal, g, 0) - 50.0;
            if (v > bv) { okx = oky = 0; return; }
        }
        finish_assist(o, bv, bkx, bky);
        okx = bkx;
        oky = bky;
    }
    static std::vector<soccer::BallPt> s_ballout;
    SAct act(const soccer::Obs& o) {
        const spv me = pvof(o.pl[0]);
        ball_traj(o, opt.horizon);
        own_threat_ = goal_ == -1 ? gstep_ : -1;
        int taus[4];
        for (int i = 0; i < 4; ++i) taus[i] = ph.tau(pvof(o.pl[i]), traj, opt.horizon);
        const bool go = chaser(o, taus);
        SAct r;
        const long long ddx = o.bx - o.pl[0].x, ddy = o.by - o.pl[0].y;
        if (o.pl[0].cd == 0 && ddx * ddx + ddy * ddy <= cfg.kick_reach * cfg.kick_reach) choose_kick(o, r.kx, r.ky);
        const int L = int(traj.size());
        if (go && opt.goalside && std::min(taus[2], taus[3]) + 3 < taus[0]) {
            const int k = std::min(taus[2], taus[3]);
            const sv2 q = traj[size_t(std::min(k, L - 1))];
            const double gx = 0, gy = ph.H * 0.5;
            const double dx = q.x - gx, dy = q.y - gy;
            double d = std::hypot(dx, dy);
            if (d == 0) d = 1;
            if (std::hypot(me.x - gx, me.y - gy) > d - 300) {
                const double rr = std::max(600.0, d - 1200);
                const sv2 a = ph.arrive(me, gx + dx * rr / d, gy + dy * rr / d, 0.3);
                r.ax = (long long)std::nearbyint(a.x);
                r.ay = (long long)std::nearbyint(a.y);
                return r;
            }
        }
        sv2 a;
        if (go) {
            const int t = taus[0];
            if (t >= opt.horizon) {
                a = SPhys::limv(double(o.bx) - me.x, double(o.by) - me.y, ph.A);
                a = SPhys::limv(a.x * 1000.0, a.y * 1000.0, ph.A);
            } else if (t <= 1) {
                const sv2 q = traj[size_t(std::min(1, L - 1))];
                a = ph.steer_to(me, q.x, q.y, 1);
            } else {
                const sv2 q = traj[size_t(std::min(t, L - 1))];
                a = ph.steer_to(me, q.x, q.y, t);
            }
        } else {
            const bool ours = std::min(taus[0], taus[1]) < std::min(taus[2], taus[3]);
            a = support(o, taus, ours);
        }
        r.ax = (long long)std::nearbyint(a.x);
        r.ay = (long long)std::nearbyint(a.y);
        return r;
    }
};
std::vector<soccer::BallPt> SBot::s_ballout;

// restart latch (shared by both processes; deterministic from observations)
static bool g_on = false;
static long long g_t0 = -1;
static int g_my0 = 0, g_opp0 = 0;
static SBot* g_bot = nullptr;

static inline bool is_our_restart(const State& o) {
    // exact kickoff signature: we serve, ball at center, both our players at their set positions
    if (o.bvx != 0 || o.bvy != 0) return false;
    if (o.bx != CFG.w / 2) return false;
    if (o.pl[0].vx != 0 || o.pl[0].vy != 0 || o.pl[1].vx != 0 || o.pl[1].vy != 0) return false;
    const i64 x0 = (IDX == 0) ? (i64)o.pl[0].x : (i64)o.pl[1].x;
    const i64 x1 = (IDX == 0) ? (i64)o.pl[1].x : (i64)o.pl[0].x;
    if (x0 != CFG.w / 2 - (500)) return false;
    if (x1 != CFG.ko_back) return false;
    if ((i64)o.pl[2].x != CFG.w / 2 + CFG.ko_front) return false;
    if ((i64)o.pl[3].x != CFG.w - CFG.ko_back) return false;
    const i64 fronty = (IDX == 0) ? (i64)o.pl[0].y : (i64)o.pl[1].y;
    if (fronty != (i64)o.by) return false;
    const i64 backy = (IDX == 0) ? (i64)o.pl[1].y : (i64)o.pl[0].y;
    if (backy != (i64)o.pl[3].y) return false;
    if (o.pl[0].cd != 0 || o.pl[1].cd != 0) return false;
    return true;
}

static inline bool restart_active(const State& o) {
    if (!g_bot) {
        SOpt op;
#ifdef SPL_TUNE
        auto envf = [](const char* k, double d) { const char* v = getenv(k); return v ? atof(v) : d; };
        op.ndir = (int)envf("SPL_NDIR", 128);
        op.bias = envf("SPL_BIAS", 0.0);
        op.keep = envf("SPL_KEEP", 900.0);
        op.horizon = (int)envf("SPL_HORIZON", 90);
        op.push = envf("SPL_PUSH", 1.0) > 0.5;
        op.goalside = envf("SPL_GOALSIDE", 0.0) > 0.5;
        op.depth2 = (int)envf("SPL_DEPTH2", 6.0);
        op.powers = {int(CFG.kick_max * envf("SPL_P0", 0.375)), int(CFG.kick_max * envf("SPL_P1", 0.7)),
                     int(CFG.kick_max * envf("SPL_P2", 1.0))};
#else
        op.powers = {int(CFG.kick_max * 3 / 8), int(CFG.kick_max * 7 / 10), int(CFG.kick_max)};
        op.horizon = 70;   // cheaper, same conversion in lab (measured)
        op.depth2 = 0;     // second-touch not needed at restarts (measured)
#endif
        g_bot = new SBot(CFG, op);
    }
    if (is_our_restart(o)) {
        g_on = true;
        g_t0 = o.t;
        g_my0 = (int)o.my;
        g_opp0 = (int)o.opp;
        return true;
    }
    if (!g_on) return false;
    if ((int)o.my != g_my0 || (int)o.opp != g_opp0) { g_on = false; return false; }
    if (o.t - g_t0 > 130) { g_on = false; return false; }
    return true;
}

// fill a Decision from the pro-style restart planner
static inline bool restart_action(const State& st, Decision& d) {
    if (!restart_active(st)) return false;
    soccer::Obs o;
    o.t = st.t; o.left = st.left; o.my_score = st.my; o.opp_score = st.opp; o.mate_msg = st.msg;
    o.bx = st.bx; o.by = st.by; o.bvx = st.bvx; o.bvy = st.bvy;
    o.idx = IDX;
    for (int k = 0; k < 4; ++k) {
        o.pl[k].x = (i64)llround(st.pl[k].x);
        o.pl[k].y = (i64)llround(st.pl[k].y);
        o.pl[k].vx = (i64)llround(st.pl[k].vx);
        o.pl[k].vy = (i64)llround(st.pl[k].vy);
        o.pl[k].cd = st.pl[k].cd;
    }
    const SAct a = g_bot->act(o);
    d.ax = a.ax; d.ay = a.ay; d.kx = a.kx; d.ky = a.ky; d.msg = a.msg;
    return true;
}

}  // namespace spl
// ========================== end setpiece restart module ==========================


// ================= conditional restart DEFENCE v2: bank-class response (task-8) =================
static void plan_think(const State& o, Decision& d);   // defined after this module

namespace bd {

#ifndef BD_BANK_VXABS
#define BD_BANK_VXABS 250.0    // orientation-agnostic: opponent bank kick0 has |vx|~207 in our Obs frame
#endif
#ifndef BD_BANK_LAT
#define BD_BANK_LAT 0.55
#endif
#ifndef BD_BANK_SPD
#define BD_BANK_SPD 582.0
#endif
#ifndef BD_START_T0
#define BD_START_T0 1        // 1 = planner action at dt0, policy from dt1; 0 = policy at dt0 (exact repro)
#endif
#ifndef BD_PHASE_MAX
#define BD_PHASE_MAX 28
#endif
#ifndef BD_DBG
#define BD_DBG 0
#endif
#define BOT_HAS_BDEF 1

static bool g_mod_calls = true;
static bool g_inited[2] = {false, false};
static bool g_phase[2] = {false, false};
static long long g_t0[2] = {-1, -1};
static int g_my0[2] = {0, 0}, g_opp0[2] = {0, 0};
static int g_class[2] = {0, 0};
static bool g_reset_done = false;

static inline int slot(int idx) { return (idx == 0) ? 0 : 1; }
static inline int myslot() { return (IDX == 0) ? 0 : 1; }

static inline bool is_opp_restart(const State& st) {
    if (st.bvx != 0 || st.bvy != 0) return false;
    if (st.bx != CFG.w / 2) return false;
    const i64 db = st.by - CFG.h / 2;
    if (db < -CFG.jitter || db > CFG.jitter) return false;
    if (st.pl[0].vx != 0 || st.pl[0].vy != 0 || st.pl[1].vx != 0 || st.pl[1].vy != 0) return false;
    const i64 x0 = (IDX == 0) ? (i64)st.pl[0].x : (i64)st.pl[1].x;
    const i64 x1 = (IDX == 0) ? (i64)st.pl[1].x : (i64)st.pl[0].x;
    if (x0 != CFG.w / 2 - CFG.ko_front) return false;
    if (x1 != CFG.ko_back) return false;
    if ((i64)st.pl[2].x != CFG.w / 2 + (CFG.rp + CFG.rb + 50)) return false;
    if ((i64)st.pl[3].x != CFG.w - CFG.ko_back) return false;
    const i64 backy = (IDX == 0) ? (i64)st.pl[1].y : (i64)st.pl[0].y;
    if (backy != (i64)st.pl[3].y) return false;
    if (st.pl[0].cd != 0 || st.pl[1].cd != 0) return false;
    return true;
}

static inline int classify(const State& st) {
    const double vx = st.bvx, vy = st.bvy;
    const double v = std::hypot(vx, vy);
    if (v < BD_BANK_SPD) return 0;
    const double lat = std::fabs(vy) / (v + 1e-9);
    if (std::fabs(vx) <= BD_BANK_VXABS && lat >= BD_BANK_LAT) return 1;   // bank / wall pass (both seat orientations)
    return 0;
}

static inline void tick(const State& st) {
    if (st.t == 0 && !g_reset_done) {
        g_reset_done = true;
        for (int i = 0; i < 2; ++i) {
            g_inited[i] = false; g_phase[i] = false; g_t0[i] = -1; g_class[i] = 0;
            g_my0[i] = 0; g_opp0[i] = 0;
        }
    } else if (st.t != 0) {
        g_reset_done = false;
    }
    const int si = myslot();
    if (!g_inited[si]) { g_inited[si] = true; g_my0[si] = (int)st.my; g_opp0[si] = (int)st.opp; }
    if (is_opp_restart(st)) {
        g_phase[si] = true; g_t0[si] = st.t; g_class[si] = 0;
        g_my0[si] = (int)st.my; g_opp0[si] = (int)st.opp;
        return;
    }
    if (!g_phase[si]) return;
    const long long ph = st.t - g_t0[si];
    if ((int)st.my != g_my0[si] || (int)st.opp != g_opp0[si] || ph > BD_PHASE_MAX) {
        g_phase[si] = false; g_class[si] = 0;
        g_my0[si] = (int)st.my; g_opp0[si] = (int)st.opp;
        return;
    }
    if (ph == 1 && g_class[si] == 0) {
        g_class[si] = classify(st);
#if BD_DBG
        if (g_class[si]) std::fprintf(stderr, "BDCLS idx=%d t=%lld bv=(%lld,%lld) class=%d\n", IDX, (long long)st.t, (long long)st.bvx, (long long)st.bvy, g_class[si]);
#endif
    }
}

static inline bool gate(const State& st) {
    const int si = myslot();
    if (!g_phase[si]) return false;
    if (g_class[si] == 1) return true;
    if (g_class[si] == 0 && BD_START_T0 == 0 && st.t == g_t0[si]) return true;
    return false;
}

static inline bool can_kick_now(const State& st) {
    const i64 dx = st.bx - (i64)llround(st.pl[0].x), dy = st.by - (i64)llround(st.pl[0].y);
    return st.pl[0].cd == 0 && dx * dx + dy * dy <= KREACH * KREACH;
}

static inline void steer_to(const State& st, double tx, double ty, double gain, Decision& d) {
    const double mx = st.pl[0].x, my = st.pl[0].y, vx = st.pl[0].vx, vy = st.pl[0].vy;
    double dx = tx - mx, dy = ty - my, dd = std::hypot(dx, dy);
    double want = std::min(dd * 0.33, 400.0);
    double wx = 0, wy = 0;
    if (dd > 1e-6) { wx = dx / dd * want; wy = dy / dd * want; }
    double ax = (wx - vx) * gain, ay = (wy - vy) * gain;
    double m = std::hypot(ax, ay);
    if (m > (double)ACC) { ax *= (double)ACC / m; ay *= (double)ACC / m; }
    d.ax = (i64)llround(ax);
    d.ay = (i64)llround(ay);
}

static inline void clear_kick(const State& st, Decision& d) {
    const double by = st.by;
    const double side = (by > (double)CFG.h / 2) ? 1.0 : -1.0;
    const double tx = (double)CFG.w, ty = (double)CFG.h / 2 + side * 2000.0;
    double dx = tx - (double)st.bx, dy = ty - (double)st.by, dd = std::hypot(dx, dy) + 1e-9;
    d.kx = (i64)llround(dx / dd * (double)KMAX);
    d.ky = (i64)llround(dy / dd * (double)KMAX);
}

// rank-1 contain waypoints (contain_defense.json rank1 own_frame medians; defending team's frame)
static const double kRank1Table[][5] = {
    {0, 4500, 4008, 2000, 4020}, {2, 4602, 4009, 2010, 4036}, {4, 4779, 4006, 2088, 4029},
    {6, 4993, 4025, 2196, 4053}, {8, 5217, 4094, 2301, 4102}, {10, 5401, 4122, 2369, 4160},
    {12, 5476, 4113, 2388, 4186}, {16, 5419, 4141, 2335, 4206}, {20, 5274, 4190, 2190, 4187},
    {24, 5176, 4193, 2024, 4068}, {28, 5127, 4308, 1818, 4029},
};
static inline const double* table_at(long long dt) {
    const int n = int(sizeof(kRank1Table) / sizeof(kRank1Table[0]));
    int i = 0;
    while (i + 1 < n && kRank1Table[i + 1][0] <= dt) ++i;
    return kRank1Table[i];
}

}  // namespace bd

namespace bda {

// verbatim port of play.h ladder_shape_act / lcontain2_act: movement from kRank1Table, kick from
// the normal planner decision (plan_action), msg=2.
static inline Decision ladder_action(const State& st) {
    Decision base;
    plan_think(st, base);
    const long long phase = st.t - bd::g_t0[bd::myslot()];
    const double* row = bd::table_at(phase);
    const int slot = bd::myslot();
    const double tx = row[1 + 2 * slot], ty = row[2 + 2 * slot];
    Decision a;
    bd::steer_to(st, tx, ty, 0.8, a);
    a.kx = base.kx; a.ky = base.ky; a.msg = 2;
#if BD_DBG
    std::fprintf(stderr, "LAD t=%lld slot=%d ax=%lld ay=%lld kx=%lld ky=%lld cls=%d\\n",
                 (long long)st.t, slot, (long long)a.ax, (long long)a.ay, (long long)a.kx, (long long)a.ky,
                 bd::g_class[bd::myslot()]);
#endif
    return a;
}

}  // namespace bda

namespace bdb {

// rebound intercept: front sprints to the predicted wall-carom rebound point and clears; rear holds
// goal-side.
static inline Decision intercept_action(const State& st) {
    Decision d;
    bd::clear_kick(st, d);           // default: if we can kick, clear (overridden movement only)
    const int me = bd::myslot();
    Traj tr = build_traj(st.bx, st.by, st.bvx, st.bvy, 60);
    const int L = (int)tr.p.size();
    const int lim = tr.goal ? std::min(tr.gstep + 1, L - 1) : L - 1;
    // find the first wall bounce (y-direction sign flip) after the pass
    int b = 0;
    for (int i = 2; i < L; ++i) {
        const double d1 = tr.p[i].y - tr.p[i - 1].y;
        const double d0 = tr.p[i - 1].y - tr.p[i - 2].y;
        if (d0 > 1.0 && d1 < -1.0) { b = i; break; }
        if (d0 < -1.0 && d1 > 1.0) { b = i; break; }
    }
    if (me == 0) {
        // front: pick the earliest rebound point we can reach if we sprint (reach ~400/step, accel lag)
        const double px = st.pl[0].x, py = st.pl[0].y;
        int best = -1;
        for (int i = std::max(b, 2); i <= lim; ++i) {
            const double dd = std::hypot(tr.p[i].x - px, tr.p[i].y - py);
            if (dd <= 400.0 * (double)i - 250.0) { best = i; break; }
        }
        if (best >= 0) bd::steer_to(st, tr.p[best].x, tr.p[best].y, 0.95, d);
        else {
            // cannot make the rebound: hold the lane between the ball and our goal
            bd::steer_to(st, std::max(2600.0, st.bx * 0.45), st.by * 0.5 + (double)CFG.h * 0.25, 0.8, d);
        }
        d.msg = 1;
    } else {
        // rear: goal-side cover; if the ball comes at our goal, take the predicted crossing point
        if (tr.goal < 0 && tr.gstep >= 0) {
            const double gy = clampd(tr.p[std::min(tr.gstep, L - 1)].y, (double)GY0 + 150.0, (double)GY1 - 150.0);
            bd::steer_to(st, 400.0, gy, 0.85, d);
        } else {
            const double s = (st.by > (double)CFG.h / 2) ? 1.0 : -1.0;
            bd::steer_to(st, 900.0, 4000.0 + s * 420.0, 0.8, d);
        }
        d.msg = 2;
    }
    return d;
}

}  // namespace bdb

namespace bdg {

#ifndef BD_GATE_PHASE
#define BD_GATE_PHASE 8       // sub-style decision phase (their front player's advance separates the drills)
#endif
#ifndef BD_GATE_X
#define BD_GATE_X 6460.0      // their front x in THEIR frame at dt8: rank1 <=6396, soft-bank >=6518
#endif
#ifndef BD_GATE_T0
#define BD_GATE_T0 1          // 1 = contain rows before the decision (rank1 keeps full benefit)
#endif
#ifndef BD_GATE_SCORE
#define BD_GATE_SCORE 6620.0  // advance-rate score threshold: rank1 <=~6470, soft-bank >=~6780
#endif
#ifndef BD_GATE_USE_RATE
#define BD_GATE_USE_RATE 1    // 1 = front_x(dt8) + (front_x(dt8)-front_x(dt6))/2 ; 0 = front_x(dt8) only
#endif

static int g_soft[2] = {-1, -1};   // -1 unknown, 0 rank1-style (contain), 1 soft-bank (rebound intercept)
static long long g_fx6[2] = {-1, -1};   // their front x (their frame) sampled at dt6 for the advance rate

// rank1 response: continue/enter the rank-1 contain rows (ported ladder_shape_act movement)
static inline Decision contain_action(const State& st) {
    Decision base_d;
    plan_think(st, base_d);
    const long long phase = st.t - bd::g_t0[bd::myslot()];
    const double* row = bd::table_at(phase);
    const int slot = bd::myslot();
    Decision a;
    bd::steer_to(st, row[1 + 2 * slot], row[2 + 2 * slot], 0.8, a);
    a.kx = base_d.kx; a.ky = base_d.ky; a.msg = 2;
#if BD_DBG
    std::fprintf(stderr, "GATE_ACT t=%lld slot=%d mode=contain ax=%lld ay=%lld\n", (long long)st.t, slot, (long long)a.ax, (long long)a.ay);
#endif
    return a;
}

}  // namespace bdg

static void plan_think(const State& o, Decision& d) {
    if (spl::restart_action(o, d)) return;
    Traj tr = build_traj(o.bx, o.by, o.bvx, o.bvy, 60);
    int t_me = tau_of(o.pl[0], tr, 60);
    int t_mate = tau_of(o.pl[1], tr, 60);
    int t_opp0 = tau_of(o.pl[2], tr, 60);
    int t_opp1 = tau_of(o.pl[3], tr, 60);
    int t_opp = std::min(t_opp0, t_opp1);

    bool can_kick = (o.pl[0].cd == 0) && (d2((i64)o.pl[0].x, (i64)o.pl[0].y, o.bx, o.by) <= KREACH * KREACH);

    // 固定分工：1 号是本方门将，除"球威胁球门"外不离开本方禁区
    if (IDX == 1) {
        double ball_to_goal = norm2((double)o.bx, (double)o.by - H * 0.5);
        bool threat = (tr.goal == -1) || (o.bvx < -150 && o.bx < 2600);
        bool first_to_ball = true;
#if KP_FIRST
        first_to_ball = (t_me + KP_FIRST_M <= t_opp);
#endif
        bool in_box = (ball_to_goal < KP_INBOX_R) && (t_me <= t_mate) && first_to_ball && (t_me <= KP_TME_SWEEP);
        bool we_control = (std::min(t_me, t_mate) + 2 < t_opp) && (o.bx > 7200);
        // 球进入我方半场且门将更近：允许出击（仍限制不出禁区附近）
        bool sweep = (o.bx < KP_SWEEP_X) && (t_me <= t_mate) && (ball_to_goal < KP_SWEEP_R) && first_to_ball && (t_me <= KP_TME_SWEEP);
        if ((threat || in_box || sweep) && t_me < 60) {
#if KP_CHASE_MODE == 1
            // 球路上选"可达性亏空最小"的点（tau_of 只回答能不能到，不回答到哪最好）
            int lim = tr.goal ? tr.gstep + 1 : (int)tr.p.size() - 1;
            int bestn = -1; double bestdef = 1e18;
            for (int n = 0; n <= lim; ++n) {
                double ddx = tr.p[n].x - o.pl[0].x - o.pl[0].vx * INERTIA[n];
                double ddy = tr.p[n].y - o.pl[0].y - o.pl[0].vy * INERTIA[n];
                double deficit = norm2(ddx, ddy) - ((double)RADIUS[n] + (double)KREACH);
                if (deficit <= 0.0) { bestn = n; break; }
                if (deficit < bestdef) { bestdef = deficit; bestn = n; }
            }
            if (bestn < 0) bestn = 0;
            const V2& q = tr.p[bestn];
#else
            const V2& q = tr.p[std::min(t_me, (int)tr.p.size() - 1)];
#endif
            double chase_cap = threat ? (double)KP_CHASE_X : (double)KP_CHASE_X_SWEEP;
            double tx = std::min(q.x, chase_cap);
#if KP_THREAT_UNCAPPED
            if (threat) tx = q.x;
#endif
            double ty = q.y;
#if KP_YD_ON
            ty = clampd(ty, H * 0.5 - KP_YD, H * 0.5 + KP_YD);
#endif
            steer(o.pl[0], tx, ty, 0, 0, 400.0, d);
        } else if (KP_CTRL && we_control) {
            // 控球压上：去远门柱包抄
            double ky = H * 0.5;
            for (int i = 2; i < 4; ++i) if (o.pl[i].x > W * 0.75) ky = o.pl[i].y;
            double side = (ky < H * 0.5) ? 1.0 : -1.0;
            double tx = (double)W - 1000.0;
            double ty = clampd(H * 0.5 + side * 680.0, (double)GY0 + 240.0, (double)GY1 - 240.0);
            steer(o.pl[0], tx, ty, 0, 0, 400.0, d);
        } else {
            // 门将站位：球门中心 -> 球的方向上，距球门 r（r 随球距离增大，压缩射门角）
            double dx = (double)o.bx - 0.0, dy = (double)o.by - H * 0.5;
            double dd = std::max(1.0, norm2(dx, dy));
#if KEEPER_FORM
            // 球远则守深，球近则压上压缩射门角
            double r = std::min(KP_STANCE_MAX, dd * KP_STANCE_B);
#else
            double r = clampd(dd * KEEPER_OUT, 380.0, KEEPER_MAX);
#endif
            steer(o.pl[0], dx / dd * r, H * 0.5 + dy / dd * r, 0, 0, 400.0, d);
        }
        if (can_kick) choose_kick(o, tr, d);
        d.msg = 2;
        return;
    }
    (void)t_opp0; (void)t_opp1;

    bool chaser = true;  // 0 号固定主攻
    // 对手在我方三区控球时，前锋留前场做出球点（不要全部回撤）
    bool opp_poss = (t_opp < t_me);
    if (chaser && o.bx < HOLD_BX && opp_poss && o.pl[0].x < 5200) {
        double hold_x = HOLD_X;
#if HOLD_REL
        hold_x = clampd((double)o.bx + 3200.0, 4500.0, 7600.0);
#endif
        double hold_y = clampd((double)(H - o.by), 1800.0, (double)H - 1800.0);  // 反侧边路
        steer(o.pl[0], hold_x, hold_y, 0, 0, 400.0, d);
        if (can_kick) choose_kick(o, tr, d);
        d.msg = 1;
        return;
    }
    if (chaser) {
        if (t_me < 60) {
            const V2& q = tr.p[std::min(t_me, (int)tr.p.size() - 1)];
            double dx = q.x - o.bx, dy = q.y - o.by, dd = std::max(1.0, norm2(dx, dy));
            steer(o.pl[0], q.x - dx / dd * 60.0, q.y - dy / dd * 60.0, 0, 0, 400.0, d);
        } else {
            steer(o.pl[0], (double)o.bx, (double)o.by, 0, 0, 400.0, d);
        }
        if (can_kick) choose_kick(o, tr, d);
    } else {
        // 支援/防守
        bool ours = std::min(t_me, t_mate) < t_opp;
        double tx, ty;
        if (tr.goal == -1) {
            int k = std::min(t_me, (int)tr.p.size() - 1);
            const V2& q = tr.p[k];
            steer(o.pl[0], q.x, q.y, 0, 0, 400.0, d);
            if (can_kick) choose_kick(o, tr, d);
            return;
        }
        if (ours && o.bx > W * 0.72) {
            // 远端包抄
            double ky = H * 0.5;
            for (int i = 2; i < 4; ++i) if (o.pl[i].x > W * 0.75) ky = o.pl[i].y;
            double side = (ky < H * 0.5) ? 1.0 : -1.0;
            tx = (double)W - 950.0;
            ty = clampd(H * 0.5 + side * 700.0, (double)GY0 + 220.0, (double)GY1 - 220.0);
        } else {
            // 门将位：球门中心-球连线上，距门 700~1100
            double dx = (double)o.bx - 0.0, dy = (double)o.by - H * 0.5;
            double dd = std::max(1.0, norm2(dx, dy));
            double r = clampd(dd * 0.30, 420.0, 1050.0);
            tx = dx / dd * r;
            ty = H * 0.5 + dy / dd * r;
        }
        steer(o.pl[0], tx, ty, 0, 0, 400.0, d);
        if (can_kick) choose_kick(o, tr, d);
    }
    d.msg = chaser ? 1 : 2;
}

static void think(const State& o, Decision& d) {
    if (bd::g_mod_calls) {
        bd::tick(o);
        const int ms = bd::myslot();
        if (bd::g_phase[ms] && (long long)o.t == bd::g_t0[ms]) { bdg::g_soft[ms] = -1; bdg::g_fx6[ms] = -1; }   // new restart
        if (bd::gate(o)) {
            const long long ph = (long long)o.t - bd::g_t0[ms];
            const double front_theirs = (double)CFG.w - (double)o.pl[2].x;
            if (ph == 6) bdg::g_fx6[ms] = (long long)front_theirs;
            if (bdg::g_soft[ms] < 0 && ph >= BD_GATE_PHASE) {
                double score = front_theirs;
                if (BD_GATE_USE_RATE && bdg::g_fx6[ms] >= 0) {
                    const double rate = front_theirs - (double)bdg::g_fx6[ms];
                    score = front_theirs + 0.5 * rate;
                }
                bdg::g_soft[ms] = (score >= BD_GATE_SCORE) ? 1 : 0;
#if BD_DBG
                std::fprintf(stderr, "GATE idx=%d t=%lld fx6=%lld fx8=%.0f score=%.0f -> %s\n", IDX, (long long)o.t,
                             bdg::g_fx6[ms], front_theirs, score, bdg::g_soft[ms] ? "SOFT(b-rebound)" : "RANK1(contain)");
#endif
            }
            if (bdg::g_soft[ms] == 1) { d = bdb::intercept_action(o); return; }
            if (bdg::g_soft[ms] == 0) { d = bdg::contain_action(o); return; }
            if (BD_GATE_T0) { d = bdg::contain_action(o); return; }
        }
    }
    plan_think(o, d);
}

int main() {
    char magic[32] = {0};
    i64 ver = 0, goal = 0, chamfer = 0, e1 = 0, e2 = 0, e3 = 0, e4 = 0, epn = 0, epd = 0;
    i64 steps = 0, stall = 0, msgmax = 0, STEP_MS = 0, FIRST_MS = 0;
    if (scanf(" %31s %lld", magic, &ver) != 2) return 0;
    if (scanf("%lld %lld %lld %lld %lld %lld", &W, &H, &goal, &chamfer, &RP, &RB) != 6) return 0;
    if (scanf("%lld %lld %lld %lld %lld", &ACC, &e1, &e2, &e3, &e4) != 5) return 0;
    if (scanf("%lld %lld %lld", &KMAX, &KREACH, &CDMAX) != 3) return 0;
    if (scanf("%lld %lld %lld %lld %lld %lld", &e1, &e2, &e3, &e4, &epn, &epd) != 6) return 0;
    if (scanf("%lld %lld %lld", &steps, &stall, &msgmax) != 3) return 0;
    if (scanf("%d %lld %lld", &IDX, &STEP_MS, &FIRST_MS) != 3) return 0;
    CFG.w = W; CFG.h = H; CFG.goal = goal; CFG.chamfer = chamfer;
    CFG.rp = RP; CFG.rb = RB; CFG.acc_max = ACC;
    CFG.kick_max = KMAX; CFG.kick_reach = KREACH; CFG.kick_cooldown = CDMAX;
    CFG.steps = steps; CFG.stall = stall;
    GY0 = CFG.gy0(); GY1 = CFG.gy1();
    init_tables();
    State o;
    while (scanf("%lld %lld %lld %lld %lld", &o.t, &o.left, &o.my, &o.opp, &o.msg) == 5) {
        if (scanf("%lld %lld %lld %lld", &o.bx, &o.by, &o.bvx, &o.bvy) != 4) break;
        bool ok = true;
        i64 px[4], py[4], pvx[4], pvy[4], pcd[4];
        for (int i = 0; i < 4; ++i)
            if (scanf("%lld %lld %lld %lld %lld", &px[i], &py[i], &pvx[i], &pvy[i], &pcd[i]) != 5) ok = false;
        if (!ok) break;
        for (int i = 0; i < 4; ++i) o.pl[i] = PV{(double)px[i], (double)py[i], (double)pvx[i], (double)pvy[i], (int)pcd[i]};
        Decision d;
        think(o, d);
        printf("%lld %lld %lld %lld %lld\n", d.ax, d.ay, d.kx, d.ky, d.msg);
        fflush(stdout);
    }
#ifdef DBG
    fprintf(stderr, "SUMMARY kicks=%d shots=%d\n", g_kicks, g_shots);
#endif
    return 0;
}
