// goal_explain.cpp — 失球解释器（失球归因工具）
//
// 对每一个"对手进球"，从进球步起向前扫描 window 步内我方两名球员的替代动作：
// 从快照 fork，把我方某一名球员在第 t 步的动作换掉，之后按 --our-mode 推进：
//   recorded（默认，无需 bot 源码）：我方后续动作也照回放（开环）；
//   policy（编译时给出提供 SOCCER_OBSERVATION_POLICY 的 bot 源码）：我方闭环重新决策。
// 对手默认照回放（黑箱对手只能用记录动作），也可 --opp-mode greedy 换成内置替身。
// 推进到 t_goal + extra，看这球是否仍然发生。
// 输出每球的 t_first（最早还能救回来的时刻）、t*（最晚还能救回来的时刻）与 t* 处的 top-K 替代动作。
//
// 与早期一次性探针相比：1) 扫描整个窗口里的我方动作（含无球走位），而不只是最后一脚；
// 2) 支持闭环策略（需要 bot 导出 SOCCER_OBSERVATION_POLICY）；3) 枚举"可踢方向×力度 +
// 加速度方向"，并按"离我方原动作有多远"排序，输出最容易落地的替代动作。
//
// 开环/回放模式编译无需 bot 源码（G1 发布快照即用此模式）：
//   g++ -std=c++17 -O2 -Icontestant-kit tools/goal_explain.cpp -o /tmp/goal_explain
// 闭环（policy）模式要求 bot 源码导出 SOCCER_OBSERVATION_POLICY；G1 快照不导出该宏：
//   g++ -std=c++17 -O2 -Icontestant-kit -DBOT_SRC='"/abs/path/to/your_bot.cpp"'
//       tools/goal_explain.cpp -o /tmp/goal_explain_policy
//
// 用法：
//   /tmp/goal_explain <replay.txt> [--our A|B] [--our-mode policy|recorded]
//        [--window 150] [--stride 4] [--extra 40] [--kick-dirs 12] [--powers 400,600,800]
//        [--accel-dirs 8] [--rel-ball 3000] [--rel-goal 2600] [--top 3]
//        [--goal N] [--json out.json] [--no-verify] [--quiet]
//
// 坐标约定：所有打印出来的位置/踢球向量都是**场地坐标**（与回放 S 行、EV kick 一致），
// 内部传给引擎前会按球队翻转成"自己向右进攻"的视角。
//
// 已知的解释边界（写给下一个 agent）：
//   - 对手开环时继续执行原轨迹动作。t* 只适用于这个反事实设定，需用真实策略闭环复核。
//   - 引擎是整数、阶跃的：单个替代动作可能落在阈值平台上，所以 t* 处会给出多个候选，
//     候选数（n_prevent）本身是稳健性的粗指标。
//   - 步内先处理踢球再处理移动。进球步的移动仍可改变随后发生的球员碰撞与进球判定。
#include "soccer.hpp"

#ifdef BOT_SRC
#define main bot_main_unused
#include BOT_SRC
#undef main

#ifndef SOCCER_OBSERVATION_POLICY
#error "BOT_SRC 必须提供 SOCCER_OBSERVATION_POLICY（策略类），本工具需要进程内调用我方策略"
#endif
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

using soccer::i64;
#ifdef BOT_SRC
using Policy = SOCCER_OBSERVATION_POLICY;
constexpr bool has_policy = true;
#else
struct Policy {
    explicit Policy(const soccer::Config&) {}
    soccer::Action act(const soccer::Obs&) { return {}; }
};
constexpr bool has_policy = false;
#endif

// ------------------------------------------------------------------ 回放解析

struct RepState {
    i64 s0 = 0, s1 = 0, bx = 0, by = 0, bvx = 0, bvy = 0;
    i64 p[4][5] = {};
};

struct RepEvent {
    i64 t = 0;
    std::string kind;
    i64 v[6] = {0, 0, 0, 0, 0, 0};
    int n = 0;
};

struct Replay {
    soccer::Config cfg;
    unsigned long long seed = 1;
    int first_kick = 0;
    std::string name[4];
    char team[4] = {'?', '?', '?', '?'};
    std::vector<RepState> S;                        // S[t] = 第 t 步开始时的完整状态
    std::vector<std::array<soccer::Action, 4>> acts; // acts[t][p]，p 视角（自己向右进攻）
    std::vector<RepEvent> evs;
    bool has_end = false;
    i64 end_s0 = 0, end_s1 = 0;
    std::string end_digest;
};

