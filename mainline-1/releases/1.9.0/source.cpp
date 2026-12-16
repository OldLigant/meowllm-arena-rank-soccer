// meow soccer — v7: trajectory planner with second-touch lookahead
#include "soccer.hpp"
#include <algorithm>
#include <chrono>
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
#define KP_CHASE_X 1200.0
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
#define KP_CTRL 0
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
#ifndef MPC_SKIP_ST
#define MPC_SKIP_ST 1
#endif
#ifndef MPC_JOINT0
#define MPC_JOINT0 1
#endif
// planner analytic candidate pool (filled by choose_kick, consumed by exact MPC search)
static i64 g_pk_kx[24], g_pk_ky[24];
static double g_pk_v[24];
static int g_pk_n = 0;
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
    if (best < 100000.0 && !MPC_SKIP_ST) {
        std::stable_sort(pool.begin(), pool.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
        int top = std::min<int>(8, (int)pool.size());
        for (int i = 0; i < top; ++i) {
            double v2 = best;
            if (second_touch(o, build_traj(o.bx, o.by, pool[i].kx, pool[i].ky, 42), pool[i].t_us, v2) && v2 > best) {
                best = v2; bkx = pool[i].kx; bky = pool[i].ky;
            }
        }
    }
    // record the analytic top candidates for the exact-engine MPC search
    {
        std::stable_sort(pool.begin(), pool.end(), [](const Cand& a, const Cand& b) { return a.v > b.v; });
        g_pk_n = 0;
        for (size_t i = 0; i < pool.size() && g_pk_n < 24; ++i) {
            g_pk_kx[g_pk_n] = pool[i].kx; g_pk_ky[g_pk_n] = pool[i].ky; g_pk_v[g_pk_n] = pool[i].v;
            ++g_pk_n;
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

static void think_planner(const State& o, Decision& d) {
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


// =====================================================================================
// MPC: receding-horizon joint search with exact-engine rollouts
// =====================================================================================
#ifndef MPC_ON
#define MPC_ON 1
#endif
#ifndef MPC_H
#define MPC_H 10
#endif
#ifndef MPC_HFAR
#define MPC_HFAR 10
#endif
#ifndef MPC_EXT
#define MPC_EXT 6
#endif
#ifndef MPC_OPP_MODEL
#define MPC_OPP_MODEL 0
#endif
#ifndef MPC_RESTART_PLANNER
#define MPC_RESTART_PLANNER 1
#endif
#ifndef MPC_TIME_GUARD_MS
#define MPC_TIME_GUARD_MS 6.0
#endif
#ifndef MPC_GOAL_V
#define MPC_GOAL_V 105000.0
#endif
#ifndef MPC_POOL
#define MPC_POOL 14
#endif
#ifndef MPC_MARGIN
#define MPC_MARGIN 2000.0
#endif
#ifndef MPC_LEAF
#define MPC_LEAF 0
#endif
#ifndef MPC_TRIGGER
#define MPC_TRIGGER 1
#endif

static long long g_mpc_nodes = 0;
static long long g_mpc_rollouts = 0;
static long long g_mpc_nroll = 0;
static double g_mpc_us = 0.0;
static int g_dbg_nf = 0, g_dbg_bestf = 0, g_dbg_bestk = 0, g_dbg_H = 0, g_dbg_tu0 = 0, g_dbg_fkick = 0;
static double g_dbg_bestv = 0.0;
// last-rollout trace: 1 goal for, -1 against, 0 leaf; leaf details
static int g_tr_term = 0, g_tr_leaf_goal = 0, g_tr_leaf_gstep = -1, g_tr_steps = 0;
static int g_tr_topp = 0, g_tr_tus = 0;
static long long g_tr_bx = 0, g_tr_by = 0, g_tr_bvx = 0, g_tr_bvy = 0;
static long long g_mpc_overrides = 0;
static long long g_mpc_nokick_ov = 0;

static inline i64 rnd(double v) { return (i64)llround(v); }

struct BallPred {
    int n = 0;
    i64 x[64], y[64], vx[64], vy[64];
    int goal = 0, gstep = -1;
};
static std::vector<BallPt> g_bpt;

static void ball_pred(const Game& g, BallPred& bp, int H) {
    bp.n = 0; bp.goal = 0; bp.gstep = -1;
    if (H > 64) H = 64;
    if (H < 1) H = 1;
    const int goal = predict_ball(g.cfg, g.bx, g.by, g.bvx, g.bvy, H, g_bpt);
    const int n = (int)g_bpt.size();
    bp.n = n;
    for (int i = 0; i < n; ++i) {
        bp.x[i] = g_bpt[i].x; bp.y[i] = g_bpt[i].y;
        bp.vx[i] = g_bpt[i].vx; bp.vy[i] = g_bpt[i].vy;
    }
    if (goal != 0) { bp.goal = goal; bp.gstep = n; }
}

static inline void bp_pos(const BallPred& bp, int n, i64 bx0, i64 by0, i64& qx, i64& qy) {
    if (n <= 0 || bp.n <= 0) { qx = bx0; qy = by0; return; }
    int k = n - 1;
    if (k >= bp.n) k = bp.n - 1;
    qx = bp.x[k]; qy = bp.y[k];
}

struct PathCache {
    BallPred bp;
    i64 bx = 0, by = 0, bvx = 0, bvy = 0;
    bool valid = false;
    inline void ensure(const Game& g, int H) {
        if (valid && bx == g.bx && by == g.by && bvx == g.bvx && bvy == g.bvy) return;
        ball_pred(g, bp, H);
        bx = g.bx; by = g.by; bvx = g.bvx; bvy = g.bvy; valid = true;
    }
};

// earliest step n in [cd,kmax] at which player p can reach the ball (planner-style inertia table)
static int reach_time(const Game& g, const PathCache& pc, int p, int kmax) {
    const int cd = (int)g.cd[p];
    const double x = (double)g.px[p], y = (double)g.py[p];
    const double vx = (double)g.pvx[p], vy = (double)g.pvy[p];
    const int start = cd > 0 ? cd : 0;
    for (int n = start; n <= kmax; ++n) {
        i64 qx, qy;
        bp_pos(pc.bp, n, g.bx, g.by, qx, qy);
        const double dx = (double)qx - x - vx * INERTIA[n];
        const double dy = (double)qy - y - vy * INERTIA[n];
        const double lim = (double)RADIUS[n] + (double)KREACH;
        if (dx * dx + dy * dy <= lim * lim) return n;
    }
    return kmax + 1000;
}

static void steer_accel(const Game& g, int p, double tx, double ty, double maxv, i64& ax, i64& ay) {
    const double dx = tx - (double)g.px[p], dy = ty - (double)g.py[p];
    const double dd = std::sqrt(dx * dx + dy * dy);
    const double want = std::min(dd * 0.33, maxv);
    double wx = 0.0, wy = 0.0;
    if (dd > 1e-6) { wx = dx / dd * want; wy = dy / dd * want; }
    double aax = (wx - (double)g.pvx[p]) * 0.55;
    double aay = (wy - (double)g.pvy[p]) * 0.55;
    const double m = std::sqrt(aax * aax + aay * aay);
    if (m > (double)ACC) { aax *= (double)ACC / m; aay *= (double)ACC / m; }
    ax = rnd(aax); ay = rnd(aay);
}

static void chase_target(const Game& g, const PathCache& pc, int p, double& tx, double& ty) {
    int n = reach_time(g, pc, p, 26);
    if (n > 26) n = 26;
    i64 qx, qy;
    bp_pos(pc.bp, n, g.bx, g.by, qx, qy);
    tx = (double)qx; ty = (double)qy;
}

static void stance_target(const Game& g, double& tx, double& ty) {
    const double dx = (double)g.bx, dy = (double)g.by - H * 0.5;
    const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
    const double r = std::min(1400.0, dd * 0.50);
    tx = dx / dd * r; ty = H * 0.5 + dy / dd * r;
}

static void opp_stance_target(const Game& g, double& tx, double& ty) {
    const double gx = (double)W, gy = H * 0.5;
    const double dx = (double)g.bx - gx, dy = (double)g.by - gy;
    const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
    const double r = std::min(1400.0, dd * 0.50);
    tx = gx + dx / dd * r; ty = gy + dy / dd * r;
}

static void base_kick_fwd(const Game& g, i64& kx, i64& ky) {
    const int deep = (g.px[2] > g.px[3]) ? 2 : 3;
    double aimy;
    if (g.px[0] > W * 0.55) aimy = (g.py[deep] > H * 0.5) ? (double)GY0 + 260.0 : (double)GY1 - 260.0;
    else aimy = H * 0.5;
    const double dx = (double)W + 140.0 - (double)g.bx;
    const double dy = aimy - (double)g.by;
    const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
    kx = rnd(dx * (double)KMAX / dd); ky = rnd(dy * (double)KMAX / dd);
}

static void base_kick_keep(const Game& g, i64& kx, i64& ky) {
    const double tx = (double)W * 0.70;
    const double ty = (g.by < H * 0.5) ? H * 0.72 : H * 0.28;
    const double dx = tx - (double)g.bx, dy = ty - (double)g.by;
    const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
    kx = rnd(dx * (double)KMAX / dd); ky = rnd(dy * (double)KMAX / dd);
}
// our forward base policy inside rollouts: chase, hold when opponent possesses deep, shoot when in reach
static void fwd_policy(const Game& g, PathCache& pc, Action& a, bool no_kick) {
    a.ax = a.ay = a.kx = a.ky = a.msg = 0;
    const i64 ddx = g.bx - g.px[0], ddy = g.by - g.py[0];
    const bool reach = (g.cd[0] == 0) && (ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH);
    if (reach && !no_kick) { i64 kx, ky; base_kick_fwd(g, kx, ky); a.kx = kx; a.ky = ky; }
    const i64 d2f = ddx * ddx + ddy * ddy;
    const i64 ax2 = g.bx - g.px[2], ay2 = g.by - g.py[2];
    const i64 bx2 = g.bx - g.px[3], by2 = g.by - g.py[3];
    const i64 d2o = std::min(ax2 * ax2 + ay2 * ay2, bx2 * bx2 + by2 * by2);
    double tx, ty;
    if (g.bx < 3600 && d2o < d2f && g.px[0] < 5200) {
        tx = HOLD_X; ty = clampd((double)(H - g.by), 1800.0, (double)H - 1800.0);
    } else {
        chase_target(g, pc, 0, tx, ty);
    }
    steer_accel(g, 0, tx, ty, 400.0, a.ax, a.ay);
}

// our keeper base policy: stay on the shot line; chase when the ball threatens our goal
static void keep_policy(const Game& g, PathCache& pc, Action& a, bool no_kick) {
    a.ax = a.ay = a.kx = a.ky = a.msg = 0;
    const i64 ddx = g.bx - g.px[1], ddy = g.by - g.py[1];
    const bool reach = (g.cd[1] == 0) && (ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH);
    if (reach && !no_kick) { i64 kx, ky; base_kick_keep(g, kx, ky); a.kx = kx; a.ky = ky; }
    bool threat = (pc.bp.goal == -1);
    if (!threat && (double)g.bvx < -120.0 && (double)g.bx < 3400.0) threat = true;
    double tx, ty;
    if (threat) chase_target(g, pc, 1, tx, ty);
    else stance_target(g, tx, ty);
    steer_accel(g, 1, tx, ty, 400.0, a.ax, a.ay);
}

// opponent model: chaser (nearest to ball) + defender (goal-side)
// model 0: chaser chases, defender keeps goal-side stance (matches official role bots)
// model 1: both chase the ball (heavy pressure)
// model 2: defensive: if the ball path heads into their goal, both race to intercept; else like model 0
static void opp_policy(const Game& g, PathCache& pc, Action acts[4], int model) {
    for (int p = 2; p < 4; ++p) { acts[p].ax = acts[p].ay = acts[p].kx = acts[p].ky = acts[p].msg = 0; }
    const int t2 = reach_time(g, pc, 2, 24), t3 = reach_time(g, pc, 3, 24);
    const int chaser = (t2 <= t3) ? 2 : 3;
    const int kp = (chaser == 2) ? 3 : 2;
    const bool their_goal_threat = (pc.bp.goal == 1);
    {
        double tx, ty;
        chase_target(g, pc, chaser, tx, ty);
        i64 ax, ay;
        steer_accel(g, chaser, tx, ty, 400.0, ax, ay);
        i64 ikx = 0, iky = 0;
        const i64 ddx = g.bx - g.px[chaser], ddy = g.by - g.py[chaser];
        if (g.cd[chaser] == 0 && ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH) {
            const double aimy = (g.py[1] > H * 0.5) ? (double)GY0 + 280.0 : (double)GY1 - 280.0;
            const double dx = -160.0 - (double)g.bx, dy = aimy - (double)g.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            const double kx_des = dx * (double)KMAX / dd, ky_des = dy * (double)KMAX / dd;
            ikx = -rnd(kx_des); iky = rnd(ky_des);
        }
        acts[chaser].ax = -ax; acts[chaser].ay = ay;
        acts[chaser].kx = ikx; acts[chaser].ky = iky;
    }
    {
        double tx, ty;
        if (model == 1 || (model == 2 && their_goal_threat)) chase_target(g, pc, kp, tx, ty);
        else opp_stance_target(g, tx, ty);
        i64 ax, ay;
        steer_accel(g, kp, tx, ty, 400.0, ax, ay);
        acts[kp].ax = -ax; acts[kp].ay = ay;
        // if this player is also in reach it may kick the ball away
        const i64 ddx = g.bx - g.px[kp], ddy = g.by - g.py[kp];
        if (g.cd[kp] == 0 && ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH) {
            const double aimy = (g.py[1] > H * 0.5) ? (double)GY0 + 280.0 : (double)GY1 - 280.0;
            const double dx = -160.0 - (double)g.bx, dy = aimy - (double)g.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            acts[kp].kx = -rnd(dx * (double)KMAX / dd);
            acts[kp].ky = rnd(dy * (double)KMAX / dd);
        }
    }
}

// leaf value based on the tuned v3 analytic value function (value_traj) evaluated on the
// exact-rolled-out leaf state.  This isolates the value of exact dynamics vs analytic ball paths.
static double leaf_planner(const Game& g) {
    State o;
    o.t = g.t; o.left = CFG.steps - g.t; o.my = g.score[0]; o.opp = g.score[1]; o.msg = 0;
    o.bx = g.bx; o.by = g.by; o.bvx = g.bvx; o.bvy = g.bvy;
    for (int i = 0; i < 4; ++i) o.pl[i] = PV{(double)g.px[i], (double)g.py[i], (double)g.pvx[i], (double)g.pvy[i], (int)g.cd[i]};
    Traj tr = build_traj(o.bx, o.by, o.bvx, o.bvy, 60);
    return value_traj(o, tr, 0);
}

static double leaf_value(const Game& g);
static inline double leaf_eval(const Game& g) {
#if MPC_LEAF == 1
    return leaf_planner(g);
#else
    return leaf_value(g);
#endif
}

static double leaf_value(const Game& g) {
    PathCache pc;
    pc.ensure(g, 56);
    const BallPred& bp = pc.bp;
    int t[4];
    for (int p = 0; p < 4; ++p) t[p] = reach_time(g, pc, p, 56);
    const int t_us = std::min(t[0], t[1]);
    const int t_opp = std::min(t[2], t[3]);
    if (bp.goal == 1) {
        g_tr_leaf_goal = 1; g_tr_leaf_gstep = bp.gstep; g_tr_topp = t_opp; g_tr_tus = t_us;
        if (t_opp >= bp.gstep) return MPC_GOAL_V - (double)bp.gstep * 8.0;
        const double pg = std::exp(-GOAL_DECAY * (double)(bp.gstep - t_opp));
        i64 qx, qy;
        bp_pos(bp, t_opp, g.bx, g.by, qx, qy);
        return pg * (MPC_GOAL_V - (double)bp.gstep * 8.0) + (1.0 - pg) * (-18000.0 + (double)qx);
    }
    if (bp.goal == -1) {
        g_tr_leaf_goal = -1; g_tr_leaf_gstep = bp.gstep; g_tr_topp = t_opp; g_tr_tus = t_us;
        if (t_us >= bp.gstep) return -MPC_GOAL_V * 1.15;
        return -95000.0 + (double)t_us * 40.0;
    }
    g_tr_leaf_goal = bp.goal; g_tr_leaf_gstep = bp.gstep; g_tr_topp = t_opp; g_tr_tus = t_us;
    int k = std::min(t_us, t_opp);
    if (k > 55) k = 55;
    i64 qx, qy;
    bp_pos(bp, k, g.bx, g.by, qx, qy);
    if (t_us < t_opp)
        return POSS_BASE + (double)qx + (double)std::min(t_opp - t_us, 24) * 110.0 - (double)t_us * 6.0;
    return -18000.0 + (double)qx * 0.9 - (double)std::min(t_us - t_opp, 24) * 55.0;
}

// Exact-engine rollout after a candidate kick at step 0, then base policies for both teams.
// kicker: 0 = forward slot, 1 = keeper slot; (kx,ky) = view-frame kick vector (0,0 = no kick).
struct Act0 { i64 ax = 0, ay = 0, kx = 0, ky = 0; bool has = false; };

static double eval_kick(const Game& base_g, const BallPred* ibp, int kicker, i64 kx, i64 ky, int H, int ext, int model,
                        const Act0* world = nullptr) {
    ++g_mpc_nroll;
    Game g = base_g;
    PathCache pc;
    if (ibp) {
        pc.bp = *ibp; pc.bx = base_g.bx; pc.by = base_g.by; pc.bvx = base_g.bvx; pc.bvy = base_g.bvy;
        pc.valid = true;
    }
    g_tr_term = 0;
    for (int step = 0; step < H; ++step) {
        pc.ensure(g, 26);
        Action acts[4];
        if (step == 0 && world && world[0].has) {
            // realistic first step: both players take their v3 step-0 actions (kicker's kick replaced by candidate)
            acts[0].ax = world[0].ax; acts[0].ay = world[0].ay; acts[0].kx = world[0].kx; acts[0].ky = world[0].ky;
            acts[1].ax = world[1].ax; acts[1].ay = world[1].ay; acts[1].kx = world[1].kx; acts[1].ky = world[1].ky;
            if (kicker == 0) { acts[0].kx = kx; acts[0].ky = ky; acts[1].kx = 0; acts[1].ky = 0; }
            else { acts[1].kx = kx; acts[1].ky = ky; acts[0].kx = 0; acts[0].ky = 0; }
        } else if (step == 0 && kicker == 0) {
            const i64 ddx = g.bx - g.px[0], ddy = g.by - g.py[0];
            const bool legal = (kx || ky) && g.cd[0] == 0 && (ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH);
            Action mv;
            fwd_policy(g, pc, mv, true);  // movement only
            if (legal) { acts[0].ax = mv.ax; acts[0].ay = mv.ay; acts[0].kx = kx; acts[0].ky = ky; acts[0].msg = 0; }
            else acts[0] = mv;
            keep_policy(g, pc, acts[1], false);
        } else if (step == 0 && kicker == 1) {
            const i64 ddx = g.bx - g.px[1], ddy = g.by - g.py[1];
            const bool legal = (kx || ky) && g.cd[1] == 0 && (ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH);
            Action mv;
            keep_policy(g, pc, mv, true);
            if (legal) { acts[1].ax = mv.ax; acts[1].ay = mv.ay; acts[1].kx = kx; acts[1].ky = ky; acts[1].msg = 0; }
            else acts[1] = mv;
            fwd_policy(g, pc, acts[0], false);
        } else {
            fwd_policy(g, pc, acts[0], false);
            keep_policy(g, pc, acts[1], false);
        }
        opp_policy(g, pc, acts, model);
        const int scored = g.step(acts);
        ++g_mpc_nodes;
        if (scored >= 0) { g_tr_term = scored == 0 ? 1 : -1; g_tr_steps = step + 1; return (scored == 0) ? MPC_GOAL_V : -MPC_GOAL_V; }
    }
    for (int e = 0; e < ext; ++e) {
        bool hot = false;
        for (int p = 0; p < 4 && !hot; ++p) {
            const i64 ddx = g.bx - g.px[p], ddy = g.by - g.py[p];
            if (g.cd[p] == 0 && ddx * ddx + ddy * ddy <= (i64)KREACH * KREACH) hot = true;
        }
        if (!hot) break;
        pc.ensure(g, 26);
        Action acts[4];
        fwd_policy(g, pc, acts[0], false);
        keep_policy(g, pc, acts[1], false);
        opp_policy(g, pc, acts, model);
        const int scored = g.step(acts);
        ++g_mpc_nodes;
        if (scored >= 0) { g_tr_term = scored == 0 ? 1 : -1; return (scored == 0) ? MPC_GOAL_V : -MPC_GOAL_V; }
    }
    return leaf_eval(g);
}

static Game make_sim_game(const State& o, int fi, int ki) {
    Game g(CFG, 0, 0, false);
    g.t = o.t;
    g.score[0] = o.my; g.score[1] = o.opp;
    g.bx = o.bx; g.by = o.by; g.bvx = o.bvx; g.bvy = o.bvy;
    const PV* slots[4] = {&o.pl[fi], &o.pl[ki], &o.pl[2], &o.pl[3]};
    for (int i = 0; i < 4; ++i) {
        g.px[i] = rnd(slots[i]->x); g.py[i] = rnd(slots[i]->y);
        g.pvx[i] = rnd(slots[i]->vx); g.pvy[i] = rnd(slots[i]->vy);
        g.cd[i] = slots[i]->cd;
    }
    g.msg[0] = g.msg[1] = g.msg[2] = g.msg[3] = 0;
    g.last_kick_t = o.t;
    g.touch_mask = 0;
    g.over = false;
    return g;
}

// v3 decision for one of our slots given a canonical sim game (used for realistic step-0 actions)
static Decision v3_decide_game(const Game& h, int slot) {
    const int save = IDX;
    IDX = slot;
    State st;
    st.t = h.t; st.left = CFG.steps - h.t; st.my = h.score[0]; st.opp = h.score[1]; st.msg = 0;
    st.bx = h.bx; st.by = h.by; st.bvx = h.bvx; st.bvy = h.bvy;
    st.pl[0] = PV{(double)h.px[slot], (double)h.py[slot], (double)h.pvx[slot], (double)h.pvy[slot], (int)h.cd[slot]};
    st.pl[1] = PV{(double)h.px[1 - slot], (double)h.py[1 - slot], (double)h.pvx[1 - slot], (double)h.pvy[1 - slot], (int)h.cd[1 - slot]};
    st.pl[2] = PV{(double)h.px[2], (double)h.py[2], (double)h.pvx[2], (double)h.pvy[2], (int)h.cd[2]};
    st.pl[3] = PV{(double)h.px[3], (double)h.py[3], (double)h.pvx[3], (double)h.pvy[3], (int)h.cd[3]};
    Decision dd;
    think_planner(st, dd);
    IDX = save;
    return dd;
}

static void search_kick_override(const State& o, Decision& d) {
    const int fi = (IDX == 0) ? 0 : 1, ki = 1 - fi;
    Game base = make_sim_game(o, fi, ki);
    const i64 r2 = (i64)KREACH * KREACH;
    const i64 df0 = (base.bx - base.px[0]) * (base.bx - base.px[0]) + (base.by - base.py[0]) * (base.by - base.py[0]);
    const i64 dk0 = (base.bx - base.px[1]) * (base.bx - base.px[1]) + (base.by - base.py[1]) * (base.by - base.py[1]);
    int kicker = -1;
    if (base.cd[0] == 0 && df0 <= r2) kicker = 0;
    else if (base.cd[1] == 0 && dk0 <= r2) kicker = 1;
#ifdef MPC_NO_KEEPER_KICK
    if (kicker == 1) return;
#endif
    if (kicker < 0) return;
    if (kicker != ((IDX == 0) ? 0 : 1)) return;  // only the process owning the kicker searches
    const auto t0 = std::chrono::steady_clock::now();
    ++g_mpc_rollouts;
    PathCache pc0;
    pc0.ensure(base, 60);
    i64 cx[48], cy[48];
    int nc = 0;
    auto add = [&](i64 kx, i64 ky) {
        if (!kx && !ky) return;
        for (int i = 0; i < nc; ++i) if (cx[i] == kx && cy[i] == ky) return;
        if (nc < 48) { cx[nc] = kx; cy[nc] = ky; ++nc; }
    };
    add(d.kx, d.ky);  // v3's own choice is always a candidate
    for (int i = 0; i < g_pk_n && i < MPC_POOL; ++i) add(g_pk_kx[i], g_pk_ky[i]);
    if (kicker == 0) {
        const int gyc = (int)(GY1 - GY0);
        for (int i = 0; i < 4; ++i) {
            const double ay = (double)GY0 + 300.0 + (double)(gyc - 600) * (double)i / 3.0;
            const double dx = (double)W + 140.0 - (double)base.bx, dy = ay - (double)base.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            add(rnd(dx * (double)KMAX / dd), rnd(dy * (double)KMAX / dd));
        }
        for (int i = 0; i < 2; ++i) {
            const double ay = (double)GY0 + 420.0 + (double)(gyc - 840) * (double)i;
            const double ty = (ay < H * 0.5) ? -ay : 2.0 * H - ay;
            const double dx = (double)W + 150.0 - (double)base.bx, dy = ty - (double)base.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            add(rnd(dx * (double)KMAX / dd), rnd(dy * (double)KMAX / dd));
        }
        for (int ti = 0; ti < 2; ++ti) {
            const int n = (ti == 0) ? 7 : 12;
            const double tx = (double)base.px[1] + (double)base.pvx[1] * INERTIA[n];
            const double ty = (double)base.py[1] + (double)base.pvy[1] * INERTIA[n];
            const double dx = tx - (double)base.bx, dy = ty - (double)base.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            const double scale = (1.0 - std::pow(0.97, (double)n)) / 0.03;
            double pw = dd / std::max(1.0, scale);
            if (pw < 220.0) pw = 220.0;
            if (pw > (double)KMAX) pw = (double)KMAX;
            add(rnd(dx * pw / dd), rnd(dy * pw / dd));
        }
        add(rnd((double)W * 0.85 - (double)base.bx), rnd(H * 0.5 - (double)base.by));
        add(rnd((double)W * 0.62 - (double)base.bx), rnd((base.by < H * 0.5 ? H * 0.85 : H * 0.15) - (double)base.by));
        {
            const double dx = (double)W + 140.0 - (double)base.bx, dy = H * 0.5 - (double)base.by;
            const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            add(rnd(dx * 300.0 / dd), rnd(dy * 300.0 / dd));
            add(rnd(dx * 470.0 / dd), rnd(dy * 470.0 / dd));
        }
        for (int i = 0; i < 8; ++i) {
            const double a2 = 2.0 * M_PI * (double)i / 8.0;
            add(rnd(std::cos(a2) * (double)KMAX), rnd(std::sin(a2) * (double)KMAX));
        }
    } else {
        const double tx = (double)W * 0.70, ty = (base.by < H * 0.5) ? H * 0.72 : H * 0.28;
        const double dx = tx - (double)base.bx, dy = ty - (double)base.by;
        const double dd = std::max(1.0, std::sqrt(dx * dx + dy * dy));
        add(rnd(dx * (double)KMAX / dd), rnd(dy * (double)KMAX / dd));
        const double dx2 = (double)W * 0.5 - (double)base.bx, dy2 = H * 0.5 - (double)base.by;
        const double dd2 = std::max(1.0, std::sqrt(dx2 * dx2 + dy2 * dy2));
        add(rnd(dx2 * (double)KMAX / dd2), rnd(dy2 * (double)KMAX / dd2));
    }
    // realistic step-0 joint actions: our v3 decision + the other player's v3 decision
    Act0 world[2];
    if (MPC_JOINT0) {
        const int my = (IDX == 0) ? 0 : 1;
        world[my].ax = d.ax; world[my].ay = d.ay; world[my].kx = d.kx; world[my].ky = d.ky; world[my].has = true;
        const int other = 1 - my;
        const i64 odx = base.bx - base.px[other], ody = base.by - base.py[other];
        const bool other_can_kick = base.cd[other] == 0 && (odx * odx + ody * ody <= (i64)KREACH * KREACH);
        if (!other_can_kick) {  // avoid v3's expensive second-touch path here
            const Decision dod = v3_decide_game(base, other);
            world[other].ax = dod.ax; world[other].ay = dod.ay; world[other].kx = 0; world[other].ky = 0;
            world[other].has = true;
        }
    }
    const Act0* wp = (world[0].has && world[1].has) ? world : nullptr;
    const double v_base = eval_kick(base, &pc0.bp, kicker, d.kx, d.ky, MPC_H, MPC_EXT, MPC_OPP_MODEL, wp);
    int besti = -1;
    double best = -1e18;
    for (int i = 0; i < nc; ++i) {
        const double v = eval_kick(base, &pc0.bp, kicker, cx[i], cy[i], MPC_H, MPC_EXT, MPC_OPP_MODEL, wp);
#ifdef MPC_OPP_MODEL_B
        const double vb = eval_kick(base, &pc0.bp, kicker, cx[i], cy[i], MPC_H, MPC_EXT, MPC_OPP_MODEL_B, wp);
        const double vv = 0.5 * (v + vb);
#else
        const double vv = v;
#endif
        if (vv > best) { best = vv; besti = i; }
        const auto dt = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (dt > MPC_TIME_GUARD_MS) break;
    }
    const double v_nokick = eval_kick(base, &pc0.bp, kicker, 0, 0, MPC_H, MPC_EXT, MPC_OPP_MODEL, wp);
    g_dbg_nf = nc; g_dbg_H = MPC_H; g_dbg_fkick = 1; g_dbg_bestk = 0;
    if (besti >= 0 && (cx[besti] != d.kx || cy[besti] != d.ky) && best > v_base + MPC_MARGIN) {
#ifdef MPC_TRACE_OVERRIDES
        {
            Traj ta = build_traj(base.bx, base.by, d.kx, d.ky, 45);
            Traj tb = build_traj(base.bx, base.by, cx[besti], cy[besti], 45);
            std::fprintf(stderr, "OV t=%lld kicker=%d v3=(%lld,%lld g%d) v=%.0f -> (%lld,%lld g%d) v=%.0f nf=%d ball=(%lld,%lld)\n",
                         (long long)base.t, kicker, (long long)d.kx, (long long)d.ky, ta.goal, v_base,
                         (long long)cx[besti], (long long)cy[besti], tb.goal, best, nc,
                         (long long)base.bx, (long long)base.by);
        }
#endif
        d.kx = cx[besti]; d.ky = cy[besti];
        ++g_mpc_overrides;
        g_dbg_bestv = best; g_dbg_bestf = besti;
    } else if (v_nokick > v_base + MPC_MARGIN && (d.kx || d.ky)) {
        d.kx = 0; d.ky = 0;
        ++g_mpc_overrides; ++g_mpc_nokick_ov;
        g_dbg_bestv = v_nokick; g_dbg_bestf = -1;
    } else {
        g_dbg_bestv = v_base; g_dbg_bestf = -1;
    }
    const auto dt = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    g_mpc_us += dt;
}


// ================= P4: direct kickoff-shot defence (task-15) =================
namespace p4 {
#ifndef P4_STEPS
#define P4_STEPS 25
#endif
#ifndef P4_VMIN
#define P4_VMIN 700.0           // observed shot speed floor (dshot: |v|~776)
#endif
#ifndef P4_KYMIN
#define P4_KYMIN 90.0           // lateral component floor (excludes kit-bot axis-aligned direct kicks)
#endif
#ifndef P4_AIMX
#define P4_AIMX 250.0           // their direct shots aim at (W+250, post) in their frame -> x=-250 in ours
#endif
#ifndef P4_AIMTOL
#define P4_AIMTOL 150.0         // tolerance of the projected crossing at the aim line
#endif
#ifndef P4_DBG
#define P4_DBG 0
#endif
static bool g_on = false;
static long long g_t0 = -1;
static int g_my0 = 0, g_opp0 = 0, g_class = 0;   // 0 none, 2 direct

static inline bool is_opp_restart(const State& o) {
    if (o.bvx != 0 || o.bvy != 0) return false;
    if (o.bx != CFG.w / 2) return false;
    if (o.pl[0].vx != 0 || o.pl[0].vy != 0 || o.pl[1].vx != 0 || o.pl[1].vy != 0) return false;
    const i64 x0 = (IDX == 0) ? (i64)o.pl[0].x : (i64)o.pl[1].x;
    const i64 x1 = (IDX == 0) ? (i64)o.pl[1].x : (i64)o.pl[0].x;
    if (x0 != CFG.w / 2 - CFG.ko_front) return false;
    if (x1 != CFG.ko_back) return false;
    if ((i64)o.pl[2].x != CFG.w / 2 + CFG.rp + CFG.rb + 50) return false;
    if ((i64)o.pl[3].x != CFG.w - CFG.ko_back) return false;
    const i64 backy = (IDX == 0) ? (i64)o.pl[1].y : (i64)o.pl[0].y;
    if (backy != (i64)o.pl[3].y) return false;
    if (o.pl[0].cd != 0 || o.pl[1].cd != 0) return false;
    return true;
}

static inline void tick(const State& o) {
    if (is_opp_restart(o)) {
        g_on = true; g_t0 = o.t; g_class = 0;
        g_my0 = (int)o.my; g_opp0 = (int)o.opp;
        return;
    }
    if (!g_on) return;
    if ((int)o.my != g_my0 || (int)o.opp != g_opp0 || o.t - g_t0 > P4_STEPS) { g_on = false; g_class = 0; return; }
    if (g_class == 0 && o.t - g_t0 == 1) {
        // classify THEIR kick0 from the observed ball velocity at dt1 (our frame; their attack = -x)
        const double vx = (double)o.bvx, vy = (double)o.bvy;
        const double v = std::hypot(vx, vy);
        const double bx = (double)o.bx, by = (double)o.by;
        if (vx < -1.0 && v >= P4_VMIN && std::fabs(vy) >= P4_KYMIN && bx > 3000.0) {
            // project the shot line to x = -250 (their aim line: (W+250, post) in their frame)
            const double tt = (bx + P4_AIMX) / (-vx);
            const double yaim = by + vy * tt;
            const double gy0 = (double)GY0 + 160.0, gy1 = (double)GY1 - 160.0;   // their post aims
            const bool aimed = std::fabs(yaim - gy0) <= P4_AIMTOL || std::fabs(yaim - gy1) <= P4_AIMTOL;
            if (aimed) { g_class = 2;
#if P4_DBG
                std::fprintf(stderr, "P4_DIRECT t=%lld v=(%.0f,%.0f) yaim=%.0f\n", (long long)o.t, vx, vy, yaim);
#endif
            }
        }
    }
}

// keeper to the predicted crossing/intercept point, front blocks the trajectory; movement only
static inline void override_move(const State& o, Decision& d) {
    if (!g_on || g_class != 2) return;
    Traj tr = build_traj(o.bx, o.by, o.bvx, o.bvy, 40);
    if (tr.goal != -1) return;   // ball not goal-bound any more
    const int L = (int)tr.p.size();
    const V2& q = tr.p[std::min(std::max(tr.gstep, 0), L - 1)];
    const PV me = o.pl[0];
    const int tau = tau_of(me, tr, tr.gstep + 2, 0);
    if (IDX == 1) {
        if (tau <= tr.gstep + 1 && tau < L) steer(o.pl[0], tr.p[tau].x, tr.p[tau].y, 0.0, 0.0, 400.0, d);
        else {
            const double gy = std::min(std::max(q.y, (double)GY0 + 160.0), (double)GY1 - 160.0);
            steer(o.pl[0], 360.0, gy, 0.0, 0.0, 400.0, d);
        }
    } else if (IDX == 0) {
        if (tau <= tr.gstep + 1 && tau < L) steer(o.pl[0], tr.p[tau].x, tr.p[tau].y, 0.0, 0.0, 400.0, d);
        else {
            int n = 0;
            while (n + 1 < L && tr.p[n].x > 3200.0) ++n;
            steer(o.pl[0], tr.p[n].x, tr.p[n].y, 0.0, 0.0, 400.0, d);
        }
    }
}
}  // namespace p4

static void normal_think(const State& o, Decision& d) {
    if (spl::restart_action(o, d)) return;
    think_planner(o, d);
#if MPC_ON
    if (!(o.bvx == 0 && o.bvy == 0 && o.bx == W / 2)) search_kick_override(o, d);
#endif
}


static void think(const State& o, Decision& d) {
    normal_think(o, d);
    p4::tick(o);
    if (p4::g_on) p4::override_move(o, d);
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