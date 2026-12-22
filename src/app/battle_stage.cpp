// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/battle_stage.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
namespace {
constexpr float foe_z=space::focal/82,party_z=1.47f;
float smooth(float a,float b,float x) {
    x=std::clamp((x-a)/(b-a),0.f,1.f);
    return x*x*(3-2*x);
}
float mix(float a,float b,float t) {return a+(b-a)*t;}
// The hue of an effect at full strength, so dark art still gives light.
Vec3 bright(const Cutout& c,float to) {
    const float top=std::max({c.tint[0],c.tint[1],c.tint[2],.05f});
    // White holds three colors. Without a limit it would drown the scene.
    const float white=std::max(1.f,(c.tint[0]+c.tint[1]+c.tint[2])/top/1.6f);
    return Vec3{c.tint[0],c.tint[1],c.tint[2]}*(to/top/white);
}
constexpr Vec3 steel{1.2f,.8f,1.6f};
} // namespace

void Director::wave(float x,float z,float power,Vec3 color) {
    now.waves[wave_at++%now.waves.size()]={x,z,0,power,color};
}
void Director::light(Vec3 at,float power,Vec3 color) {
    // Keep the four strongest.
    auto weakest=std::ranges::min_element(now.lights,{},&Stage::Light::power);
    if(power>weakest->power) *weakest={at,power,color};
}
void Director::sparks(Stage::Sparks s) {
    if(now.sparks.size()>=8) now.sparks.erase(now.sparks.begin());
    now.sparks.push_back(s);
}