bool parse_replay(std::istream& in, Replay& r, bool verify, std::string& err) {
    bool has_header = false, has_cfg = false, has_seed = false, has_first_kick = false;
    int line_number = 0;
    auto invalid = [&](const std::string& field) {
        err = "回放第 " + std::to_string(line_number) + " 行的 " + field + " 无效";
        return false;
    };
    std::string line;
    while (std::getline(in, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "SOCCER2V2-REPLAY 2") {
            has_header = true;
            continue;
        }
        if (line.rfind("CFG ", 0) == 0) {
            std::istringstream ss(line.substr(4));
            std::string tok;
            while (ss >> tok) {
                const auto eq = tok.find('=');
                if (eq == std::string::npos) continue;
                r.cfg.set(tok.substr(0, eq), tok.substr(eq + 1));
            }
            has_cfg = true;
        } else if (line.rfind("SEED ", 0) == 0) {
            std::istringstream ss(line.substr(5));
            if (!(ss >> r.seed) || line[5] == '-' || !(ss >> std::ws).eof()) return invalid("SEED");
            has_seed = true;
        } else if (line.rfind("FIRST_KICK ", 0) == 0) {
            std::istringstream ss(line.substr(11));
            if (!(ss >> r.first_kick) || (r.first_kick != 0 && r.first_kick != 1) || !(ss >> std::ws).eof())
                return invalid("FIRST_KICK");
            has_first_kick = true;
        } else if (line.rfind("PLAYER ", 0) == 0) {
            std::istringstream ss(line.substr(7));
            int idx = -1;
            std::string team;
            int seat = 0;
            ss >> idx >> team >> seat;
            if (idx < 0 || idx > 3) continue;
            std::string rest;
            std::getline(ss, rest);
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.erase(rest.begin());
            r.team[idx] = team.empty() ? '?' : team[0];
            r.name[idx] = rest;
        } else if (line.rfind("S ", 0) == 0) {
            std::istringstream ss(line.substr(2));
            i64 t = 0;
            RepState s;
            ss >> t >> s.s0 >> s.s1 >> s.bx >> s.by >> s.bvx >> s.bvy;
            for (int p = 0; p < 4; ++p)
                for (int k = 0; k < 5; ++k) ss >> s.p[p][k];
            if (!ss || !(ss >> std::ws).eof() || t != (i64)r.S.size()) return invalid("S");
            r.S.push_back(s);
        } else if (line.rfind("EV ", 0) == 0) {
            std::istringstream ss(line.substr(3));
            RepEvent e;
            ss >> e.t >> e.kind;
            while (e.n < 6 && (ss >> e.v[e.n])) ++e.n;
            if (e.kind.empty() || e.t < 0 || e.t > std::numeric_limits<int>::max() ||
                (e.kind == "goal" && (e.n != 5 || e.v[0] < 0 || e.v[0] > 1)))
                return invalid("EV");
            r.evs.push_back(e);
        } else if (line.rfind("END ", 0) == 0) {
            std::istringstream ss(line.substr(4));
            if (r.has_end || !(ss >> r.end_s0 >> r.end_s1 >> r.end_digest) || !(ss >> std::ws).eof())
                return invalid("END");
            r.has_end = true;
        } else if (!line.empty() && line.front() >= '0' && line.front() <= '9') {
            std::istringstream as(line);
            i64 t;
            if (!(as >> t) || t != (i64)r.acts.size()) return invalid("动作步号");
            std::array<soccer::Action, 4> a{};
            for (auto& act : a) {
                char bar;
                if (!(as >> bar >> act.ax >> act.ay >> act.kx >> act.ky >> act.msg) || bar != '|')
                    return invalid("动作字段");
            }
            if (!(as >> std::ws).eof()) return invalid("动作字段");
            r.acts.push_back(a);
        }
    }
    if (in.bad()) { err = "读取回放失败"; return false; }
    if (r.acts.empty()) { err = "回放里没有任何动作行"; return false; }
    if (verify && (!has_header || !has_cfg || !has_seed || !has_first_kick || !r.has_end)) {
        err = "回放缺少 SOCCER2V2-REPLAY 2、CFG、SEED、FIRST_KICK 或 END 行";
        return false;
    }
    if (verify && ((i64)r.acts.size() != r.cfg.steps || r.S.size() != r.acts.size() + 1)) {
        err = "回放不完整：需要 STEPS 个动作与 STEPS+1 个 S 状态";
        return false;
    }
    if (r.cfg.steps > std::numeric_limits<int>::max() || r.cfg.steps <= 0 || r.cfg.w <= 0 || r.cfg.h <= 0 ||
        r.cfg.jitter < 0 || r.cfg.acc_max <= 0 ||
        r.cfg.kick_max <= 0 || r.cfg.pf_d <= 0 || r.cfg.bf_d <= 0 || r.cfg.e_wall_d <= 0 ||
        r.cfg.e_ball_d <= 0 || r.cfg.e_pp_d <= 0) {
        err = "回放 CFG 中的场长、动作上限或物理分母无效";
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ 选项

struct Options {
    std::string replay;
    int our = -1;              // -1 = 自动识别
    bool our_policy = has_policy;
    int window = 150;
    int stride = 4;
    int extra = 40;
    int kick_dirs = 12;
    std::vector<i64> powers{400, 600, 800};
    int accel_dirs = 8;
    i64 rel_ball = 3000;
    i64 rel_goal = 2600;
    int top = 3;
    int goal = -1;             // 只解释第 N 个失球（0 起）
    std::string json;
    bool verify = true;
    bool quiet = false;
    bool debug = false;
    bool opp_greedy = false;   // true = 对手用内置进攻型替身，false = 照回放
    int audit = 0;             // >0 = fork 自检：从每个 t0 fork 跑 N 步，与回放 S 行对拍
};

void usage() {
    std::fprintf(stderr,
        "usage: goal_explain <replay.txt> [--our A|B] [--our-mode policy|recorded] [--opp-mode replay|greedy]\n"
        "       [--window 150] [--stride 4] [--extra 40] [--kick-dirs 12] [--powers 400,600,800]\n"
        "       [--accel-dirs 8] [--rel-ball 3000] [--rel-goal 2600] [--top 3]\n"
        "       [--goal N] [--json out.json] [--audit N] [--no-verify] [--quiet]\n");
}

bool parse_args(int argc, char** argv, Options& o) {
    if (argc < 2) return false;
    o.replay = argv[1];
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "缺参数: %s\n", name); std::exit(2); }
            return argv[++i];
        };
        if (a == "--our") {
            const std::string v = next("--our");
            if (v != "A" && v != "B" && v != "0" && v != "1") return false;
            o.our = (v == "A" || v == "0") ? 0 : 1;
        }
        else if (a == "--our-mode") {
            const std::string v = next("--our-mode");
            if (v != "recorded" && v != "policy") return false;
            o.our_policy = (v == "policy");
        }
        else if (a == "--opp-mode") {
            const std::string v = next("--opp-mode");
            if (v != "replay" && v != "greedy") return false;
            o.opp_greedy = (v == "greedy");
        }
        else if (a == "--window") o.window = std::atoi(next("--window"));
        else if (a == "--stride") o.stride = std::max(1, std::atoi(next("--stride")));
        else if (a == "--extra") o.extra = std::atoi(next("--extra"));
        else if (a == "--kick-dirs") o.kick_dirs = std::max(0, std::atoi(next("--kick-dirs")));
        else if (a == "--accel-dirs") o.accel_dirs = std::max(0, std::atoi(next("--accel-dirs")));
        else if (a == "--powers") {
            o.powers.clear();
            std::istringstream ss(next("--powers"));
            std::string tok;
            while (std::getline(ss, tok, ',')) if (!tok.empty()) o.powers.push_back(std::atoll(tok.c_str()));
        }
        else if (a == "--rel-ball") o.rel_ball = std::atoll(next("--rel-ball"));
        else if (a == "--rel-goal") o.rel_goal = std::atoll(next("--rel-goal"));
        else if (a == "--top") o.top = std::max(1, std::atoi(next("--top")));
        else if (a == "--goal") o.goal = std::atoi(next("--goal"));
        else if (a == "--json") o.json = next("--json");
        else if (a == "--audit") o.audit = std::max(1, std::atoi(next("--audit")));
        else if (a == "--debug") o.debug = true;
        else if (a == "--no-verify") o.verify = false;
        else if (a == "--quiet") o.quiet = true;
        else { std::fprintf(stderr, "未知参数: %s\n", a.c_str()); return false; }
    }
    std::sort(o.powers.begin(), o.powers.end());
    o.powers.erase(std::unique(o.powers.begin(), o.powers.end()), o.powers.end());
    return o.window >= 0 && o.extra >= 0 && o.rel_ball >= 0 && o.rel_goal >= 0;
}

