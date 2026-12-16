// Original 2v2 entrant. Both seats reconstruct the same team plan from the observation.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include "soccer.hpp"

namespace possession {
using soccer::i64;
using std::clamp;
using std::max;
using std::min;

struct V {
    double x = 0, y = 0;
    V operator+(V b) const { return {x+b.x, y+b.y}; }
    V operator-(V b) const { return {x-b.x, y-b.y}; }
    V operator*(double s) const { return {x*s, y*s}; }
    double norm2() const { return x*x + y*y; }
    double norm() const { return std::sqrt(norm2()); }
    V scaled(double length) const { return *this * (length / max(1e-8, norm())); }
};
struct Player { V p, v; int cd; };
struct Ball { i64 x, y, vx, vy; V point() const { return {double(x), double(y)}; } };
struct Meet { int tick; V point; };
struct Choice { double value = -1e9; V kick; Meet meet{0,{}}; int receiver = -1; V drive{}; };
constexpr int horizon = 48;
struct Disk { V center; double radius; };

// Probabilities are heuristic. The value function is the interface for a later learned evaluator.
struct Touch {
    double progress, central, space, time, risk;
    double value() const {
        return 0.23 + 0.49*progress + 0.18*central + 0.16*space - 0.003*time - 0.94*risk;
    }
};

struct Policy {
    soccer::Config c;
    soccer::Wall walls[8];
    int nw;
    double middle;
    double coast[horizon+1]{}, run[horizon+1]{};
    std::array<V,64> compass;
    std::array<V,360> bearings;
    Player p[4]{};
    Disk disks[4][horizon+1]{};
    Ball ball{};
    int opening = -100, side = 1;
    enum Phase { OpenPlay, ReceiveBack, ReceiveFront };
    Phase phase = OpenPlay;
    int driver = -1;
    i64 driveUntil = -1;
    V driving;
    int passReceiver = -1;
    i64 passDue = -1;
    V passTarget;
    Ball expectedBall{};
    i64 counterUntil=-1;
    i64 returnDue=-1;
    bool returnIntercepted=false, theirRestart=false, seenWideReturn=false;
    int trapFrames=0;
    i64 trapUntil=-1;
    bool chargingTrap=false;
    double chargeY=0;