const Stage& Director::update(const BattlePicture& p,unsigned frames,float seconds,bool calm) {
    const bool opening=!started;
    const float dt=frames/60.f,rate=frames>1?1.f/frames:1.f; // rate calms the camera
    started=true;
    now.time+=seconds;
    now.sprites.clear();
    now.glows.clear();
    now.lights={};
    now.shadows={};

    // The game's fades live in its palette. A pale backdrop is the flash
    // at the start, a red one a blow, a darker grid the way out.
    const float r=(p.backdrop>>16&255)/255.f,g=(p.backdrop>>8&255)/255.f,b=(p.backdrop&255)/255.f;
    now.white=std::min({r,g,b})*(calm?.35f:1.f);
    now.level=std::clamp(std::max({p.grid&255,p.grid>>8&255,p.grid>>16&255})/140.f,0.f,1.f);
    now.steady=now.white<.02f && now.level>.98f;
    const bool black=!(p.backdrop&0xffffff);
    if(now.steady && r<.1f) {
        now.back={r,g,b};
        now.sky=black?.22f:1.f;
        if(black && !now.scenery) now.scenery=std::make_shared<const std::array<std::uint32_t,320*224>>(p.ground);
    }

    arrived=opening && p.revealed>=1?1.f:std::max(arrived,std::min(p.revealed,arrived+dt/1.15f));
    for(auto& w:now.waves) w.age=std::min(w.age+dt,9.f);
    for(auto& q:now.bursts) q.age+=dt;
    for(auto& q:now.sparks) q.age+=dt;
    std::erase_if(now.bursts,[](const auto& q){return q.age>2.2f;});
    std::erase_if(now.sparks,[](const auto& q){return q.age>q.life+.1f;});
    blow_age+=dt;
    red*=std::exp(-dt*3);
    shake*=std::exp(-dt*8);
    for(auto& f:foes) f.age+=dt;

    const Figure *hero=nullptr,*foe=nullptr;
    std::array<bool,8> seen{};
    bool effect_near=false;
    for(const auto& f:p.figures) {
        if(f.kind==Figure::Member && f.acting && f.state==2) hero=&f;
        if(f.kind==Figure::Enemy && f.acting && f.state>=2 && f.picture->area) foe=&f;
    }

    auto middle=[](const Figure& f) {return f.x+(f.picture->left+f.picture->right)*.5f;};
    // One technique for a whole group is cast from the center of the screen,
    // away from its first target. It then breaks out over each enemy.
    const auto* first=hero && hero->target>=8 && hero->target<16 && foes[hero->target-8].here?&foes[hero->target-8].last:nullptr;
    const bool casting=hero && hero->y+hero->picture->bottom>150;
    const bool wide=casting && first && std::abs(middle(*hero)-middle(*first))>44;

    const bool shown=std::ranges::any_of(p.figures,[](const Figure& f) {return f.kind==Figure::Effect && f.shown;});

    // Blows first, so their colors are known when the target reacts.
    for(const auto& f:p.figures) {
        if(f.kind!=Figure::Effect || !f.shown || f.picture->area<6) continue;
        blow=bright(*f.picture,1.6f);
        blow_age=0;
    }
    float struck_x=0;
    int struck=0;
    for(const auto& f:p.figures) if(f.kind==Figure::Enemy && f.place<8) {
        auto& foe_now=foes[f.place];
        const auto& c=*f.picture;
        if(!c.area) continue;
        const float bottom=float(f.y+c.bottom);
        if(!foe_now.here || foe_now.gone) {
            const float feet=bottom<106?120.f:std::min(bottom,122.f);
            foe_now={};
            foe_now.here=true;
            foe_now.z=space::ground(feet);
        }
        const bool visible=f.shown || f.hit;
        foe_now.missing=visible?0:foe_now.missing+frames;
        if(foe_now.missing>20) continue;
        seen[f.place]=true;
        const float z=std::min(foe_now.z,bottom>124?space::ground(bottom):foe_now.z);
        const float x=space::x(f.x+(c.left+c.right)*.5f,z);
        const float middle=space::y(f.y+(c.top+c.bottom)*.5f,z);
        if(f.hit>foe_now.hit) {
            const Vec3 color=blow_age<.5f?blow:steel;
            foe_now.age=0;
            foe_now.color=color;
            wave(x,z,1,color);
            sparks({{x,middle,z-.25f},0,.65f,.7f,.4f,1.2f,.012f,color,{2,1.8f,2},150});
            shake=std::max(shake,1.f);
        }
        foe_now.hit=f.hit;
        if(f.hit) {struck_x+=x;++struck;}
        foe_now.last=f;
    }
    for(unsigned i=0;i<foes.size();++i) {
        auto& f=foes[i];
        if(!f.here || f.gone || seen[i]) continue;
        // Defeated. Its last picture comes apart.
        f.gone=true;
        const auto& c=*f.last.picture;
        const float x=space::x(f.last.x+(c.left+c.right)*.5f,f.z);
        const Vec3 color=blow_age<1.5f?blow:Vec3{.4f,.7f,1.6f};
        if(now.bursts.size()<6)
            now.bursts.push_back({f.last.picture,float(f.last.x),float(f.last.y),f.z,0,
                                  {i&1?.3f:-.35f,.35f,.55f},color});
        wave(x,f.z,1.1f,{.5f,.9f,2});
        light({x,.4f,f.z-.1f},1.1f,color);
        shake=std::max(shake,.6f);
        f.age=0;
    }

    unsigned shadow=0;
    std::vector<std::pair<float,Stage::Sprite>> order;
    float big=0,headroom=0;             // giants, and heads behind the windows
    int hit_member=-1;
    std::array<Vec3,8> kept{};unsigned keeping{}; // members the camera must show: x, half width, z
    for(const auto& f:p.figures) {
        const auto& c=*f.picture;
        if(!c.area) continue;
        Stage::Sprite s;
        s.picture=f.picture;
        s.px=float(f.x);s.py=float(f.y);
        const float left=float(f.x+c.left),right=float(f.x+c.right);
        const float top=float(f.y+c.top),bottom=float(f.y+c.bottom),mid=(left+right)*.5f;
        if(f.kind==Figure::Enemy && f.place<8) {
            auto& me=foes[f.place];
            if(!seen[f.place]) continue;
            s.z=bottom>124?std::min(me.z,space::ground(bottom)):me.z;
            s.layers=9;s.thickness=4.5f;s.reflection=.42f;
            s.built=arrived;
            // The last enemy waits in the dark, painted black on black.
            const float visible=black?smooth(.05f,.4f,c.peak):1.f;
            s.alpha=visible;
            s.sheer=black;
            if(me.age<.8f || f.hit) {
                const float soft=calm?.3f:1.f;
                s.flash=me.color*.9f;
                s.flash.x+=.35f;s.flash.y+=.35f;s.flash.z+=.35f;
                s.flashing=(.42f*std::exp(-me.age*8)+(f.hit?.12f:0))*soft;
                if(!calm) s.dx=std::sin(me.age*60)*.05f*std::exp(-me.age*6);
            }
            // Something that reaches the edge of the original screen ends
            // there only because the screen did.
            const float edge=std::min(24.f,(right-left)*.15f);
            s.fade={left<=0?edge:0,top<=0?edge:0,right>=320?edge:0,0};
            const float width=(right-left)*s.z/space::focal;
            big=std::max(big,std::max((right-left)/260.f,(bottom-top)/112.f));
            if(!f.hit && top>0) headroom=std::max(headroom,46-top);
            if(shadow<now.shadows.size())
                now.shadows[shadow++]={space::x(mid,s.z),s.z,visible*smooth(.4f,1,arrived)*(bottom<106?.5f:1.f),
                                       std::clamp(.55f/width,.25f,1.6f)};
            if(me.age<.6f)
                light({space::x(mid,s.z),.5f,s.z-.7f},.8f*std::exp(-me.age*7),me.color);
            if(arrived<1)
                light({space::x(mid,s.z),.12f,s.z-.2f},.9f*visible*smooth(0,.15f,arrived)*(1-smooth(.75f,1,arrived)),{.2f,.5f,1.6f});
        } else if(f.kind==Figure::Member) {
            // A struck member blinks in the original. Stay in place here.
            if(!f.shown && !f.hit) {
                if(f.place<8) member_hit[f.place]=0;
                continue;
            }
            if(f.place<8) {
                if(f.hit>member_hit[f.place]) {
                    const float x=foe?space::x(foe->x+foe->picture->w*.5f,foe_z):0.f;
                    wave(x,foe_z-.1f,1.5f*(calm?.4f:1.f),{3.2f,.12f,.06f});
                    red=1;red_x=x;
                    shake=std::max(shake,1.5f);
                }
                member_hit[f.place]=f.hit;
                if(f.hit) hit_member=int(f.place);
            }
            const bool whole=bottom<=150;
            s.z=whole?space::ground(std::max(bottom,100.f)):party_z;
            if((f.acting || f.hit || (foe && f.shown)) && keeping<kept.size()) kept[keeping++]={space::x(mid,s.z),(right-left)*.5f*s.z/space::focal,s.z};
            s.layers=6;s.thickness=whole?4.f:3.5f;
            s.nearby=!whole;
            s.reflection=whole?.34f:0;
            s.fade={0,0,0,whole?0:4.f};
            if(whole && shadow<now.shadows.size())
                now.shadows[shadow++]={space::x(mid,s.z),s.z,.8f,1};
            // A raised hand gathers light. It fades once the technique shows.
            if(f.acting && f.state==2 && !whole && top<118) {
                hand=shown?std::max(hand-dt*5,0.f):std::min(hand+dt*2.5f,1.f);
                const float flicker=.85f+.15f*std::sin(now.time*41)*std::sin(now.time*23);
                const Vec3 at{space::x(f.x+c.crown+.5f,party_z),space::y(top+2,party_z),party_z-.06f};
                const Vec3 tone=blow_age<.4f?blow:Vec3{.35f,.8f,1.6f};
                now.glows.push_back({at,.26f*hand,tone*(.8f*hand*flicker)});
                now.glows.push_back({at,.08f*hand,Vec3{1.6f,1.7f,2}*(hand*.8f)});
                light(at,.35f*hand*flicker,tone);
            }
            if(f.hit) {
                s.flash={1.8f,.2f,.15f};
                s.flashing=(calm?.12f:.35f)*smooth(24,48,float(f.hit));
            }
        } else if(f.kind==Figure::Effect) {
            if(!f.shown) continue;
            const unsigned at=f.slot*64;
            const bool at_foe=f.target>=8 && f.target<16 && foes[f.target-8].here;
            const float middle_y=(top+bottom)*.5f;
            // In front of or behind the member it surrounds, as drawn.
            const float feet=std::max(bottom,top+1);
            if(at<0x800) s.z=(at_foe?foes[f.target-8].z:foe_z)-.12f;
            else if(bottom-top>60 && feet>124) s.z=std::max(space::ground(std::min(feet,150.f)),party_z+.25f);
            else s.z=1/mix(1/(foe_z-.15f),1/(party_z-.06f),smooth(80,135,middle_y));
            if(casting) {
                // It leaves the raised hand and only then moves away.
                const auto& body=*hero->picture;
                const float away=std::hypot(mid-float(hero->x+body.crown),middle_y-float(hero->y+body.top));
                s.z=1/mix(1/(party_z-.06f),1/s.z,smooth(6,14,away));
            }
            if(wide && at_foe) {
                const auto& on=foes[f.target-8].last;
                if(std::abs(mid-middle(on))<on.picture->w*.5f && (f.target!=hero->target || std::abs(mid-middle(*hero))>30))
                    s.z=foes[f.target-8].z-.12f;
            }
            if(at>=0x800 && s.z<2.2f) effect_near=true;
            s.glowing=true;
            s.layers=0;
            s.reflection=s.z>2?.3f:0;
            const Vec3 tone=bright(c,1.8f);
            // The same pixels are smaller close to the camera.
            const float small=std::clamp(s.z/foe_z,.4f,1.f);
            const float reach=std::min(.9f,.2f+std::sqrt(float(c.area))/90)*mix(.4f,1,(small-.4f)/.6f);
            const Vec3 centre{space::x(mid,s.z),std::max(space::y(middle_y,s.z),.1f),s.z-.1f};
            light(centre,reach*(calm?.5f:1.f),tone);
            now.glows.push_back({centre,(.35f+reach*.35f)*small,tone*(.10f*reach)});
            // A new shape throws a few sparks of its own color.
            if(c.area>120 && effect_seen[f.slot]!=c.shape && now.sparks.size()<6 &&
               (now.sparks.empty() || now.sparks.back().age>.09f))
                sparks({centre,0,.9f,(.35f+reach*.3f)*small,.45f*small,.3f*small,.013f*small,tone*.7f,tone,110});
            effect_seen[f.slot]=c.shape;
        }
        order.emplace_back(s.z,std::move(s));
    }
    if(!hero) hand=std::max(0.f,hand-dt*4);
    if(red>.02f) light({red_x,.35f,2.4f},red*(calm?.35f:1.f),{2.2f,.12f,.07f});
    now.red=calm?0:red;
    // Same depth keeps the order in which the game stacks its figures.
    std::ranges::stable_sort(order,std::greater<>{},[](const auto& q){return q.first;});
    for(auto& q:order) now.sprites.push_back(std::move(q.second));

    // The camera. Aim first, then follow with a damped spring.
    Stage::Camera goal{0,.95f,.12f,0,0};
    const bool action_now=hero || foe || struck || hit_member>=0;
    auto shot=[&](float x,float z,float height,float width,float distance,float low,float middle) {
        // Close, but never so close that the target leaves the free area
        // between the upper and the lower windows.
        const float limit=z*(1-std::max(height/108.f,width/230.f));
        Stage::Camera a;
        a.z=std::clamp(std::min(distance,limit),.05f,1.35f);
        const float close=std::min(a.z/1.05f,1.f);
        a.x=std::clamp(x+side*.8f*(.35f+.65f*close),-1.7f,1.7f);
        a.look=x*.86f+side*-.08f;
        a.y=mix(.92f,low,close);
        a.shift=std::clamp(96-space::horizon-space::focal*(a.y-middle)/(z-a.z),0.f,58.f)*(.25f+.75f*close);
        return a;
    };
    auto frame=[&](const Foe& f,float distance,float low) {
        const auto& c=*f.last.picture;
        const float z=f.z;
        return shot(space::x(f.last.x+(c.left+c.right)*.5f,z),z,float(c.bottom-c.top),float(c.right-c.left),
                    distance,low,space::y(f.last.y+(c.top+c.bottom)*.5f,z));
    };
    if(action_now) {
        const unsigned id=hero?1+hero->place:foe?100+foe->place:actor;
        if(!acting || id!=actor) {action=0;side=-side;actor=id;}
        acting=true;
        hold=.45f;
        action+=dt;
        if(wide) {
            // Keep the caster and every target in the picture.
            goal={side*.25f,.88f,.2f,0,4};
        } else if(struck>1) {
            goal={side*.35f,.8f,.35f,struck_x/struck*.5f,12};
        } else if(struck || (hero && hero->target>=8)) {
            unsigned place=8;
            if(hero && hero->target>=8) place=hero->target-8;
            if(struck) for(unsigned i=0;i<8;++i) if(foes[i].here && !foes[i].gone && foes[i].hit) place=i;
            if(place<8 && foes[place].here) {
                goal=frame(foes[place],casting?.6f:.75f+.6f*smooth(.2f,.7f,action),casting?.76f:.56f);
            }
        } else if(foe) {
            if(hit_member>=0 && !effect_near && foe->place<8) goal=frame(foes[foe->place],.85f,.42f);
            else goal={space::x(foe->x+foe->picture->w*.5f,foe_z)*.25f,.92f,.2f,
                       space::x(foe->x+foe->picture->w*.5f,foe_z)*.5f,3};
        } else if(hero) goal={side*.12f,.9f,.16f,0,3};
        // Pull back toward the original camera until those members fit.
        const Stage::Camera wish=goal;
        auto fits=[&](const Vec3& m) {
            const float angle=std::atan2(goal.look-goal.x,foe_z-goal.z)*.86f;
            const float dx=m.x-goal.x,dz=m.z-goal.z;
            const float depth=dz*std::cos(angle)+dx*std::sin(angle);
            const float across=std::abs(dx*std::cos(angle)-dz*std::sin(angle))+m.y;
            return depth>.2f && across*space::focal/depth<150;
        };
        for(int step=1;step<=10 && !std::all_of(kept.begin(),kept.begin()+keeping,fits);++step) {
            const float t=step*.1f;
            goal={mix(wish.x,0,t),mix(wish.y,.95f,t),mix(wish.z,.12f,t),mix(wish.look,0,t),mix(wish.shift,0,t)};
        }
        aim=goal;
    } else if(acting) {
        hold-=dt;
        goal=aim;
        if(hold<=0) {acting=false;goal={0,.95f,.12f,0,0};}
    }
    goal.shift=std::max(goal.shift,std::min(headroom,28.f));
    // Giants fill the original screen. Move little and keep them whole.
    if(big>1) {
        goal.x*=.4f;goal.look*=.4f;
        goal.z=std::min(goal.z,.12f);
        goal.y=std::max(goal.y,.86f);
        goal.shift=std::min(goal.shift,6.f);
    }
    if(arrived<1) {
        const float t=smooth(0,1,arrived),far_away=big>1?.35f:1.f;
        goal={mix(-1.3f,0,t)*far_away,mix(mix(.95f,.34f,far_away),.95f,t),mix(1.25f*far_away,.12f,t),0,mix(34*far_away,0,t)};
    }
    // At double and quadruple speed turns pass too quickly to follow.
    if(rate<1) {
        const float part=arrived<1?1.f:rate>.4f?.5f:.22f;
        goal.x*=part;goal.look*=part;goal.shift*=part;
        goal.y=mix(.95f,goal.y,part);goal.z=mix(.12f,goal.z,part);
    }
    if(opening) {now.camera=goal;speed={0,0,0,0,0};}
    else {
        const float pull=action_now?8.5f:arrived<1?14.f:5.f;
        for(auto part:{&Stage::Camera::x,&Stage::Camera::y,&Stage::Camera::z,&Stage::Camera::look,&Stage::Camera::shift}) {
            // Exact solution of a critically damped spring, steady at any step.
            const float away=now.camera.*part-goal.*part;
            const float v=speed.*part+pull*away,e=std::exp(-pull*seconds);
            now.camera.*part=goal.*part+(away+v*seconds)*e;
            speed.*part=(speed.*part-v*pull*seconds)*e;
        }
    }
    const float jolt=calm?0:shake;
    now.jolt={std::sin(now.time*71)*.028f*jolt,std::sin(now.time*93)*.024f*jolt,0};
    return now;
}