// ------------------------------------------------------------------ 工具

struct Snap {
    soccer::Game g;
    Policy seat0;
    Policy seat1;
};

struct Cand {
    int t = 0;
    int p = 0;               // 绝对球员号
    soccer::Action act;      // 场地坐标
    double dist = 0;         // 与我方原动作的归一化 L1 距离
    std::string kind;        // "base" / "nokick" / "kick" / "accel"
    int opp_goal_step = -1;  // 分支里对手进球的步号（-1 = 没进）
};

i64 sqr(i64 v) { return v * v; }

double action_dist(const soccer::Action& a, const soccer::Action& b, const soccer::Config& cf) {
    const double da = double(std::llabs(a.ax - b.ax) + std::llabs(a.ay - b.ay)) / double(cf.acc_max);
    const double dk = double(std::llabs(a.kx - b.kx) + std::llabs(a.ky - b.ky)) / double(cf.kick_max);
    return da + dk;
}

// 场地坐标 <-> 球员自己的视角（自己向右进攻）。step() 内部会替 1 队翻转 ax/kx，
// 所以这个变换是对合的：同一个函数既能正着也能反着用。
soccer::Action flip_view(const soccer::Action& a_in, int p) {
    soccer::Action a = a_in;
    if (p / 2 == 1) { a.ax = -a.ax; a.kx = -a.kx; }
    return a;
}

std::string fmt_act(const soccer::Action& a) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "(ax %lld, ay %lld | kx %lld, ky %lld)", (long long)a.ax, (long long)a.ay,
                  (long long)a.kx, (long long)a.ky);
    return buf;
}

std::string json_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (static_cast<unsigned char>(c) < 32) {
            char escaped[7];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", unsigned(static_cast<unsigned char>(c)));
            o += escaped;
        }
        else o += c;
    }
    return o;
}

bool matches_recorded(const soccer::Action& a, const soccer::Action& b, const soccer::Config& cf) {
    const soccer::Action shown = a.ok && soccer::Game::action_in_range(a) ? a : soccer::Action{};
    const i64 msg = shown.msg >= 0 && shown.msg <= cf.msg_max ? shown.msg : 0;
    return shown.ax == b.ax && shown.ay == b.ay && shown.kx == b.kx && shown.ky == b.ky && msg == b.msg;
}

