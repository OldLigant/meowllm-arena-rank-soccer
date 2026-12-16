// Local sparring variant. Use our published v16 to earn the lead, then
// defend behind the ball with a staggered two-car line.
#define main published_v16_main
#include "../../mainline-2/releases/2.4.0/source.cpp"
#undef main

namespace score_then_bus {

struct Policy : possession::Policy {
    using possession::Policy::Policy;
    using V = possession::V;
    using Meet = possession::Meet;

    soccer::Action act(const soccer::Obs& obs) {
        auto action = possession::Policy::act(obs);
        if (obs.my_score <= obs.opp_score || ready(0) || ready(1) || passReceiver >= 0)
            return action;

        Meet arrival[4];
        int goal = 0;
        V crossing;
        freeRace(arrival, goal, crossing);
        const int opponent = arrival[2].tick <= arrival[3].tick ? 2 : 3;
        const int teammate = arrival[0].tick <= arrival[1].tick ? 0 : 1;
        const V contact = arrival[opponent].point;
        if (goal < 0 || arrival[teammate].tick + 2 < arrival[opponent].tick ||
            contact.x < c.w * 0.19)
            return action;

        const int keeper = p[0].p.x + c.rp < p[1].p.x ? 0 : 1;
        const int sweeper = 1 - keeper;
        const double keeperX = c.rp + 115;
        const double sweeperX = std::clamp(contact.x * 0.43, c.w * 0.13, c.w * 0.25);
        const double sweeperY = middle + (contact.y - middle) * (sweeperX / contact.x);
        V target{sweeperX, sweeperY};
        if (obs.idx == keeper) {
            // A goalward projection gives the interval already covered by the sweeper.
            // The goalkeeper shades toward the larger remaining opening.
            const V cover = p[sweeper].p + p[sweeper].v * 2;
            const double distance = std::max(400., contact.x - cover.x);
            const double shadow = contact.y + (cover.y - contact.y) * (contact.x / distance);
            const double shift = std::clamp((middle - shadow) * 0.45, -0.28*c.goal, 0.28*c.goal);
            const double y = middle + (contact.y - middle) * keeperX / contact.x + shift;
            target = {keeperX, std::clamp(y, c.gy0() + 80., c.gy1() - 80.)};
        }
        const V acceleration = station(obs.idx, target);
        action.ax = std::llround(acceleration.x);
        action.ay = std::llround(acceleration.y);
        return action;
    }
};

}  // namespace score_then_bus

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    soccer::Config config;
    soccer::Obs obs;
    std::string magic;
    int version, stepMs, firstMs;
    if (!(std::cin >> magic >> version >> config.w >> config.h >> config.goal >> config.chamfer
          >> config.rp >> config.rb >> config.acc_max >> config.pf_n >> config.pf_d
          >> config.bf_n >> config.bf_d >> config.kick_max >> config.kick_reach
          >> config.kick_cooldown >> config.e_wall_n >> config.e_wall_d >> config.e_ball_n
          >> config.e_ball_d >> config.e_pp_n >> config.e_pp_d >> config.steps >> config.stall
          >> config.msg_max >> obs.idx >> stepMs >> firstMs))
        return 0;
    score_then_bus::Policy policy(config);
    while (std::cin >> obs.t >> obs.left >> obs.my_score >> obs.opp_score >> obs.mate_msg
                    >> obs.bx >> obs.by >> obs.bvx >> obs.bvy) {
        for (auto& player : obs.pl)
            if (!(std::cin >> player.x >> player.y >> player.vx >> player.vy >> player.cd))
                return 0;
        const auto action = policy.act(obs);
        std::cout << action.ax << ' ' << action.ay << ' ' << action.kx << ' '
                  << action.ky << ' ' << action.msg << '\n' << std::flush;
    }
}
