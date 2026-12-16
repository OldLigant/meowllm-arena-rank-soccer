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

static void think(const State& o, Decision& d) {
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