    bool passOnCourse() const {
        return ball.x==expectedBall.x && ball.y==expectedBall.y &&
               ball.vx==expectedBall.vx && ball.vy==expectedBall.vy;
    }
    explicit Policy(const soccer::Config& config) : c(config), nw(soccer::make_walls(c,walls)), middle(c.h*0.5) {
        double drag = double(c.pf_n)/c.pf_d;
        for (int t=1;t<=horizon;++t) {
            coast[t] = 1 + drag*coast[t-1];
            run[t] = run[t-1] + (c.acc_max-0.9)*coast[t];
        }
        for (int i=0;i<360;++i) {
            double a=6.283185307179586*i/360;
            bearings[i]={std::cos(a),std::sin(a)};
        }
        for (size_t i=0;i<compass.size();++i) {
            double a = 6.283185307179586*i/compass.size();
            compass[i] = {std::cos(a),std::sin(a)};
        }
    }
    void observe(const soccer::Obs& o) {
        ball = {o.bx,o.by,o.bvx,o.bvy};
        for (int i=0;i<4;++i) {
            const auto& a = o.pl[i<2 ? i^o.idx : i];
            p[i] = {{double(a.x),double(a.y)}, {double(a.vx),double(a.vy)}, int(a.cd)};
            for (int t=0;t<=horizon;++t)
                disks[i][t] = {p[i].p + p[i].v*coast[t], run[t]};
        }
    }
    int advance(Ball& b) const {
        b.x += b.vx; b.y += b.vy;
        if (b.y>=c.gy0() && b.y<=c.gy1() && (b.x<0 || b.x>c.w)) return b.x<0 ? -1 : 1;
        if (b.x<c.chamfer+2*c.rb || b.x>c.w-c.chamfer-2*c.rb || b.y<c.rb || b.y>c.h-c.rb)
            soccer::wall_collide(walls,nw,c.gy0(),c.gy1(),true,c.rb,c.e_wall_n,c.e_wall_d,b.x,b.y,b.vx,b.vy);
        b.vx = b.vx*c.bf_n/c.bf_d; b.vy = b.vy*c.bf_n/c.bf_d;
        return 0;
    }
    double gap(int i, V q, int t) const {
        return (q-disks[i][t].center).norm() - disks[i][t].radius - c.kick_reach;
    }
    bool ready(int i) const {
        return p[i].cd==0 && (p[i].p-ball.point()).norm2()<=c.kick_reach*c.kick_reach;
    }
    // A slow shove stops at the two blockers. Back out far enough to hit
    // their gap at speed, while the keeper covers the near post.
    V breakPostTrap(int i, i64 tick, bool canPress, V baseline) {
        const double postGap=std::abs(ball.y-middle)-0.5*c.goal;
        const double reach=c.kick_reach+75;
        const bool trapped=canPress && ball.x<c.rb+120 && postGap>0 && postGap<c.kick_max+c.rb &&
            p[2].p.x<c.rp+120 && p[3].p.x<c.rp+120 &&
            (p[2].p.y-ball.y)*(p[3].p.y-ball.y)<0 &&
            (p[2].p-ball.point()).norm2()<reach*reach &&
            (p[3].p-ball.point()).norm2()<reach*reach;
        trapFrames=trapped ? min(4,trapFrames+1) : 0;
        if (trapFrames==4) trapUntil=tick+16;
        if (!canPress || tick>trapUntil || ball.x>3*c.rp || postGap<=0) {
            trapUntil=-1;
            chargingTrap=false;
            return baseline;
        }

        const auto& runner=p[0];
        const double runUp=ball.x+(4400.0/12000)*c.w;
        const double line=0.5*ball.y+0.25*(p[2].p.y+p[3].p.y);
        if (chargingTrap && runner.p.x<c.rp+700 && runner.v.x>-70)
            chargingTrap=false;
        if (!chargingTrap && runner.p.x>runUp-130 &&
            std::abs(runner.p.y-line)<100 && runner.v.x<30) {
            chargingTrap=true;
            chargeY=line;
        }
        if (i==1) return guard(i,ball.point());
        if (!chargingTrap) return station(i,{runUp,line});
        const V drive{-double(c.acc_max),0.22*(0.5*(chargeY+line)-runner.p.y)-runner.v.y};
        return drive.norm2()>c.acc_max*c.acc_max ? drive.scaled(c.acc_max) : drive;
    }
    // Remaining acceleration displacement after the player's existing momentum coasts away.
    V pursuit(int i, Meet m) const {
        return (m.point-disks[i][clamp(m.tick,1,horizon)].center).scaled(c.acc_max);
    }
    V station(int i, V q) const {
        V desired = (q-p[i].p)*0.19;
        V a = desired-p[i].v;
        return a.norm2()>c.acc_max*c.acc_max ? a.scaled(c.acc_max) : a;
    }
    void freeRace(Meet (&meet)[4], int& goal, V& crossing) const {
        Ball b=ball;
        for (auto& m : meet) m={horizon,ball.point()};
        for (int t=0;t<=horizon;++t) {
            if (t) goal=advance(b);
            V q=b.point();
            for (int i=0;i<4;++i) {
                if (meet[i].tick==horizon) {
                    meet[i].point=q;
                    if (t>=p[i].cd && gap(i,q,t)<=-16) meet[i]={t,q};
                }
            }
            if (goal) { crossing=q; break; }
        }
    }
    // Contact probability along a shot. A reachable disk is a worst case; reaction time
    // matters when the ball travels hundreds of units in a single tick.
    double threat(int i, V q, int t) const {
        int delay = min(2,t);
        double radius = c.kick_reach + run[t-delay];
        double delta = (q-disks[i][t].center).norm() - radius;
        double width = 120 + 11*t;
        return clamp(0.5-delta/(2*width),0.0,1.0);
    }
    // Predict the next shot from a reception. The more advanced opponent presses,
    // the other protects their goal. Sample the entire mouth against both projected velocities.
    double finish(V q,int time) const {
        if (q.x<0.33*c.w) return 0;
        Player foe[2];
        int keeper=p[2].p.x>p[3].p.x ? 2 : 3;
        for (int i=2;i<4;++i) {
            bool back=i==keeper;
            V target=q;
            if (back) {
                double depth=clamp(0.17*(c.w-q.x),400.,1700.);
                double line=middle+(q.y-middle)*depth/max(depth,c.w-q.x);
                target={c.w-depth,line};
            }
            V delta=target-disks[i][time].center;
            double length=max(1.,delta.norm());
            int reacting=max(0,time-(back?4:2));
            V shift=delta*(min(run[reacting],length)/length);
            V where=disks[i][time].center+shift;
            where.x=clamp(where.x,double(c.rp),double(c.w-c.rp));
            where.y=clamp(where.y,double(c.rp),double(c.h-c.rp));
            double remaining=max(0.,length-shift.norm());
            V v=p[i].v*std::pow(double(c.pf_n)/c.pf_d,time)+
                delta*(min(0.82*c.acc_max*coast[reacting],std::sqrt(2*c.acc_max*remaining))/length);
            foe[i-2]={where,v,0};
        }
        double best=0;
        for (double frac:{0.004,0.08,0.35,0.65,0.92,0.996}) {
            double dy=c.gy0()+frac*c.goal-q.y;
            double length=std::hypot(c.w-q.x,dy);
            double travel=0, step=c.kick_max;
            for (int n=0;n<21 && travel<length+12;++n) {travel+=step;step*=double(c.bf_n)/c.bf_d;}
            if (travel<length) continue;
            double uy=dy/travel;
            double ux=std::sqrt(max(0.,1-uy*uy));
            Ball b{std::llround(q.x),std::llround(q.y),std::llround(ux*c.kick_max),std::llround(uy*c.kick_max)};
            double margin=2400;
            for (int t=1;t<=21;++t) {
                int goal=advance(b); V z=b.point();
                for (auto& f:foe) {
                    double radius=goal?c.rp+c.rb:c.kick_reach;
                    double gap=(z-f.p-f.v*coast[t]).norm()-radius-0.86*run[max(0,t-1)];
                    margin=min(margin,max(gap,z.x-(c.w-c.rp)-radius));
                }
                if (goal) {
                    if (goal>0) best=max(best,clamp(0.5+margin/(350+18*t),0.,1.));
                    break;
                }
                if (margin< -360) break;
            }
        }
        return best;
    }
    void consider(int kicker, V requested, Choice& overall) const {
        Choice best;
        Ball b=ball;
        b.vx=std::llround(requested.x); b.vy=std::llround(requested.y);
        soccer::clamp_len(b.vx,b.vy,c.kick_max);
        V actual{double(b.vx),double(b.vy)};
        double risk=0;
        for (int t=1;t<=38;++t) {
            int goal=advance(b);
            V q=b.point();
            for (int i=2;i<4;++i) risk=max(risk,threat(i,q,t));
            if (goal) {
                double value=goal>0 ? 1.85-1.95*risk-0.009*t : -2.0;
                if (value>best.value) best={value,actual,{t,q},-1};
                break;
            }
            // A nominal pass that immediately hits its kicker or teammate has a different velocity.
            if (t<=2) {
                bool contact=false;
                for (int i=0;i<2;++i)
                    contact |= (q-disks[i][t].center).norm2() < std::pow(c.rp+c.rb-24,2);
                if (contact) break;
            }
            double x=q.x/c.w;
            for (int i=0;i<2;++i) {
                int cd=i==kicker ? int(c.kick_cooldown+1) : p[i].cd;
                if (t<cd || gap(i,q,t)>-28) continue;
                double central=1.0-min(1.0,std::abs(q.y-middle)/middle);
                double space=clamp(min(gap(2,q,t),gap(3,q,t))/1800,0.,1.);
                Touch features{x,central*x*x,space,double(t),risk};
                double wide=std::abs(q.y-middle)/middle;
                double penalty=clamp((x-0.78)*5,0.,1.)*wide*wide*0.58;
                double value=features.value()-penalty;
                if (value>best.value) best={value,actual,{t,q},i};
            }
            // A contested clearance into the other half is better than losing it in our box.
            double loose=-0.87 + 0.84*x - 0.13*risk - 0.004*t;
            if (loose>best.value) best={loose,actual,{t,q},-1};
            if (risk>=0.999) break;
        }
        if (best.receiver>=0 && best.value>0.08)
            best.value+=0.66*finish(best.meet.point,best.meet.tick);
        if (best.value>overall.value) overall=best;
    }
    // Aim at the ball centre on the discrete scoring tick. A diagonal shot can
    // enter beside the post even when the continuous goal-line crossing is wide.
    void postShots(Choice& best) const {
        if (ball.x<0.32*c.w) return;
        for (double power:{1.0,0.92,0.82}) {
            double speed=power*c.kick_max, travel=0, delta=speed;
            for (int n=1;n<=22;++n) {
                double prev=travel;
                travel+=delta; delta*=double(c.bf_n)/c.bf_d;
                if (ball.x+travel<c.w) continue;
                for (double offset:{0.006,0.04,0.13,0.29,0.5,0.71,0.87,0.96,0.994}) {
                    double dy=c.gy0()+offset*c.goal-ball.y;
                    if (std::abs(dy)>=travel) continue;
                    double uy=dy/travel, ux=std::sqrt(1-uy*uy);
                    if (ball.x+travel*ux<c.w-30 || ball.x+prev*ux>c.w+40) continue;
                    Ball b=ball;
                    b.vx=std::llround(speed*ux); b.vy=std::llround(speed*uy);
                    soccer::clamp_len(b.vx,b.vy,c.kick_max);
                    V actual{double(b.vx),double(b.vy)};
                    double worst=4000;
                    for (int t=1;t<=n+1;++t) {
                        int goal=advance(b); V q=b.point();
                        for (int i=2;i<4;++i) {
                            double reach=goal || p[i].cd>t ? c.rp+c.rb : c.kick_reach;
                            double slack=(q-disks[i][t].center).norm()-reach-run[max(0,t-1)];
                            slack=max(slack,q.x-(c.w-c.rp)-reach);
                            worst=min(worst,slack);
                        }
                        for (int i=0;i<2 && t<=3;++i) {
                            double body=(q-disks[i][t].center).norm()-(c.rp+c.rb);
                            if (body< -25) worst=-1000;
                        }
                        if (goal) {
                            double chance=clamp(0.50+worst/(370+15*t),0.,1.);
                            double value=0.29+1.63*chance-0.007*t+0.000035*clamp(worst,-300.,1250.);
                            if (goal>0 && value>best.value) best={value,actual,{t,q},-1};
                            break;
                        }
                        if (worst< -420) break;
                    }
                }
            }
        }
    }
    // Measured in the same units as a direct shot in choose(). The next strike
    // starts from an actual simulated collision state, including defender momentum.
    double strikeChance(const soccer::Game& g) const {
        V q{double(g.bx),double(g.by)};
        if (q.x<c.w*0.38) return 0;
        double best=0;
        for (double frac:{0.008,0.11,0.5,0.89,0.992}) {
            double dy=c.gy0()+frac*c.goal-q.y;
            double distance=std::hypot(c.w+8-q.x,dy), sum=0, speed=c.kick_max;
            for (int t=0;t<18 && sum<distance;++t) {sum+=speed;speed*=double(c.bf_n)/c.bf_d;}
            if (sum<distance || sum<1) continue;
            double uy=dy/sum;
            Ball b{g.bx,g.by,std::llround(c.kick_max*std::sqrt(max(0.,1-uy*uy))),std::llround(c.kick_max*uy)};
            double clearance=1500;
            for (int t=1;t<=18;++t) {
                int goal=advance(b);
                for (int j=2;j<4;++j) {
                    V where={g.px[j]+g.pvx[j]*coast[t],g.py[j]+g.pvy[j]*coast[t]};
                    double radius=(goal?c.rp+c.rb:c.kick_reach);
                    double gap=(b.point()-where).norm()-radius-run[max(t-1,0)];
                    clearance=min(clearance,max(gap,b.x-(c.w-c.rp)-double(radius)));
                }
                if (goal) {
                    if (goal>0) best=max(best,clamp(0.50+clearance/(390+15*t),0.,1.));
                    break;
                }
                if (clearance< -380) break;
            }
        }
        return best;
    }
    soccer::Game currentGame() const {
        soccer::Game game(c,1,0);
        game.bx=ball.x; game.by=ball.y;
        game.bvx=ball.vx; game.bvy=ball.vy;
        for (int j=0;j<4;++j) {
            game.px[j]=p[j].p.x; game.py[j]=p[j].p.y;
            game.pvx[j]=p[j].v.x; game.pvy[j]=p[j].v.y;
            game.cd[j]=p[j].cd;
        }
        return game;
    }
    void carry(int k,Choice& best) const {
        if (ready(2) || ready(3)) return;
        const auto root=currentGame();
        int press=p[2].p.x<p[3].p.x ? 2 : 3;
        for (int j=0;j<16;++j) {
            V dir=compass[j*4], accel=dir*c.acc_max;
            for (int chip=0;chip<6;++chip) {
                V shot{};
                if (chip) {
                    int depth=chip>=4?10:6;
                    double speedSum=(1-std::pow(double(c.bf_n)/c.bf_d,depth))/(1-double(c.bf_n)/c.bf_d);
                    V end=disks[k][depth].center+dir*run[depth];
                    V offset=chip==2 ? V{-dir.y,dir.x} : chip==3 ? V{dir.y,-dir.x} : chip==5 ? dir*(-1) : dir;
                    shot=(end+offset*(c.kick_reach-60)-ball.point())*(1/speedSum);
                    if (shot.norm()>c.kick_max) continue;
                }
                auto g=root;
                for (int t=1;t<=11;++t) {
                    soccer::Action a[4]{};
                    a[k].ax=std::llround(accel.x);a[k].ay=std::llround(accel.y);
                    if (t==1) {a[k].kx=std::llround(shot.x);a[k].ky=std::llround(shot.y);}
                    for (int f=2;f<4;++f) {
                        V pos{double(g.px[f]),double(g.py[f])}, vel{double(g.pvx[f]),double(g.pvy[f])};
                        V target{double(g.bx)+2*g.bvx,double(g.by)+2*g.bvy};
                        if (f!=press && (pos-target).norm()>1400) {
                            double depth=clamp((c.w-g.bx)*0.20,420.,1850.);
                            target={c.w-depth,middle+(g.by-middle)*depth/max(1.,double(c.w-g.bx))};
                        }
                        V force=(target-pos)*0.17-vel;
                        if (force.norm2()>c.acc_max*c.acc_max) force=force.scaled(c.acc_max);
                        a[f].ax=-std::llround(force.x);a[f].ay=std::llround(force.y);
                    }
                    if (g.step(a)>=0) break;
                    V q{double(g.bx),double(g.by)};
                    bool lost=false;
                    for (int f=2;f<4;++f)
                        if (!g.cd[f] && (q-V{double(g.px[f]),double(g.py[f])}).norm()<=c.kick_reach+45) lost=true;
                    if (lost) break;
                    if (g.cd[k] || (q-V{double(g.px[k]),double(g.py[k])}).norm()>c.kick_reach-12) continue;
                    double chance=strikeChance(g);
                    double value=0.44+1.42*chance+0.09*q.x/c.w-0.018*t;
                    // Deep recoveries buy the next touch by moving away from the press.
                    if (ball.x<0.32*c.w) {
                        double nearest=3500;
                        for(int f=2;f<4;++f) {
                            V opp{double(g.px[f])+g.pvx[f]*2.0,double(g.py[f])+g.pvy[f]*2.0};
                            nearest=min(nearest,(q-opp).norm()-c.kick_reach);
                        }
                        double step=(q.x-ball.x)/c.w;
                        double toward=q.x/c.w;
                        double escape=clamp(nearest/1800.,0.,1.);
                        double spaceMate=(q-V{double(g.px[1-k]),double(g.py[1-k])}).norm();
                        value=0.30+1.50*step+0.47*toward+0.26*escape-0.005*t+0.04*clamp(spaceMate/2500.,0.,1.)+0.83*chance;
                    }
                    if (value>best.value) best={value,shot,{t,q},k,accel};
                    if (chance>0.99) break;
                }
            }
        }
    }
    // Enumerate actual scoring flights before testing their interception margin.
    // Angles are in team coordinates; the referee can score behind a post via a chamfer.
    template<class Visitor> void goalFlights(V q, int attack, int step, Visitor evaluate) const {
        std::array<V,24> path;
        for (int j=0;j<360;j+=step) {
            V dir=bearings[j];
            if (dir.x< -0.18) continue;
            Ball b{std::llround(q.x),std::llround(q.y),std::llround(attack*dir.x*c.kick_max),std::llround(dir.y*c.kick_max)};
            soccer::clamp_len(b.vx,b.vy,c.kick_max);
            V kick{double(b.vx),double(b.vy)};
            for (int t=0;t<24;++t) {
                int goal=advance(b);
                path[t]=b.point();
                if (goal) {
                    if (goal==attack) evaluate(kick,path,t+1);
                    break;
                }
                double depth=attack==1?c.w-b.x:b.x;
                if (attack*b.vx< -90 && depth>c.chamfer+2*c.rb) break;
            }
        }
    }
    void indirect(Choice& best) const {
        if (ball.x<0.38*c.w) return;
        goalFlights(ball.point(),1,1,[&](V kick,const auto& path,int n) {
            // Straight shots already receive an exact crossing-tick comparison in postShots.
            // Score the additional angles only when a wall has changed the flight.
            V previous=ball.point(), velocity=kick;
            bool rebound=false;
            for (int t=0;t<n;++t) {
                V step=path[t]-previous;
                if ((step-velocity).norm2()>65*65) rebound=true;
                previous=path[t];
                velocity=step*(double(c.bf_n)/c.bf_d);
            }
            if (!rebound) return;
            double strict=2000, delayed=2000;
            for(int t=1;t<=n;++t) {
                V q=path[t-1];
                if(t<=3) for(int j=0;j<2;++j)
                    if((q-disks[j][t].center).norm()<c.rp+c.rb-24) return;
                for(int f=2;f<4;++f) {
                    double radius=t==n||p[f].cd>t?c.rp+c.rb:c.kick_reach;
                    double d=(q-disks[f][t].center).norm()-radius;
                    strict=min(strict,max(d-run[max(0,t-1)],q.x-(c.w-c.rp)-radius));
                    delayed=min(delayed,max(d-run[max(0,t-2)],q.x-(c.w-c.rp)-radius));
                }
            }
            double room=0.75*strict+0.25*delayed;
            double chance=clamp(0.50+room/(370+15*n),0.,1.);
            double value=0.29+1.63*chance-0.007*n+0.000035*clamp(room,-300.,1250.);
            if(value>best.value)best={value,kick,{n,path[n-1]},-1};
        });
    }
    Choice choose(int k) const {
        Choice best;
        V b=ball.point();
        for (int bank=-1;bank<=1;++bank)
            for (int a=0;a<=18;++a) {
                double y=c.gy0()+30+(c.goal-60)*a/18.;
                if (bank<0) y=c.rb-(y-c.rb)*c.e_wall_d/c.e_wall_n;
                if (bank>0) y=c.h-c.rb+(c.h-c.rb-y)*c.e_wall_d/c.e_wall_n;
                consider(k,(V{double(c.w)+80,y}-b).scaled(c.kick_max),best);
            }
        for (V dir:compass)
            for (double speed:{0.20,0.34,0.53,0.76,1.0})
                consider(k,dir*(c.kick_max*speed),best);
        postShots(best);
        indirect(best);
        carry(k,best);
        return best;
    }
    V support(int i, V contact) const {
        double side = contact.y>middle ? 1 : -1;
        return station(i,{clamp(contact.x+3100,0.49*c.w,0.90*c.w),
                          middle-side*(0.16*c.h)});
    }
    V cover(int i,V q) const {
        // Find a position from which the goalkeeper can intercept shots to either
        // post after seeing their direction. Paths use discrete scoring steps.
        if (q.x<420) return station(i,{double(c.rp)+35,clamp(q.y,double(c.gy0()),double(c.gy1()))});
        struct Lane { V samples[18]; int n=0; };
        Lane lanes[5];
        for (int j=0;j<5;++j) {
            double endY=c.gy0()+c.goal*(0.006+0.247*j);
            double dy=endY-q.y;
            double travel=0, speed=c.kick_max;
            for (int t=1;t<=18;++t) {
                travel+=speed; speed*=double(c.bf_n)/c.bf_d;
                if (travel*travel<q.x*q.x+dy*dy) continue;
                V vel{-std::sqrt(max(0.,1-dy*dy/(travel*travel)))*c.kick_max,dy*c.kick_max/travel};
                Ball b{std::llround(q.x),std::llround(q.y),std::llround(vel.x),std::llround(vel.y)};
                for (int n=0;n<t;++n) {
                    int goal=advance(b);
                    lanes[j].samples[n]=b.point(); lanes[j].n=n+1;
                    if (goal) break;
                }
                break;
            }
        }
        double best=-1e20;
        V dest{double(c.rp)+35,middle};
        for (double x:{c.rp+45.,0.067*c.w,0.10*c.w,0.14*c.w,0.185*c.w}) {
            if (x>max(400.,q.x-580)) continue;
            double y=middle+(q.y-middle)*x/q.x;
            for (double off:{-450.,-225.,0.,225.,450.}) {
                V target{x,clamp(y+off,0.22*c.h,0.78*c.h)};
                double worst=1e4, sum=0;
                for (const auto& lane:lanes) {
                    double margin=-1e4;
                    for (int n=0;n<lane.n;++n) {
                        V b=lane.samples[n];
                        double radius=c.kick_reach+0.92*run[n];
                        double clearance=(target-b).norm();
                        if (b.x<0) radius=c.rp+c.rb+0.92*run[n];
                        double slack=radius-clearance;
                        if (b.x<0) slack=min(slack,b.x+c.rb);
                        margin=max(margin,slack);
                    }
                    worst=min(worst,margin); sum+=min(350.,margin);
                }
                double score=worst+0.11*sum-0.21*(target-p[i].p).norm()-0.075*x;
                if (score>best) {best=score;dest=target;}
            }
        }
        return station(i,dest);
    }
    V guard(int i, V ballPos) const {
        double x=double(c.rp)+40;
        double y=middle+(ballPos.y-middle)*x/max(x,ballPos.x);
        if (ballPos.x>1400 && p[0].p.x<ballPos.x-450 && p[0].p.x>700) {
            double ratio=(ballPos.x-x)/(ballPos.x-p[0].p.x);
            if (ratio<3.0) {
                V front=p[0].p+p[0].v*min(4.,(ballPos.x-p[0].p.x)/c.kick_max);
                double shadow=ballPos.y+(front.y-ballPos.y)*ratio;
                double radius=(c.kick_reach+60)*ratio;
                double low=clamp(shadow-radius,double(c.gy0()),double(c.gy1()));
                double high=clamp(shadow+radius,double(c.gy0()),double(c.gy1()));
                double upper=low-c.gy0(), lower=c.gy1()-high;
                double target=upper>lower ? (c.gy0()+low)*0.5 : (c.gy1()+high)*0.5;
                double weight=clamp((high-low)/c.goal,0.,0.85)*
                              clamp(std::abs(lower-upper)/600,0.,1.);
                y+=weight*(target-y);
            }
        }
        return station(i,{x,clamp(y,c.gy0()+80.,c.gy1()-80.)});
    }
    // A direct restart is worthwhile when even an immediately reacting defender
    // cannot reach its flight in the estimated acceleration envelope.
    bool clearDirectShot(V kick) const {
        Ball b=ball;b.vx=std::llround(kick.x);b.vy=std::llround(kick.y);
        for (int t=1;t<=19;++t) {
            int goal=advance(b);
            for (int f=2;f<4;++f) {
                double reach=goal ? c.rp+c.rb : c.kick_reach;
                double slack=(b.point()-disks[f][t].center).norm()-run[t]-reach;
                if (max(slack,b.x-(c.w-c.rp)-reach)<16) return false;
            }
            if (goal) return goal>0;
        }
        return false;
    }
    Choice fallbackOpening() const {
        Choice best;
        for (int j=0;j<64;++j) {
            V dir=compass[j];
            if (dir.x>0.04 || dir.x< -0.96 || dir.y*side<0) continue;
            for (double speed:{0.57,0.74,0.87,1.0}) {
                Ball path=ball;
                path.vx=std::llround(dir.x*speed*c.kick_max);
                path.vy=std::llround(dir.y*speed*c.kick_max);
                soccer::clamp_len(path.vx,path.vy,c.kick_max);
                V kick{double(path.vx),double(path.vy)};
                double risk=0;
                for (int t=1;t<=32;++t) {
                    if (advance(path)) break;
                    V q=path.point();
                    risk=max({risk,threat(2,q,t),threat(3,q,t)});
                    if (risk>=0.99 || (t==1 && (q-disks[0][1].center).norm()<c.rp+c.rb)) break;
                    if (gap(1,q,t)>-45) continue;
                    double value=1.0-std::abs(q.x-0.28*c.w)/c.w
                           -std::abs(std::abs(q.y-middle)-0.16*c.h)/c.h
                           -0.050*std::abs(t-20);
                    value-=risk;
                    if (value>best.value) best={value,kick,{t,q},1};
                    break;
                }
            }
        }
        return best;
    }
    V farPost(V contact) const {
        double across=contact.y>middle ? -1 : 1;
        return {clamp(contact.x+2300,0.60*c.w,0.94*c.w),middle+across*0.11*c.h};
    }
    Choice throughPass(int k) const {
        Choice best;
        int runner=1-k;
        int press=p[2].p.x<p[3].p.x ? 2 : 3, keeper=5-press;
        V target{0.80*c.w, middle+side*0.18*c.h};
        for (int j=0;j<96;++j) {
            double angle=6.283185307179586*j/96.;
            V dir{std::cos(angle),std::sin(angle)};
            if (dir.x<0.16) continue;
            for (double speed:{0.65,0.82,1.0}) {
                Ball b=ball;
                b.vx=std::llround(dir.x*c.kick_max*speed);b.vy=std::llround(dir.y*c.kick_max*speed);
                soccer::clamp_len(b.vx,b.vy,c.kick_max);
                V kick{double(b.vx),double(b.vy)};
                double pressRisk=0,backRisk=0;
                for (int t=1;t<=32;++t) {
                    if (advance(b)) break;
                    V q=b.point();
                    pressRisk=max(pressRisk,threat(press,q,t));
                    if (pressRisk>=0.99 || (t==1 && (q-disks[k][1].center).norm()<c.rp+c.rb-15)) break;
                    V back=disks[keeper][t].center;
                    double reach=c.kick_reach+run[max(0,t-2)]*0.78;
                    backRisk=max(backRisk,clamp(0.5+(reach-(q-back).norm())/(360+18*t),0.,1.));
                    // After a proven interception, allow the defender to move from
                    // the first frame and reject a return exposed to either opponent.
                    if (returnIntercepted && ((t>=p[keeper].cd && gap(keeper,q,t)<60) || pressRisk>0.45)) break;
                    if (gap(runner,q,t)>-55) continue;
                    double distance=(q-target).norm()/c.w;
                    double value=1.6-2.6*distance-0.006*t-0.80*pressRisk-0.74*backRisk+0.45*finish(q,t);
                    if (value>best.value) best={value,kick,{t,q},runner};
                    break;
                }
            }
        }
        return best;
    }
    // Roll both possible flanks up to the rear player's first legal touch,
    // then rate the return with the runner and defenders in their simulated positions.
    Choice buildRestart() {
        Choice best; int bestSide=side; double bestValue=-1e10;
        const auto root=currentGame();
        int preferred=side;
        for (int flank:{preferred,-preferred}) {
            for (int route=0;route<5;++route) {
                const double xs[]={-0.18,-0.32,-0.48,-0.62,-0.18};
                const double power[]={0.74,0.86,0.72,0.85,0.54};
                V shot=V{xs[route],flank*std::sqrt(1-xs[route]*xs[route])}*(c.kick_max*power[route]);
                Ball free=ball;free.vx=std::llround(shot.x);free.vy=std::llround(shot.y);
                Meet meet{0,{}}; double room=1e6;
                for (int t=1;t<=25;++t) {
                    if (advance(free)) break;
                    room=min(room,gap(2,free.point(),t));
                    if (gap(1,free.point(),t)<-25) {meet={t,free.point()};break;}
                }
                if (!meet.tick || room< -460) continue;
                auto g=root;
                for (int t=0;t<=meet.tick+3;++t) {
                    V q{double(g.bx),double(g.by)};
                    auto pos=[&](int j){return V{double(g.px[j]),double(g.py[j])};};
                    auto vel=[&](int j){return V{double(g.pvx[j]),double(g.pvy[j])};};
                    if ((q-pos(2)).norm()<=c.kick_reach) break;
                    if (t && (q-pos(1)).norm()<=c.kick_reach) {
                        Policy f=*this; f.observe(g.observe(0)); f.side=flank;
                        Choice next=f.throughPass(1);
                        if (next.receiver>=0) {
                            double v=next.value+0.14*clamp(room/1000.,-1.,1.)
                                -0.009*std::abs(t-16)-0.03*(flank!=preferred);
                            if (v>bestValue) {bestValue=v;best={v,shot,meet,1};bestSide=flank;}
                        }
                        break;
                    }
                    soccer::Action a[4]{};
                    int left=clamp(meet.tick-t,1,25);
                    V lead={0.93*c.w,middle+flank*0.18*c.h};
                    V acc[4]={(lead-pos(0))*0.19-vel(0),
                        (meet.point-pos(1)-vel(1)*coast[left]).scaled(c.acc_max),
                        (meet.point-pos(2)-vel(2)*coast[left]).scaled(c.acc_max),
                        (V{0.85*c.w,middle+(q.y-middle)*0.12}-pos(3))*0.16-vel(3)};
                    for (int j=0;j<4;++j) {
                        if (acc[j].norm2()>c.acc_max*c.acc_max) acc[j]=acc[j].scaled(c.acc_max);
                        a[j].ax=std::llround(acc[j].x)*(j<2?1:-1);a[j].ay=std::llround(acc[j].y);
                    }
                    if (!t) {a[0].kx=std::llround(shot.x);a[0].ky=std::llround(shot.y);}
                    if (g.step(a)>=0) break;
                }
            }
        }
        side=bestSide;
        return best.receiver<0 ? fallbackOpening() : best;
    }
    // Score time and interception margin when a lead or a late tie warrants keeping the ball.
    Choice recycle(int k) const {
        Choice best;
        for (V dir:compass) for (double speed:{0.27,0.43,0.63,0.82,1.0}) {
            Ball b=ball;b.vx=std::llround(c.kick_max*speed*dir.x);b.vy=std::llround(c.kick_max*speed*dir.y);
            soccer::clamp_len(b.vx,b.vy,c.kick_max); V shot{double(b.vx),double(b.vy)};
            double room=1e5;
            for (int t=1;t<=33;++t) {
                if (advance(b)) break;
                V q=b.point();
                for (int f=2;f<4;++f) room=min(room,gap(f,q,t)+run[t]-run[max(0,t-1)]);
                if (room<85 || q.x<c.w*0.10) break;
                if (t<=2 && ((q-disks[k][t].center).norm()<c.rp+c.rb-15 ||
                              (q-disks[1-k][t].center).norm()<c.rp+c.rb-15)) break;
                for (int j=0;j<2;++j) {
                    if (t<(j==k?c.kick_cooldown+1:p[j].cd) || gap(j,q,t)>-75) continue;
                    double after=min(gap(2,q,t),gap(3,q,t));
                    double value=clamp(room/1400.,0.,1.)+0.40*clamp(after/2000.,0.,1.)
                                +0.028*t+0.52*q.x/c.w-0.16*std::abs(q.y-middle)/middle;
                    if (value>best.value) best={value,shot,{t,q},j};
                }
            }
        }
        return best;
    }
    V outlet(V q) const {
        double x=clamp(q.x-2250,0.23*c.w,0.67*c.w);
        double y=middle+(q.y>middle ? -1 : 1)*0.275*c.h;
        return {x,y};
    }
    V screen(int i,V q) const {
        // Cover the shooting lane from the goal side while the opponent can play first.
        double x=clamp(q.x-1550,0.11*c.w,0.34*c.w);
        double post=middle+(q.y>middle ? 1 : -1)*0.34*c.goal;
        double y=post+(q.y-post)*(x/max(x,q.x));
        return station(i,{x,clamp(y,0.18*c.h,0.82*c.h)});
    }
    // Pick the best physically attainable block, even if every point is just
    // outside the estimated kicking disk. Retreating to the line cannot save it.
    V saveFlight(int i) const {
        Ball b=ball;
        double best=-1e10; Meet target{1,ball.point()};
        for (int t=1;t<=horizon;++t) {
            int goal=advance(b);
            double radius=goal||t<p[i].cd ? c.rp+c.rb : c.kick_reach;
            double slack=radius+run[t]-(b.point()-disks[i][t].center).norm();
            slack=min(slack,double(b.x-c.rp)+radius);
            if (slack>best) {best=slack;target={t,b.point()};}
            if (slack>10 || goal) break;
        }
        return pursuit(i,target);
    }
    V anticipate(int i,Meet contact,V baseline) const {
        if (contact.tick>9 || contact.point.x>0.70*c.w || contact.point.x<480) return baseline;
        constexpr int rays=7, moves=8;
        double margin[2][moves+1][rays];
        V accel[2][moves+1];
        for (int j=0;j<2;++j) {
            for (int h=0;h<moves;++h) accel[j][h]=compass[h*8]*c.acc_max;
            accel[j][moves]=j==i ? baseline : V{};
        }
        int count=0;
        for (int ray=0;ray<rays;++ray) {
            double frac=double(ray)/(rays-1);
            double dy=c.gy0()+5+frac*(c.goal-10)-contact.point.y;
            double travel=0,step=c.kick_max;
            double length=std::hypot(contact.point.x+12,dy);
            for (int t=1;t<22 && travel<length;++t) {travel+=step;step*=double(c.bf_n)/c.bf_d;}
            if (travel<length) continue;
            double uy=dy/travel;
            Ball b{std::llround(contact.point.x),std::llround(contact.point.y),
                   -std::llround(c.kick_max*std::sqrt(max(0.,1-uy*uy))),std::llround(c.kick_max*uy)};
            for (auto& m:margin) for (auto& h:m) h[count]=-3500;
            bool scored=false;
            for (int n=1;n<=22;++n) {
                int goal=advance(b);
                int t=n+contact.tick;
                for (int j=0;j<2;++j) for (int h=0;h<=moves;++h) {
                    double reach=(goal || p[j].cd>t) ? c.rp+c.rb : c.kick_reach;
                    V centre=disks[j][t].center+accel[j][h]*coast[t];
                    double room=reach+run[t-1]-(b.point()-centre).norm();
                    room=min(room,double(b.x-c.rp)+reach);
                    margin[j][h][count]=max(margin[j][h][count],room);
                }
                if (goal) {scored=goal<0;break;}
            }
            if (scored) ++count;
        }
        if (!count) return baseline;
        double best=-1e20; V pick=baseline;
        for (int a=0;a<=moves;++a) for (int b=0;b<=moves;++b) {
            double worst=1000,sum=0;
            for (int r=0;r<count;++r) {
                double m=max(margin[0][a][r],margin[1][b][r]);
                worst=min(worst,m); sum+=clamp(m,-750.,320.);
            }
            V action=accel[i][i==0?a:b];
            double value=min(worst,260.)+0.18*sum-(action-baseline).norm()*0.53;
            if (value>best) {best=value;pick=action;}
        }
        return pick;
    }
    // Group scoring paths by crossing height and by whether they rebound. Each
    // group contributes its least covered shot; adjacent samples of a straight
    // shot should not drown out a narrower bank shot.
    V protectLanes(int j,Meet contact,V baseline) const {
        if(contact.tick>13 || contact.point.x<280 || contact.point.x>0.77*c.w) return baseline;
        constexpr int bins=18,moves=17;
        struct Threat {
            double priority=-1e8;
            int n=0;
            std::array<V,24> path;
        };
        Threat lanes[bins];
        V q=contact.point;
        int delay=contact.tick;
        auto add=[&](V kick,const auto& path,int n) {
            double defense=-1e6;
            bool reflected=false;
            V expected=kick;
            for(int t=1;t<=n;++t) {
                V v=path[t-1]-(t==1?q:path[t-2]);
                if(t>1 && (v-expected).norm2()>65*65) reflected=true;
                expected=v*(double(c.bf_n)/c.bf_d);
                for(int k=0;k<2;++k) {
                    int h=delay+t;
                    double radius=(t==n||p[k].cd>h)?c.rp+c.rb:c.kick_reach;
                    double mobility=run[max(0,t-1)]+0.45*run[delay];
                    double room=radius+mobility-(path[t-1]-disks[k][h].center).norm();
                    defense=max(defense,min(room,path[t-1].x-c.rp+radius));
                }
            }
            int bin=int(clamp((path[n-1].y-c.gy0())/c.goal,0.,0.999)*9)+9*int(reflected);
            double priority=-defense-6*n;
            if (priority<=lanes[bin].priority) return;
            lanes[bin].priority=priority;
            lanes[bin].n=n;
            std::copy_n(std::begin(path),n,lanes[bin].path.begin());
        };
        goalFlights(q,-1,3,add);
        for(double fraction:{0.006,0.12,0.31,0.5,0.69,0.88,0.994}) {
            double dy=c.gy0()+fraction*c.goal-q.y,dist=0,speed=c.kick_max;
            double length=std::hypot(q.x+9,dy);
            for (int n=0;n<24 && dist<length;++n) {
                dist+=speed;
                speed*=double(c.bf_n)/c.bf_d;
            }
            if(dist<length)continue;
            double uy=dy/dist;
            Ball b{std::llround(q.x),std::llround(q.y),-std::llround(c.kick_max*std::sqrt(max(0.,1-uy*uy))),std::llround(c.kick_max*uy)};
            V kick{double(b.vx),double(b.vy)};
            std::array<V,24> path;
            for (int t=0;t<24;++t) {
                int goal=advance(b);
                path[t]=b.point();
                if (goal) {
                    if (goal<0) add(kick,path,t+1);
                    break;
                }
            }
        }
        double hardest=-1e6;
        for(auto& l:lanes)hardest=max(hardest,l.priority);
        if(hardest< -680) return baseline;
        double best=-1e20;V pick=baseline;
        for(int a=0;a<moves;++a) {
            V move=a==16?baseline:compass[a*4]*c.acc_max;
            double score=0,weights=0;
            for(auto& l:lanes)if(l.n) {
                double margin=-1e6;
                for(int t=1;t<=l.n;++t) {
                    int h=t+delay, persist=min(7,delay+1);
                    int free=max(0,h-persist);
                    V where=disks[j][h].center+move*((run[h]-run[free])/c.acc_max);
                    double radius=(t==l.n || p[j].cd>h)?c.rp+c.rb:c.kick_reach;
                    double room=radius+run[free]-(l.path[t-1]-where).norm();
                    margin=max(margin,min(room,l.path[t-1].x-c.rp+radius));
                }
                double weight=std::exp(clamp((l.priority-hardest)/120.,-12.,0.));
                score+=weight*clamp(margin,-450.,420.);weights+=weight;
            }
            score=score/max(1e-8,weights)-0.55*(move-baseline).norm();
            if(score>best){best=score;pick=move;}
        }
        return pick;
    }
    // The disk race neglects contact while the ball rolls. Replay the close
    // race with all four bodies, trying four steps of a new run before pursuit.
    // Keep the previous movement when none of the runs buys a kicking chance.
    V raceControl(int i,const Meet (&meet)[4],int rival,int goal,V baseline) const {
        int deadline=min(meet[rival].tick,meet[i].tick);
        if (deadline>13 || (!goal && meet[i].tick>meet[rival].tick+3)) return baseline;
        if (ready(2)||ready(3)) return baseline;
        auto root=currentGame();
        int duration=min(18,deadline+6);
        double best=-1e9;V chosen=baseline;
        for(int mode=0;mode<17;++mode) {
            V first=mode==0 ? baseline : compass[(mode-1)*4]*c.acc_max;
            auto g=root;
            double value=-1e3;
            for(int t=0;t<duration;++t) {
                soccer::Action acts[4]{};
                for(int j=0;j<4;++j) {
                    int left=clamp(meet[j].tick-t,1,horizon);
                    V target=meet[j].point;
                    V pos{double(g.px[j]),double(g.py[j])},vel{double(g.pvx[j]),double(g.pvy[j])};
                    V force=(target-pos-vel*coast[left]).scaled(c.acc_max);
                    if(j==i && t<4)force=first;
                    acts[j].ax=std::llround(force.x)*(j<2?1:-1);
                    acts[j].ay=std::llround(force.y);
                }
                int scored=g.step(acts);
                if(scored>=0){value=scored==1?-1500:850;break;}
                V q{double(g.bx),double(g.by)};
                double d[4];
                for(int j=0;j<4;++j) d[j]=(q-V{double(g.px[j]),double(g.py[j])}).norm()+(g.cd[j]?1000.:0.);
                double foe=min(d[2],d[3]),us=min(d[0],d[1]);
                if(us<=c.kick_reach || foe<=c.kick_reach) {
                    double delay=t+1;
                    if(us<=c.kick_reach && foe>c.kick_reach) value=650+0.16*min(900.,foe-c.kick_reach)-5*delay;
                    else if(us<=c.kick_reach) value=215-3*delay;
                    else value=-min(800.,max(0.,d[i]-c.kick_reach))*0.47;
                    break;
                }
            }
            value-=0.8*(first-baseline).norm();
            if(mode==0 || value>best) {best=value;chosen=first;}
        }
        return best>150 ? chosen : baseline;
    }
    // Choose the least covered lane to either post before the kickoff vector is
    // observable. Move only if our existing first step would forfeit the block.
    V restartBlock(int i, V baseline) const {
        struct Block { double margin=-1e10; Meet meet{1,{}}; };
        double worst=1e10;
        Block target, partner;
        for (int ray=0;ray<=12;++ray) {
            double dy=c.gy0()+c.goal*(0.01+0.98*ray/12.)-ball.y;
            double length=std::hypot(double(ball.x)+18,dy);
            double speed=0.988*c.kick_max, travel=0, step=speed;
            for (int t=1;t<=22 && travel<length;++t) {
                travel+=step;
                step*=double(c.bf_n)/c.bf_d;
            }
            if (travel<length) continue;
            double uy=dy/travel;
            Ball shot=ball;
            shot.vx=-std::llround(speed*std::sqrt(max(0.,1-uy*uy)));
            shot.vy=std::llround(speed*uy);
            Block blocks[2];
            int goal=0;
            for (int t=1;t<=22;++t) {
                goal=advance(shot);
                if (goal) break;
                V q=shot.point();
                for (int j=0;j<2;++j) {
                    double margin=c.kick_reach+run[t]-(q-p[j].p).norm();
                    if (margin>blocks[j].margin) blocks[j]={margin,{t,q}};
                }
            }
            if (goal!=-1) continue;
            double defense=max(blocks[0].margin,blocks[1].margin);
            if (defense<worst) {
                worst=defense;
                target=blocks[i];
                partner=blocks[1-i];
            }
        }
        if (target.margin< -8 || target.margin<partner.margin-35) return baseline;
        int t=target.meet.tick;
        double original=c.kick_reach+run[t-1]-
            (target.meet.point-p[i].p-baseline*coast[t]).norm();
        if (original>8 || target.margin-original<18) return baseline;
        return pursuit(i,target.meet);
    }
    soccer::Action act(const soccer::Obs& o) {
        observe(o);
        int i=o.idx;
        Meet m[4]; int goal=0; V cross;
        freeRace(m,goal,cross);
        int own = m[0].tick<=m[1].tick ? 0 : 1;
        int rival = m[2].tick<=m[3].tick ? 2 : 3;
        int k=ready(0)?0:(ready(1)?1:-1);
        V acc, kick;
        bool placed = ball.x==c.w/2 && ball.vx==0 && ball.vy==0 &&
                      p[0].v.norm2()+p[1].v.norm2()+p[2].v.norm2()+p[3].v.norm2()==0;
        if (placed) {
            opening=int(o.t);
            side=ball.y>middle ? 1 : -1;
            phase=ready(0) ? ReceiveBack : OpenPlay;
            returnDue=-1;
            theirRestart=!ready(0);
        }
        // A fresh cooldown identifies who actually kicked on the preceding frame.
        const bool ourTouch=p[0].cd==c.kick_cooldown || p[1].cd==c.kick_cooldown;
        const bool theirTouch=p[2].cd==c.kick_cooldown || p[3].cd==c.kick_cooldown;
        const bool rearCutsReturn=p[3].cd==c.kick_cooldown && p[3].p.x>0.55*c.w;
        if (o.t<=returnDue && theirTouch && !ourTouch && (seenWideReturn || rearCutsReturn))
            returnIntercepted=true;
        if (theirTouch || p[0].cd==c.kick_cooldown) returnDue=-1;
        if (theirRestart && !ourTouch && p[3].cd==c.kick_cooldown && o.t-opening<=38 &&
            p[3].p.x>0.56*c.w && std::abs(p[3].p.y-middle)>0.14*c.h && ball.vx<0 &&
            p[2].p.x<0.55*c.w && (p[2].p.y-middle)*(p[3].p.y-middle)<0 &&
            std::abs(p[2].p.y-p[3].p.y)>0.22*c.h)
            seenWideReturn=true;
        if (o.t-opening>38 || ready(2) || ready(3)) phase=OpenPlay;
        if (placed || o.t>passDue || !passOnCourse() || ready(2) || ready(3))
            passReceiver=-1;
        if (placed || ready(2) || ready(3)) driveUntil=-1;
        bool protectingLead=o.my_score>o.opp_score && o.opp_score>0;
        bool lateTie=o.my_score==o.opp_score && o.opp_score>0 && o.left<470 && o.left>78;
        bool hold=protectingLead || lateTie;
        // Keep offering a second outlet while the recovery stays uncontested.
        if (placed || ready(2) || ready(3) || goal<0) counterUntil=-1;
        if (k>=0 && !placed && phase==OpenPlay && !ready(2) && !ready(3) && ball.x<c.w*0.43)
            counterUntil=o.t+34;
        int supportingRunner=-1;
        if (k>=0) {
            passReceiver=-1;
            Choice plan=choose(k);
            if (phase==ReceiveBack && ((k==0 && placed) || k==1)) {
                if (plan.receiver==-1 && plan.value>1.30 && (!placed || clearDirectShot(plan.kick))) phase=OpenPlay;
                else {
                    Choice pass=k==0 ? buildRestart() : throughPass(k);
                    if (pass.receiver>=0) {
                        plan=pass;
                        if (k==1) {
                            phase=ReceiveFront;
                            returnDue=o.t+pass.meet.tick+2;
                        }
                    } else phase=OpenPlay;
                }
            } else phase=OpenPlay;
            if (hold && !placed && !ready(2) && !ready(3) && !(plan.receiver==-1 && clearDirectShot(plan.kick))) {
                Choice keep=recycle(k);
                if (keep.value>0.95) {plan=keep;phase=OpenPlay;}
            }
            if (phase==OpenPlay && plan.receiver>=0 && plan.receiver!=k) {
                passReceiver=plan.receiver;
                passDue=o.t+plan.meet.tick;
                passTarget=plan.meet.point;
                expectedBall={ball.x,ball.y,std::llround(plan.kick.x),std::llround(plan.kick.y)};
                advance(expectedBall);
            }
            if (plan.receiver>=0) supportingRunner=1-plan.receiver;
            driveUntil=plan.drive.norm2()>0 ? o.t+plan.meet.tick : -1;
            driving=plan.drive;driver=k;
            if (i==k) kick=plan.kick;
            if (i==plan.receiver) acc=pursuit(i,plan.meet);
            else if (i!=k && ball.x>0.43*c.w)
                acc=station(i,farPost(plan.meet.point));
            else if (i==1) acc=guard(i,ball.point());
            else acc=support(i,plan.meet.point);
        } else {
            int keeper=p[0].p.x<p[1].p.x-240 ? 0 : 1;
            int front=1-keeper;
            bool advantage=m[own].tick<=m[rival].tick;
            int chase=front;
            if (own==keeper && (m[keeper].tick+2<m[rival].tick ||
                (m[keeper].point.x<0.14*c.w && m[keeper].tick<=m[rival].tick+1)))
                chase=keeper;
            if (goal<0 && m[i].tick<horizon) acc=pursuit(i,m[i]);
            else if (i==chase) {
                if (m[rival].tick+2<m[i].tick && goal>=0) acc=screen(i,m[rival].point);
                else acc=pursuit(i,m[i]);
            } else if (advantage && m[own].point.x>0.45*c.w && m[own].tick+2<=m[rival].tick)
                acc=station(i,farPost(m[own].point));
            else acc=cover(i,m[rival].point);
        }
        if (k<0 && passReceiver>=0) {
            if (m[rival].tick+1<m[passReceiver].tick || goal<0) {
                passReceiver=-1;
            } else {
                // Both processes retain the same destination while the actual ball follows
                // the pass. A collision, opposing touch or a lost race releases the receiver.
                if (i==passReceiver) acc=pursuit(i,{int(passDue-o.t),passTarget});
                advance(expectedBall);
            }
        }
        if (phase==ReceiveBack && i==0)
            acc=station(i,{0.93*c.w,middle+side*0.18*c.h});
        if (k<0 && phase!=OpenPlay) {
            int target=phase==ReceiveBack ? 1 : 0;
            if (i==target) acc=pursuit(i,m[i]);
            else if (i==1) acc=guard(i,ball.point());
        }
        if (hold && phase==OpenPlay && goal>=0 && !ready(2) && !ready(3)) {
            if (k>=0 && i!=k && i!=passReceiver)
                acc=station(i,outlet(ball.point()));
            else if (k<0 && m[own].tick+2<m[rival].tick && i!=own && i!=passReceiver)
                acc=station(i,outlet(m[own].point));
        }
        if (o.t<=counterUntil && phase==OpenPlay && !hold && !ready(2) && !ready(3) && goal>=0 &&
            ((k>=0 && i==supportingRunner) || (k<0 && m[own].tick+3<m[rival].tick &&
                                          i!=own && i!=passReceiver))) {
            V q=k>=0 ? ball.point() : m[own].point;
            double flank=q.y>middle?-1.:1.;
            double x=clamp(q.x+4200,0.47*c.w,0.86*c.w);
            double y=middle+flank*0.09*c.h;
            acc=station(i,{x,y});
        }
        if (i==driver && o.t<driveUntil) acc=driving;
        if (k<0 && phase==OpenPlay && passReceiver<0) {
            if (goal<0 && m[rival].tick>0) acc=saveFlight(i);
            else if (m[rival].tick<m[own].tick && (i==1 || p[i].p.x<m[rival].point.x))
                acc=i==1 ? protectLanes(i,m[rival],acc) : anticipate(i,m[rival],acc);
        }
        if (i==0 && k<0 && phase==OpenPlay && passReceiver<0 && goal>=0 &&
            m[rival].tick<m[i].tick && p[1].p.x<m[rival].point.x-500 &&
            (p[i].p-m[rival].point).norm()<3500) {
            V inward=V{-m[rival].point.x,middle-m[rival].point.y}.scaled(550);
            acc=pursuit(i,{max(4,m[rival].tick+1),m[rival].point+inward});
        }
        if (k<0 && phase==OpenPlay && passReceiver<0 && goal<=0 &&
           (goal<0 || m[i].tick<=m[1-i].tick+1))
            acc=raceControl(i,m,rival,goal,acc);
        acc=breakPostTrap(i,o.t,k<0 && phase==OpenPlay && passReceiver<0 && goal>=0,acc);
        if (placed && k<0 && (ready(2) || ready(3))) acc=restartBlock(i,acc);
        return {std::llround(acc.x),std::llround(acc.y),std::llround(kick.x),std::llround(kick.y),0};
    }
};
}