Stage rehearsal() {
    auto dot=std::make_shared<Cutout>();
    dot->w=dot->h=dot->right=dot->bottom=16;
    dot->area=256;
    dot->ink.assign(256,1);
    dot->color.assign(256,0xff808080u);
    dot->shape=dot->look=1;
    Stage s;
    s.lights[0]={{0,1,2},1,{1,1,1}};
    s.waves[0]={0,3,.2f,1,{1,1,1}};
    s.shadows[0]={0,3,1,1};
    for(int i=0;i<4;++i) {
        Stage::Sprite q;
        q.picture=dot;
        q.px=140;q.py=80;
        q.z=i==3?1.5f:3;
        q.layers=6;q.thickness=.1f;q.reflection=.5f;
        q.built=i==1?.5f:1.f;
        q.glowing=i==2;
        q.nearby=i==3;
        s.sprites.push_back(q);
    }
    s.bursts.push_back({dot,140,80,3,.2f,{1,0,0},{1,1,1}});
    s.sparks.push_back({{0,1,3},.1f,1,1,1,1,.05f,{1,1,1},{1,1,1},16});
    s.glows.push_back({{0,1,3},.5f,{1,1,1}});
    s.scenery=std::make_shared<std::array<std::uint32_t,320*224>>();
    return s;
}
} // namespace psii::app
