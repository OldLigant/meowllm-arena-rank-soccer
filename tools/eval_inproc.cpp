// eval_inproc.cpp — 单进程内评测：把被测 bot 源码直接编进来（无 arena、无 IPC），对手用 train/bots.hpp。
// 用法: eval_inproc <opp_name> <steps> <seed_base> <count> [mirror]
// 输出:  <seed> <swap> <gf> <ga> <digest>
#ifndef BOT_SRC
#define BOT_SRC "src/planner.cpp"
#endif
// 可选：运行时参数头（sweep.py --runtime 生成）。必须在 bot 源码之前 include，
// 这样 bot 里的 #ifndef NAME / #define NAME 默认值块会被跳过，NAME 宏展开成读环境变量的变量。
#ifdef PARAM_HDR
#include PARAM_HDR
#endif
#define main bot_main_unused
#include BOT_SRC
#undef main

#include "train/bots.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: eval_inproc <opp> <steps> <seed_base> <count> [mirror]\n"); return 2; }
    const char* opp_name = argv[1];
    const long long steps = std::atoll(argv[2]);
    const unsigned long long seed0 = std::strtoull(argv[3], nullptr, 10);
    const int count = std::atoi(argv[4]);
    const int mirror = argc > 5 ? std::atoi(argv[5]) : 0;

    soccer::Config cfg;
    cfg.steps = steps;
#ifndef SOCCER_OBSERVATION_POLICY
    W = cfg.w; H = cfg.h; GY0 = cfg.gy0(); GY1 = cfg.gy1();
    RP = cfg.rp; RB = cfg.rb; ACC = cfg.acc_max;
    KMAX = cfg.kick_max; KREACH = cfg.kick_reach; CDMAX = cfg.kick_cooldown;
    CFG = cfg;
    init_tables();
#endif

    for (int i = 0; i < count; ++i) {
        for (int swap = 0; swap <= (mirror ? 1 : 0); ++swap) {
            const unsigned long long seed = seed0 + i;
            soccer::Game g(cfg, seed, 0, false);
            // 对手每个球员一个独立实例（arena 里是 4 个独立进程，bot 是有状态的）
#ifdef SOCCER_OBSERVATION_POLICY
            SOCCER_OBSERVATION_POLICY seats[2] = {SOCCER_OBSERVATION_POLICY(cfg), SOCCER_OBSERVATION_POLICY(cfg)};
#endif
            std::unique_ptr<sbot::Bot> opps[2];
            for (int k = 0; k < 2; ++k) opps[k].reset(sbot::make_bot(opp_name, cfg));
            if (!opps[0] || !opps[1]) { std::fprintf(stderr, "unknown opp %s\n", opp_name); return 3; }
            while (!g.over) {
                soccer::Action acts[4];
                for (int p = 0; p < 4; ++p) {
                    const soccer::Obs o = g.observe(p);
                    const bool mine = swap ? (p >= 2) : (p < 2);
                    if (mine) {
#ifdef SOCCER_OBSERVATION_POLICY
                        acts[p] = seats[o.idx].act(o);
#else
                        IDX = p % 2;
                        State st;
                        st.t = o.t; st.left = o.left; st.my = o.my_score; st.opp = o.opp_score; st.msg = o.mate_msg;
                        st.bx = o.bx; st.by = o.by; st.bvx = o.bvx; st.bvy = o.bvy;
                        for (int k = 0; k < 4; ++k)
                            st.pl[k] = PV{(double)o.pl[k].x, (double)o.pl[k].y, (double)o.pl[k].vx, (double)o.pl[k].vy, (int)o.pl[k].cd};
                        Decision d;
                        think(st, d);
                        if (getenv("DUMP") && g.t < 2) std::fprintf(stderr, "t=%lld p=%d obs bx=%lld by=%lld me=(%.0f,%.0f) -> a=(%lld,%lld) k=(%lld,%lld)\n", (long long)g.t, p, (long long)o.bx, (long long)o.by, st.pl[0].x, st.pl[0].y, (long long)d.ax, (long long)d.ay, (long long)d.kx, (long long)d.ky);
                        acts[p].ax = d.ax; acts[p].ay = d.ay; acts[p].kx = d.kx; acts[p].ky = d.ky; acts[p].msg = d.msg;
#endif
                    } else {
                        const int slot = swap ? p : (p - 2);
                        const sbot::Act a = opps[slot]->act(o);
                        acts[p].ax = a.ax; acts[p].ay = a.ay; acts[p].kx = a.kx; acts[p].ky = a.ky; acts[p].msg = a.msg;
                    }
                }
                g.step(acts);
            }
            const int me = swap ? 1 : 0;
            std::printf("%llu %d %d %d %s\n", seed, swap, (int)g.score[me], (int)g.score[1 - me], g.digest().c_str());
        }
    }
    return 0;
}