#define SOCCER_OBSERVATION_POLICY possession::Policy

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    soccer::Config c; soccer::Obs o;
    std::string magic;
    int version,stepMs,firstMs;
    if (!(std::cin>>magic>>version>>c.w>>c.h>>c.goal>>c.chamfer>>c.rp>>c.rb
          >>c.acc_max>>c.pf_n>>c.pf_d>>c.bf_n>>c.bf_d>>c.kick_max>>c.kick_reach>>c.kick_cooldown
          >>c.e_wall_n>>c.e_wall_d>>c.e_ball_n>>c.e_ball_d>>c.e_pp_n>>c.e_pp_d
          >>c.steps>>c.stall>>c.msg_max>>o.idx>>stepMs>>firstMs)) return 0;
    possession::Policy policy(c);
    while (std::cin>>o.t>>o.left>>o.my_score>>o.opp_score>>o.mate_msg>>o.bx>>o.by>>o.bvx>>o.bvy) {
        for (auto& p:o.pl)
            if (!(std::cin>>p.x>>p.y>>p.vx>>p.vy>>p.cd)) return 0;
        auto a=policy.act(o);
        std::cout<<a.ax<<' '<<a.ay<<' '<<a.kx<<' '<<a.ky<<' '<<a.msg<<'\n'<<std::flush;
    }
    return 0;
}
