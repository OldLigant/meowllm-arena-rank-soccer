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
struct Choice { double value = -1e9; V kick; Meet meet{0,{}}; int receiver = -1; };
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
    Player p[4]{};
    Disk disks[4][horizon+1]{};
    Ball ball{};
    int opening = -100, side = 1;
    enum Phase { OpenPlay, ReceiveBack, ReceiveFront };
    Phase phase = OpenPlay;
    int passReceiver = -1;
    i64 passDue = -1;
    V passTarget;
    Ball expectedBall{};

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
    // Predict the next shot from a reception. The nearer opponent presses the ball,
    // the other protects their goal. Sample the entire mouth against both projected velocities.
    double finish(V q,int time) const {
        if (q.x<0.40*c.w) return 0;
        Player foe[2];
        int press=gap(2,q,time)<gap(3,q,time)?2:3;
        for (int i=2;i<4;++i) {
            bool hold=i!=press;
            V target=q;
            if (hold) {
                double depth=clamp(0.12*(c.w-q.x),350.,1250.);
                target={c.w-depth,middle+(q.y-middle)*depth/max(depth,c.w-q.x)};
            }
            V delta=target-disks[i][time].center;
            double distance=max(1.,delta.norm());
            V shift=delta*(min(run[time],distance)/distance);
            V where=disks[i][time].center+shift;
            where.x=clamp(where.x,double(c.rp),double(c.w-c.rp));
            where.y=clamp(where.y,double(c.rp),double(c.h-c.rp));
            V velocity=p[i].v*std::pow(double(c.pf_n)/c.pf_d,time)+
                        delta*(min(0.9*c.acc_max*coast[time],distance*0.15)/distance);
            foe[i-2]={where,velocity,0};
        }
        double best=0;
        for (int a=0;a<7;++a) {
            double target=c.gy0()+45+(c.goal-90)*a/6.;
            V shot=(V{double(c.w)+80,target}-q).scaled(c.kick_max);
            Ball b{std::llround(q.x),std::llround(q.y),std::llround(shot.x),std::llround(shot.y)};
            double safe=1;
            for (int t=1;t<=18 && safe>best;++t) {
                int goal=advance(b);
                for (auto& f:foe) {
                    double clearance=(b.point()-f.p-f.v*coast[t]).norm()-
                                      c.kick_reach-run[max(0,t-2)];
                    safe=min(safe,clamp(0.5+clearance/(360+22*t),0.,1.));
                }
                if (goal!=0) {
                    if (goal>0) best=max(best,safe);
                    break;
                }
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
        return best;
    }
    V support(int i, V contact) const {
        double side = contact.y>middle ? 1 : -1;
        return station(i,{clamp(contact.x+3100,0.49*c.w,0.90*c.w),
                          middle-side*(0.16*c.h)});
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
    // A two-pass restart. The runner crosses midfield while the ball travels sideways.
    // Search the return's speed and angle using the runner's actual velocity at reception.
    Choice relay(int k, bool first) const {
        Choice best;
        for (int j=0;j<64;++j) {
            V dir=compass[j];
            if (first && (dir.x>0.04 || dir.x< -0.60 || dir.y*side<0)) continue;
            if (!first && dir.x<0.12) continue;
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
                    if (risk>=0.99 || (t==1 && (q-disks[k][1].center).norm()<c.rp+c.rb)) break;
                    if (gap(1-k,q,t)>-45) continue;
                    double value = first ?
                        1.0 - std::abs(q.x-0.33*c.w)/c.w - std::abs(std::abs(q.y-middle)-0.16*c.h)/c.h
                              - 0.010*std::abs(t-13) :
                        0.9 - (q-V{0.81*c.w,middle}).norm()/c.w - 0.006*t
                        + 0.85*finish(q,t);
                    value-=risk;
                    if (value>best.value) best={value,kick,{t,q},1-k};
                    break;
                }
            }
        }
        return best;
    }
    V screen(int i,V q) const {
        // Cover the shooting lane from the goal side while the opponent can play first.
        double x=clamp(q.x-1550,0.11*c.w,0.34*c.w);
        double post=middle+(q.y>middle ? 1 : -1)*0.34*c.goal;
        double y=post+(q.y-post)*(x/max(x,q.x));
        return station(i,{x,clamp(y,0.18*c.h,0.82*c.h)});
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
        }
        if (o.t-opening>38 || ready(2) || ready(3)) phase=OpenPlay;
        if (placed || o.t>passDue || !passOnCourse() || ready(2) || ready(3))
            passReceiver=-1;
        if (k>=0) {
            passReceiver=-1;
            Choice plan=choose(k);
            if (phase==ReceiveBack && ((k==0 && placed) || k==1)) {
                if (plan.receiver==-1 && plan.value>1.30) phase=OpenPlay;
                else {
                    Choice pass=relay(k,k==0);
                    if (pass.receiver>=0) {
                        plan=pass;
                        if (k==1) phase=ReceiveFront;
                    } else phase=OpenPlay;
                }
            } else phase=OpenPlay;
            if (phase==OpenPlay && plan.receiver>=0 && plan.receiver!=k) {
                passReceiver=plan.receiver;
                passDue=o.t+plan.meet.tick;
                passTarget=plan.meet.point;
                expectedBall={ball.x,ball.y,std::llround(plan.kick.x),std::llround(plan.kick.y)};
                advance(expectedBall);
            }
            if (i==k) kick=plan.kick;
            if (i==plan.receiver) acc=pursuit(i,plan.meet);
            else if (i==1 && (plan.receiver!=1 || k==1)) acc=guard(i,ball.point());
            else acc=support(i,plan.meet.point);
        } else {
            bool sweep = own==1 && ((m[1].tick+3<=m[rival].tick && m[1].point.x<0.43*c.w)
                          || (m[1].point.x<0.13*c.w && m[1].tick<=m[rival].tick+1));
            bool take= i==(sweep ? 1 : 0);
            if (goal<0 && m[i].tick < horizon) take=true;
            if (i==0 && !sweep && m[rival].tick+2<m[0].tick && goal>=0)
                acc=screen(i,m[rival].point);
            else if (take) acc=pursuit(i,m[i]);
            else if (i==1)
                acc=guard(i,goal<0 ? cross : m[rival].point);
            else acc=support(i,m[own].point);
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
            acc=station(i,{0.82*c.w,middle+side*0.115*c.h});
        if (k<0 && phase!=OpenPlay) {
            int target=phase==ReceiveBack ? 1 : 0;
            if (i==target) acc=pursuit(i,m[i]);
            else if (i==1) acc=guard(i,ball.point());
        }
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