// 内置的"进攻型替身"对手：黑箱对手没有源码时，用它代替"照回放"。
// 行为很粗：能踢就找一条能直接进球的线（predict_ball 判定，取最快进球），找不到就朝对方门中心全力踢；
// 不能踢就全速追球。它不是任何真实对手的模型，只保证"对手会主动再射一次"，
// 因此"化解"必须经得起一个会重新进攻的对手——这正是照回放做不到的。
struct GreedyOpp {
    const soccer::Config* cf = nullptr;
    soccer::Action act(const soccer::Game& g, int p) const {
        const soccer::Config& c = *cf;
        const bool flip = (p / 2 == 1);
        soccer::Action a;  // 场地坐标，最后转成球员自己视角
        const i64 dx = g.bx - g.px[p], dy = g.by - g.py[p];
        const bool can = g.cd[p] == 0 && dx * dx + dy * dy <= c.kick_reach * c.kick_reach;
        if (can) {
            const int want = flip ? -1 : +1;  // 0 队攻右门，1 队攻左门
            int best_len = 1 << 30;
            i64 bkx = 0, bky = 0;
            std::vector<soccer::BallPt> tr;
            for (int d = 0; d < 24; ++d) {
                const double ang = 2.0 * M_PI * d / 24.0;
                const i64 kx = (i64)std::llround(std::cos(ang) * double(c.kick_max));
                const i64 ky = (i64)std::llround(std::sin(ang) * double(c.kick_max));
                const int r = soccer::predict_ball(c, g.bx, g.by, kx, ky, 60, tr);
                if (r == want && (int)tr.size() < best_len) { best_len = (int)tr.size(); bkx = kx; bky = ky; }
            }
            if (best_len < (1 << 30)) { a.kx = bkx; a.ky = bky; }
            else {
                const i64 tx = flip ? 0 : c.w, ty = c.h / 2;
                i64 vx = tx - g.bx, vy = ty - g.by;
                double n = std::sqrt(double(vx) * double(vx) + double(vy) * double(vy));
                if (n < 1.0) { vx = 1; vy = 0; n = 1.0; }
                a.kx = (i64)std::llround(double(vx) / n * double(c.kick_max));
                a.ky = (i64)std::llround(double(vy) / n * double(c.kick_max));
            }
        }
        std::vector<soccer::BallPt> tr;
        soccer::predict_ball(c, g.bx, g.by, g.bvx, g.bvy, 3, tr);
        const i64 tx = tr.empty() ? g.bx : tr.back().x;
        const i64 ty = tr.empty() ? g.by : tr.back().y;
        const i64 ax = tx - (g.px[p] + g.pvx[p]), ay = ty - (g.py[p] + g.pvy[p]);
        const double n = std::sqrt(double(ax) * double(ax) + double(ay) * double(ay));
        if (n > 1e-6) {
            a.ax = (i64)std::llround(double(ax) / n * double(c.acc_max));
            a.ay = (i64)std::llround(double(ay) / n * double(c.acc_max));
        }
        return flip_view(a, p);
    }
};

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) { usage(); return 2; }
    if ((!has_policy && opt.our_policy) || (opt.our < 0 && !opt.our_policy)) {
        std::fprintf(stderr, "开环模式需要 --our A|B；闭环模式需要编译时指定 BOT_SRC。\n");
        return 2;
    }

    Replay rep;
    std::string err;
    std::ifstream input;
    if (opt.replay != "-") {
        input.open(opt.replay);
        if (!input) { std::fprintf(stderr, "无法打开回放: %s\n", opt.replay.c_str()); return 2; }
    }
    if (!parse_replay(opt.replay == "-" ? std::cin : input, rep, opt.verify, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 4;
    }
    const soccer::Config& cf = rep.cfg;
    const int T = (int)rep.acts.size();

    // ---- 1. 识别我方是哪一队：用前 200 步比较"策略会怎么做"和"回放里实际怎么做"
    if (opt.our < 0) {
        long long mism[2] = {0, 0};
        long long seen[2] = {0, 0};
        const int D = std::min(T, 200);
        soccer::Game g(cf, rep.seed, rep.first_kick, false);
        std::vector<Policy> pol(4, Policy(cf));
        for (int t = 0; t < D && !g.over; ++t) {
            soccer::Action a[4];
            for (int p = 0; p < 4; ++p) {
                const soccer::Obs o = g.observe(p);
                const soccer::Action pa = pol[p].act(o);
                const soccer::Action& ra = rep.acts[t][p];
                ++seen[p / 2];
                if (!matches_recorded(pa, ra, cf)) ++mism[p / 2];
                a[p] = ra;  // 识别阶段一律照回放推进，保证轨迹与线上一致
            }
            g.step(a);
        }
        const long long m0 = seen[0] ? mism[0] : 0, m1 = seen[1] ? mism[1] : 0;
        if (m0 == m1) {
            std::fprintf(stderr,
                "无法识别我方：两队与编译进来的策略都不吻合或一样吻合（mismatch A=%lld B=%lld）。\n"
                "请用 --our A|B 指定；开环可再加 --our-mode recorded。\n", m0, m1);
            return 3;
        }
        opt.our = (m0 < m1) ? 0 : 1;
        if (!opt.quiet)
            std::printf("[识别] 我方 = %c 队（%s）；前 %d 步动作不一致数 A=%lld B=%lld\n", opt.our == 0 ? 'A' : 'B',
                        opt.our == 0 ? rep.name[0].c_str() : rep.name[2].c_str(), D, m0, m1);
    }
    const int ourTeam = opt.our;
    const int oppTeam = 1 - ourTeam;
    const int ourP[2] = {ourTeam * 2, ourTeam * 2 + 1};
    const int oppP[2] = {oppTeam * 2, oppTeam * 2 + 1};
    const i64 ownGoalX = (ourTeam == 0) ? 0 : cf.w;
    const i64 midY = cf.h / 2;

    // ---- 2. 基线：从 seed 重放，逐步与回放 S 行对拍，并为每一步留快照
    std::vector<Snap> snaps;
    snaps.reserve(T + 1);
    std::vector<Policy> pol(2, Policy(cf));
    long long pol_mismatch = 0, pol_seen = 0;
    std::vector<std::pair<int, int>> sim_goals;  // (步号, 得分队)
    std::vector<soccer::Event> sim_context;
    std::string why;
    {
        soccer::Game g(cf, rep.seed, rep.first_kick, true);
        auto save_context = [&] {
            std::copy_if(g.events.begin(), g.events.end(), std::back_inserter(sim_context), [](const auto& e) {
                return e.type == soccer::EV_KICKOFF || e.type == soccer::EV_KICK || e.type == soccer::EV_GOAL;
            });
            g.events.clear();
            g.log = false;
        };
        save_context();
        auto check = [&](int t) -> bool {
            if (!opt.verify || (size_t)t >= rep.S.size()) return true;
            const RepState& s = rep.S[t];
            if (g.score[0] != s.s0 || g.score[1] != s.s1 || g.bx != s.bx || g.by != s.by || g.bvx != s.bvx ||
                g.bvy != s.bvy) {
                why = "第 " + std::to_string(t) + " 步球/比分与回放不一致";
                return false;
            }
            for (int p = 0; p < 4; ++p)
                if (g.px[p] != s.p[p][0] || g.py[p] != s.p[p][1] || g.pvx[p] != s.p[p][2] ||
                    g.pvy[p] != s.p[p][3] || g.cd[p] != s.p[p][4]) {
                    why = "第 " + std::to_string(t) + " 步球员 " + std::to_string(p) + " 状态与回放不一致";
                    return false;
                }
            return true;
        };
        for (int t = 0; t < T && !g.over; ++t) {
            if (!check(t)) { std::fprintf(stderr, "重放校验失败：%s\n", why.c_str()); return 4; }
            // 先存快照（策略状态必须是"还没吃第 t 步观测"的），再影子推进我方策略
            snaps.push_back(Snap{g, pol[0], pol[1]});
            for (int k = 0; k < 2; ++k) {
                const int p = ourP[k];
                if (!opt.our_policy) continue;
                const soccer::Action pa = pol[k].act(g.observe(p));
                const soccer::Action& ra = rep.acts[t][p];
                ++pol_seen;
                if (!matches_recorded(pa, ra, cf)) ++pol_mismatch;
            }
            soccer::Action a[4];
            for (int p = 0; p < 4; ++p) a[p] = rep.acts[t][p];
            g.log = true;
            const int r = g.step(a);
            save_context();
            if (r >= 0) sim_goals.push_back({t, r});
        }
        if (!check(T)) { std::fprintf(stderr, "重放校验失败：%s\n", why.c_str()); return 4; }
        if (opt.verify) {
            if (g.score[0] != rep.end_s0 || g.score[1] != rep.end_s1 || g.digest() != rep.end_digest) {
                std::fprintf(stderr, "终局摘要不一致：重放 %s vs 回放 %s\n", g.digest().c_str(),
                             rep.end_digest.c_str());
                return 4;
            }
        }
        if (!opt.quiet)
            std::printf("[基线] %d 步重放完成；终局 %lld:%lld；摘要 %s%s\n", T, (long long)g.score[0],
                        (long long)g.score[1], g.digest().c_str(), opt.verify ? "（与回放一致）" : "（未校验）");
    }
    if (!opt.quiet && opt.our_policy) {
        const double rate = pol_seen ? double(pol_mismatch) / double(pol_seen) : 0.0;
        std::printf("[策略] 编译进来的策略与回放动作不一致率 %.2f%%（%lld/%lld）%s\n", rate * 100.0, pol_mismatch,
                    pol_seen, pol_mismatch ? "  ← 请核对源码版本、座位与对局故障" : "");
    }

    if (opt.audit > 0 && opt.opp_greedy) {
        std::fprintf(stderr, "--audit 只在 --opp-mode replay 下有意义（替身对手本来就不复现原轨迹），已跳过。\n");
        opt.audit = 0;
    }
    // ---- 2b. fork 自检：从每个 t0 fork、我方闭环 + 对手照回放，看能否逐位复现原轨迹
    if (opt.audit > 0) {
        long long bad = 0;
        int shown = 0;
        for (int t0 = 0; t0 < T && t0 < (int)snaps.size(); ++t0) {
            soccer::Game g = snaps[t0].g;
            Policy s0 = snaps[t0].seat0, s1 = snaps[t0].seat1;
            int div_step = -1;
            std::string div_msg;
            for (int t = t0; t < std::min<i64>(T, i64(t0) + opt.audit) && !g.over; ++t) {
                soccer::Action a[4];
                for (int k = 0; k < 2; ++k) {
                    const int q = ourP[k];
                    a[q] = opt.our_policy ? (k == 0 ? s0 : s1).act(g.observe(q)) : rep.acts[t][q];
                }
                a[oppP[0]] = rep.acts[t][oppP[0]];
                a[oppP[1]] = rep.acts[t][oppP[1]];
                g.step(a);
                const int tn = t + 1;
                if (tn >= (int)rep.S.size()) break;
                const RepState& s = rep.S[tn];
                if (g.score[0] != s.s0 || g.score[1] != s.s1 || g.bx != s.bx || g.by != s.by ||
                    g.bvx != s.bvx || g.bvy != s.bvy) {
                    div_step = tn;
                    div_msg = "球 (" + std::to_string(g.bx) + "," + std::to_string(g.by) + ") v(" +
                              std::to_string(g.bvx) + "," + std::to_string(g.bvy) + ") vs 回放 (" +
                              std::to_string(s.bx) + "," + std::to_string(s.by) + ") v(" + std::to_string(s.bvx) +
                              "," + std::to_string(s.bvy) + ")";
                    break;
                }
                for (int p = 0; p < 4; ++p)
                    if (g.px[p] != s.p[p][0] || g.py[p] != s.p[p][1] || g.pvx[p] != s.p[p][2] ||
                        g.pvy[p] != s.p[p][3] || g.cd[p] != s.p[p][4]) {
                        div_step = tn;
                        div_msg = "球员" + std::to_string(p) + " 状态与回放不同";
                        break;
                    }
                if (div_step >= 0) break;
            }
            if (div_step >= 0) {
                ++bad;
                if (shown < 5) {
                    ++shown;
                    std::printf("[audit] fork t0=%d 在第 %d 步分歧：%s\n", t0, div_step, div_msg.c_str());
                }
            }
        }
        std::printf("[audit] %lld/%d 个 fork 点在 %d 步内与回放分歧%s\n", bad, T, opt.audit,
                    bad ? "  ← fork 机制或闭环假设有问题，归因结果不可用" : "（fork 自检通过）");
        if (bad) return 5;
    }


    std::vector<std::pair<int, int>> goals;
    for (const RepEvent& e : rep.evs)
        if (e.kind == "goal" && e.n >= 1) goals.push_back({(int)e.t, (int)e.v[0]});
    if (opt.verify && goals.size() != sim_goals.size()) {
        std::fprintf(stderr, "进球数不一致：回放 %zu 个，重放 %zu 个\n", goals.size(), sim_goals.size());
        return 4;
    }
    for (size_t i = 0; i < goals.size() && i < sim_goals.size(); ++i) {
        if (opt.verify && goals[i] != sim_goals[i]) {
            std::fprintf(stderr, "第 %zu 个进球不一致：回放 (t=%d,team=%d) vs 重放 (t=%d,team=%d)\n", i,
                         goals[i].first, goals[i].second, sim_goals[i].first, sim_goals[i].second);
            return 4;
        }
    }

    // ---- 4. 分支执行
    GreedyOpp greedy;
    greedy.cf = &cf;
    auto branch = [&](int t0, int p, const soccer::Action& alt_field, int horizon_end, int& opp_goal_step) -> bool {
        soccer::Game g = snaps[t0].g;
        Policy s0 = snaps[t0].seat0, s1 = snaps[t0].seat1;
        opp_goal_step = -1;
        for (int t = t0; t <= horizon_end && !g.over; ++t) {
            soccer::Action a[4];
            for (int k = 0; k < 2; ++k) {
                const int q = ourP[k];
                Policy& seat = (k == 0) ? s0 : s1;
                if (opt.our_policy) a[q] = seat.act(g.observe(q)); // 先推进内部状态
                else a[q] = rep.acts[t][q];
            }
            if (t == t0) {
                a[p] = flip_view(alt_field, p);  // 只替换这一帧、这一名球员的动作
                if (opt.debug)
                    std::printf("    [debug] t0=%d 替换 p=%d: 分支动作 %s | 回放动作 %s\n", t0, p,
                                fmt_act(a[p]).c_str(), fmt_act(rep.acts[t][p]).c_str());
            }
            if (opt.opp_greedy) {
                a[oppP[0]] = greedy.act(g, oppP[0]);
                a[oppP[1]] = greedy.act(g, oppP[1]);
            } else {
                a[oppP[0]] = rep.acts[t][oppP[0]];
                a[oppP[1]] = rep.acts[t][oppP[1]];
            }
            const int r = g.step(a);
            // 我方自己进球后继续模拟。对手在窗口内任一步进球即表示化解失败。
            if (r == oppTeam) { opp_goal_step = t; return false; }
        }
        return true;
    };

    // ---- 5. 逐球扫描
    std::ostringstream js;
    js << "{\n  \"schema_version\": 1,\n  \"replay\": \"" << json_escape(opt.replay)
       << "\",\n  \"replay_verified\": " << (opt.verify ? "true" : "false") << ",\n  \"seed\": " << rep.seed
       << ",\n  \"steps\": " << T << ",\n  \"digest\": \"" << json_escape(rep.end_digest)
       << "\",\n  \"our_team\": \"" << (ourTeam == 0 ? "A" : "B")
       << "\",\n  \"our_mode\": \"" << (opt.our_policy ? "policy" : "recorded")
       << "\",\n  \"policy_actions_checked\": " << pol_seen
       << ",\n  \"policy_action_mismatches\": " << pol_mismatch << ",\n  \"goals\": [\n";
    bool first_json = true;
    int explained = 0;
    for (size_t gi = 0; gi < goals.size(); ++gi) {
        const int t_goal = goals[gi].first, team = goals[gi].second;
        if (team != oppTeam) continue;                 // 只解释对手的进球
        if (opt.goal >= 0 && explained != opt.goal) { ++explained; continue; }
        ++explained;
        if ((int)snaps.size() <= t_goal) continue;

        // 从重演引擎读取回合边界与触球证据。
        int restart_t = 0;
        int last_kick_t = -1, last_kick_p = -1;
        i64 last_touch = -1, touch_mask = 0;
        i64 lkx = 0, lky = 0;
        for (const auto& e : sim_context) {
            if (e.t > t_goal) break;
            if (e.type == soccer::EV_KICKOFF) {
                restart_t = (int)e.t;
                last_kick_t = last_kick_p = -1;
                lkx = lky = 0;
            } else if (e.type == soccer::EV_KICK && e.a / 2 == oppTeam && e.t > last_kick_t) {
                last_kick_t = (int)e.t;
                last_kick_p = (int)e.a;
                lkx = e.b;
                lky = e.c;
            } else if (e.type == soccer::EV_GOAL && e.t == t_goal) {
                last_touch = e.b;
                touch_mask = e.e;
            }
        }

        std::vector<Cand> prevented;   // 所有能化解的候选
        int t_first = -1, t_star = -1;
        long long control_fail = 0, control_total = 0, base_scores = 0;
        bool base_scores_here = false;
        int control_fail_t = -1;
        long long n_branch = 0, eligible_alternatives = 0;
        const int t_lo = std::max(restart_t, t_goal - opt.window);
        const int horizon_end = (int)std::min({i64(t_goal) + opt.extra, cf.steps - 1, i64(T) - 1});
        for (int t = t_goal; t >= t_lo; t -= opt.stride) {
            if (t >= (int)snaps.size()) continue;
            const soccer::Game& g0 = snaps[t].g;
            for (int k = 0; k < 2; ++k) {
                const int p = ourP[k];
                const i64 dball2 = sqr(g0.bx - g0.px[p]) + sqr(g0.by - g0.py[p]);
                const bool can_kick = g0.cd[p] == 0 && dball2 <= sqr(cf.kick_reach);
                const i64 dgoal2 = sqr(g0.px[p] - ownGoalX) + sqr(g0.py[p] - midY);
                const bool relevant = can_kick || dball2 <= sqr(opt.rel_ball) || dgoal2 <= sqr(opt.rel_goal);
                if (!relevant) continue;

                // 我方原动作（分支里我方闭环时就是策略动作；开环时是记录动作）
                soccer::Action base_field = flip_view(rep.acts[t][p], p);
                if (opt.our_policy) {
                    Policy seat = k == 0 ? snaps[t].seat0 : snaps[t].seat1;
                    base_field = flip_view(seat.act(g0.observe(p)), p);
                }

                std::vector<Cand> cands;
                Cand base;
                base.t = t; base.p = p; base.act = base_field; base.dist = 0; base.kind = "base";
                cands.push_back(base);
                if (can_kick) {
                    Cand c = base;
                    c.act.kx = 0; c.act.ky = 0; c.kind = "nokick";
                    c.dist = action_dist(c.act, base_field, cf);
                    cands.push_back(c);
                    for (int d = 0; d < opt.kick_dirs; ++d) {
                        const double ang = 2.0 * M_PI * d / std::max(1, opt.kick_dirs);
                        for (i64 pw : opt.powers) {
                            Cand k2 = base;
                            k2.act.kx = (i64)std::llround(std::cos(ang) * double(pw));
                            k2.act.ky = (i64)std::llround(std::sin(ang) * double(pw));
                            k2.kind = "kick";
                            k2.dist = action_dist(k2.act, base_field, cf);
                            cands.push_back(k2);
                        }
                    }
                }
                for (int d = 0; d < opt.accel_dirs; ++d) {
                    const double ang = 2.0 * M_PI * d / std::max(1, opt.accel_dirs);
                    Cand c = base;
                    c.act.ax = (i64)std::llround(std::cos(ang) * double(cf.acc_max));
                    c.act.ay = (i64)std::llround(std::sin(ang) * double(cf.acc_max));
                    c.kind = "accel";
                    c.dist = action_dist(c.act, base_field, cf);
                    cands.push_back(c);
                }
                if (opt.accel_dirs > 0) {
                    Cand c = base;
                    c.act.ax = 0; c.act.ay = 0; c.kind = "accel";
                    c.dist = action_dist(c.act, base_field, cf);
                    cands.push_back(c);
                }

                for (Cand& c : cands) {
                    if (c.kind != "base" && c.dist == 0) continue;
                    int og = -1;
                    ++n_branch;
                    const bool ok = branch(c.t, c.p, c.act, horizon_end, og);
                    c.opp_goal_step = og;
                    if (c.kind == "base") {
                        ++control_total;
                        if (opt.opp_greedy) {
                            // 替身模式：基线分支里对手进球才说明"这一球可归因"
                            if (!ok) ++base_scores;
                            base_scores_here = !ok;
                        } else {
                            // 回放模式：不改动作的分支必须复现原进球，否则这一球的归因不可信
                            if (og != t_goal) {
                                ++control_fail;
                                control_fail_t = c.t;
                                if (opt.debug)
                                    std::printf("    [debug] 控制组失败 t0=%d p=%d base=%s 分支内对手进球步=%d\n", c.t,
                                                c.p, fmt_act(c.act).c_str(), og);
                            }
                        }
                        continue;
                    }
                    if (opt.opp_greedy && !base_scores_here) continue;
                    ++eligible_alternatives;
                    if (ok) prevented.push_back(c);
                }
            }
        }

        // t* = 最晚还能救回来的时刻；t_first = 最早
        for (const Cand& c : prevented) {
            if (t_star < 0 || c.t > t_star) t_star = c.t;
            if (t_first < 0 || c.t < t_first) t_first = c.t;
        }
        std::vector<Cand> at_star;
        for (const Cand& c : prevented)
            if (c.t == t_star) at_star.push_back(c);
        std::stable_sort(at_star.begin(), at_star.end(), [](const Cand& a, const Cand& b) { return a.dist < b.dist; });
        // 去重：方向/力度只差一两个单位的候选视为同一个，避免 top-K 被近似重复占满
        std::vector<Cand> top_list;
        for (const Cand& c : at_star) {
            bool dup = false;
            for (const Cand& s : top_list)
                if (s.p == c.p && s.kind == c.kind && std::llabs(s.act.ax - c.act.ax) + std::llabs(s.act.ay - c.act.ay) +
                                           std::llabs(s.act.kx - c.act.kx) + std::llabs(s.act.ky - c.act.ky) <= 40)
                    dup = true;
            if (!dup) top_list.push_back(c);
            if ((int)top_list.size() >= opt.top) break;
        }
        const char* status = "no_prevention";
        if (opt.our_policy && pol_mismatch) status = "policy_mismatch";
        else if (!control_total) status = "no_controls";
        else if (control_fail) status = "control_failed";
        else if (opt.opp_greedy && !base_scores) status = "no_surrogate_goal";
        else if (!eligible_alternatives) status = "no_alternatives";
        else if (t_star >= 0) status = "prevented";

        if (!opt.quiet) {
            std::printf("\n=== 失球 #%d  t_goal=%d  对手=%c 队(%s) ===\n", explained - 1, t_goal,
                        oppTeam == 0 ? 'A' : 'B', rep.name[oppP[0]].c_str());
            if (last_kick_t >= 0)
                std::printf("  对手最后一脚: t=%d 球员%d (kx=%lld ky=%lld)\n", last_kick_t, last_kick_p,
                            (long long)lkx, (long long)lky);
            std::printf("  分支数 %lld；窗口 [%d, %d]；我方%s；对手%s\n", n_branch, t_lo, t_goal,
                        opt.our_policy ? "闭环" : "开环(照回放)",
                        opt.opp_greedy ? "内置进攻型替身(greedy)" : "照回放(replay)");
            if (opt.opp_greedy) {
                if (base_scores == 0)
                    std::printf("  替身对手在 %lld 个基线分支里都没进球：这一球在替身模式下不可归因"
                                "（替身不是真实对手，参考价值有限）\n", control_total);
                else
                    std::printf("  替身对手在 %lld/%lld 个基线分支里进球；只有这些位置上的\"化解\"才算数\n",
                                base_scores, control_total);
            } else if (control_fail)
                std::printf("  ! 控制组失败：%lld/%lld 个\"不改动作\"的分支没能复现原进球（最早在 t=%d）。"
                            "这一球的 t*/候选**不可信**，先查控制组。\n",
                            control_fail, control_total, control_fail_t);
            else if (control_total)
                std::printf("  控制组通过：%lld 个\"不改动作\"分支全部复现原进球步\n", control_total);
            else
                std::printf("  窗口内没有满足距离筛选的控制组\n");
            if (t_star < 0) {
                std::printf("  状态 %s：本次扫描没有发现可报告的化解候选。\n", status);
            } else {
                const soccer::Game& gs = snaps[t_star].g;
                std::printf("  t_first=%d（最早可干预%s）  t*=%d（最晚可干预，距进球 %d 步）"
                            "  t* 处可化解候选 %zu 个\n",
                            t_first,
                            opt.opp_greedy ? "" : "，**仅供参考**：对手照回放时早期分支不可信",
                            t_star, t_goal - t_star, at_star.size());
                std::printf("  t* 局面：球 (%lld,%lld) v(%lld,%lld)；我方 球员%d (%lld,%lld) cd=%lld、"
                            "球员%d (%lld,%lld) cd=%lld\n",
                            (long long)gs.bx, (long long)gs.by, (long long)gs.bvx, (long long)gs.bvy, ourP[0],
                            (long long)gs.px[ourP[0]], (long long)gs.py[ourP[0]], (long long)gs.cd[ourP[0]], ourP[1],
                            (long long)gs.px[ourP[1]], (long long)gs.py[ourP[1]], (long long)gs.cd[ourP[1]]);
                for (size_t i = 0; i < top_list.size(); ++i) {
                    const Cand& c = top_list[i];
                    std::printf("    top%zu  球员%d(队内%d) %-6s %s  Δ=%.3f\n", i + 1, c.p, c.p % 2, c.kind.c_str(),
                                fmt_act(c.act).c_str(), c.dist);
                }
            }
        }

        if (!opt.json.empty()) {
            if (!first_json) js << ",\n";
            first_json = false;
            js << "    {\"index\": " << (explained - 1) << ", \"t_goal\": " << t_goal << ", \"t_first\": " << t_first
               << ", \"t_star\": " << t_star << ", \"status\": \"" << status
               << "\", \"restart_t\": " << restart_t << ", \"window_start\": " << t_lo
               << ", \"horizon_end\": " << horizon_end
               << ", \"control_fail\": " << control_fail << ", \"control_total\": "
               << control_total << ", \"base_scores\": " << base_scores << ", \"opp_mode\": \""
               << (opt.opp_greedy ? "greedy" : "replay") << "\", \"n_branches\": " << n_branch
               << ", \"eligible_alternatives\": " << eligible_alternatives
               << ", \"n_prevent_at_star\": " << at_star.size()
               << ", \"last_touch\": " << last_touch << ", \"touch_mask\": " << touch_mask
               << ", \"last_kick\": {\"t\": " << last_kick_t << ", \"p\": " << last_kick_p << ", \"kx\": " << lkx
               << ", \"ky\": " << lky << "}, \"at_star\": ";
            if (t_star < 0) js << "null";
            else {
                const auto& g = snaps[t_star].g;
                const i64 bx_our = ourTeam == 0 ? g.bx : cf.w - g.bx;
                const char* third = bx_our < cf.w / 3 ? "own" : bx_our < cf.w * 2 / 3 ? "middle" : "attacking";
                std::map<std::pair<int, std::string>, int> opportunities;
                for (const Cand& c : at_star) ++opportunities[{c.p % 2, c.kind}];
                js << "{\"ball\": [" << g.bx << ", " << g.by << ", " << g.bvx << ", " << g.bvy
                   << "], \"ball_third\": \"" << third << "\", \"opportunities\": [";
                bool first = true;
                for (const auto& [key, count] : opportunities) {
                    if (!first) js << ", ";
                    first = false;
                    js << "{\"seat\": " << key.first << ", \"kind\": \"" << key.second
                       << "\", \"candidates\": " << count << "}";
                }
                js << "]}";
            }
            js << ", \"top\": [";
            for (size_t i = 0; i < top_list.size(); ++i) {
                const Cand& c = top_list[i];
                if (i) js << ", ";
                js << "{\"t\": " << c.t << ", \"p\": " << c.p << ", \"seat\": " << (c.p % 2) << ", \"kind\": \""
                   << c.kind << "\", \"ax\": " << c.act.ax << ", \"ay\": " << c.act.ay << ", \"kx\": " << c.act.kx
                   << ", \"ky\": " << c.act.ky << ", \"delta\": " << c.dist << "}";
            }
            js << "]}";
        }
    }
    if (opt.goal >= explained) {
        std::fprintf(stderr, "失球索引 %d 不存在（共 %d 个）\n", opt.goal, explained);
        return 2;
    }
    if (!opt.json.empty()) {
        js << "\n  ]\n}\n";
        std::ofstream out(opt.json);
        out << js.str() << std::flush;
        if (!out) {
            std::fprintf(stderr, "无法写入 JSON: %s\n", opt.json.c_str());
            return 2;
        }
        if (!opt.quiet) std::printf("\n[json] %s\n", opt.json.c_str());
    }
    return 0;
}
