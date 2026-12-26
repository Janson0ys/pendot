#include "../shapes.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>
#include <random>
#include <source_location>

using Shapes::Kind;
using Shapes::Result;
using P=QPointF;
using Path=QPolygonF;
constexpr double rad=std::numbers::pi/180;
constexpr const char *names[]={"None","Line","Arrow","Arc","CurvedArrow","Circle","Ellipse",
                               "Rectangle","Diamond","Triangle","Polygon","Curve"};
int failures=0,results=0;
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#test);++failures;} } while(false)

double len(P v){return std::hypot(v.x(),v.y());}
double cross(P a,P b){return a.x()*b.y()-a.y()*b.x();}
P polar(double degrees){return {std::cos(degrees*rad),std::sin(degrees*rad)};}
P turn(P p,double degrees){
    const P u=polar(degrees);
    return {p.x()*u.x()-p.y()*u.y(),p.x()*u.y()+p.y()*u.x()};
}
double angle(P a,P b){return std::atan2(cross(a,b),P::dotProduct(a,b))/rad;}
bool near(const Path &p,P q,double tolerance=1e-7){
    return std::any_of(p.begin(),p.end(),[&](P a){return len(a-q)<tolerance;});
}
Path closed(Path p){p<<p.first();return p;}
Path corners(const Path &p){
    Path c;
    for(int i=0,n=int(p.size())-1;i<n;++i){
        const P a=p[i]-p[(i+n-1)%n],b=p[i+1]-p[i];
        if(std::abs(angle(a,b))>1e-5)c<<p[i];
    }
    return c;
}
void sampled(const Result &r){
    ++results;
    CHECK(bool(r)==(r.kind!=Kind::None));
    const Path &p=r.outline;
    if(!r){CHECK(p.isEmpty()&&r.head.isEmpty()&&!r.closed);return;}
    CHECK(p.size()>=2);
    if(p.size()<2)return;
    const bool arrow=r.kind==Kind::Arrow||r.kind==Kind::CurvedArrow;
    const bool curved=r.kind==Kind::Arc||r.kind==Kind::CurvedArrow||r.kind==Kind::Circle||r.kind==Kind::Ellipse;
    CHECK(r.closed==(p.first().x()==p.last().x()&&p.first().y()==p.last().y()));
    if(r.kind!=Kind::Curve)CHECK(r.closed==(r.kind>=Kind::Circle&&r.kind<=Kind::Polygon));
    if(arrow){
        CHECK(r.head.size()==3);
        if(r.head.size()==3){
            CHECK(r.head[1]==p.last());
            for(int i:{0,2})CHECK(std::isfinite(len(r.head[i]-p.last()))&&len(r.head[i]-p.last())>.05);
        }
    }else CHECK(r.head.isEmpty());
    for(int i=1;i<p.size();++i){
        const P v=p[i]-p[i-1];
        const double d=len(v);
        CHECK(d>.05&&d<=(curved?2.5:12)+1e-8);
        if(r.kind==Kind::Curve&&d>2.5+1e-8){
            // Long steps belong to straight runs. A corner can end such a run.
            const double a=i>1?std::abs(angle(p[i-1]-p[i-2],v)):180;
            const double b=i+1<p.size()?std::abs(angle(v,p[i+1]-p[i])):180;
            CHECK(std::min(a,b)<1e-5||std::min(a,b)>30);
        }
    }
}
void expect(const Result &r,Kind kind,std::source_location where=std::source_location::current()){
    sampled(r);
    if(r.kind!=kind){
        std::fprintf(stderr,"line %u: expected %s, got %s\n",where.line(),names[int(kind)],names[int(r.kind)]);
        ++failures;
    }
}
Path readInk(const Path &ink,Kind kind,std::source_location where=std::source_location::current()){
    const auto r=Shapes::recognise(ink);
    expect(r,kind,where);
    if((kind==Kind::Curve||kind==Kind::Arc)&&!r.outline.isEmpty()){
        CHECK(len(r.outline.first()-ink.first())<=1);
        CHECK(len(r.outline.last()-ink.last())<=1);
    }
    return r.outline;
}

// inksnap's trace uses a Park-Miller generator, two draws per sample, and an exact last point.
Path trace(const Path &way,double step=4,double wobble=2,long long state=7){
    auto nudge=[&]{state=state*16807%2147483647;return (state/2147483647.*2-1)*wobble;};
    Path out;
    for(int i=1;i<way.size();++i){
        const P a=way[i-1],v=way[i]-a;
        const int n=std::max(1,int(std::round(len(v)/step)));
        for(int j=0;j<n;++j)out<<a+v*(double(j)/n)+P{nudge(),nudge()};
    }
    out<<way.last();return out;
}
Path rectangle(P a,double w,double h,double degrees=0){
    const P x=turn({w,0},degrees),y=turn({0,h},degrees);
    return {a,a+x,a+x+y,a+y,a};
}
Path oval(P c,double rx,double ry,double degrees=0){
    Path out;
    for(int i=0;i<=360;i+=5){
        const P u=polar(i);
        out<<c+turn({rx*u.x(),ry*u.y()},degrees);
    }
    return out;
}
Path arc(P c,double radius,int from,int to){
    Path out;
    const int step=from<to?4:-4;
    for(int i=from;step>0?i<=to:i>=to;i+=step)out<<c+polar(i)*radius;
    return out;
}
Path regular(int n,double start=-90){
    Path out;
    for(int i=0;i<n;++i)out<<P(200,200)+polar(start+i*360./n)*120;
    return closed(out);
}

// Recover dimensions in the expected frame, since only the finished ink is public.
void box(const Path &ink,Kind kind,P origin,double w,double h,double degrees=0){
    const Path p=readInk(ink,kind);
    if(p.size()<4)return;
    Path local;
    for(P q:p)local<<turn(q-origin,-degrees);
    const auto b=local.boundingRect();
    CHECK(std::abs(b.left())<8&&std::abs(b.top())<8);
    CHECK(std::abs(b.width()-w)<16&&std::abs(b.height()-h)<16);
    CHECK(len(b.center()-P(w/2,h/2))<8);
    if(kind==Kind::Rectangle){
        const auto c=corners(local);
        CHECK(c.size()==4);
        if(c.size()==4)CHECK(std::abs(std::remainder(angle({1,0},c[1]-c[0]),90))<4);
    }else if(kind==Kind::Diamond){
        for(P q:Path{{w/2,0},{w,h/2},{w/2,h},{0,h/2}})CHECK(near(local,q,8));
    }else{
        const P c=b.center();
        const P tip=*std::max_element(local.begin(),local.end(),[&](P a,P z){return len(a-c)<len(z-c);});
        CHECK(std::abs(std::remainder(angle({1,0},tip-c),180))<4);
    }
}
void reference(){
    const auto flat=trace(rectangle({100,100},240,140));
    box(flat,Kind::Rectangle,{100,100},240,140);
    box(trace(oval({300,200},120,70)),Kind::Ellipse,{180,130},240,140);
    box(trace({{200,50},{300,130},{200,210},{100,130},{200,50}}),Kind::Diamond,{100,50},200,160);
    readInk(regular(4),Kind::Diamond);
    auto gap=rectangle({},200,120);
    gap.last()={0,20};
    readInk(trace(gap),Kind::Rectangle);
    auto over=rectangle({},200,120);over<<P(40,0);
    box(trace(over),Kind::Rectangle,{},200,120);
    const auto square=corners(readInk(trace(rectangle({100,100},240,140,5)),Kind::Rectangle));
    CHECK(square.size()==4&&std::abs(std::remainder(angle({1,0},square[1]-square[0]),90))<1e-6);
    box(trace(rectangle({100,100},240,140,30)),Kind::Rectangle,{100,100},240,140,30);
    const Path line=readInk(trace({{10,20},{310,60}}),Kind::Line);
    CHECK(!line.isEmpty()&&len(line.first()-P(10,20))<6&&len(line.last()-P(310,60))<6);
    const Path arrow=readInk(trace({{0,100},{300,100},{270,80},{300,100},{270,120}}),Kind::Arrow);
    CHECK(!arrow.isEmpty()&&len(arrow.first()-P(0,100))<6&&len(arrow.last()-P(300,100))<8);
    readInk(trace({{0,0},{200,200},{200,165}}),Kind::Arrow);
    Path wave,zigzag,star;
    for(int i=0;i<40;++i)wave<<P(i*10,std::sin(i/3.)*40);
    for(int i=0;i<12;++i)zigzag<<P(i*20,i%2*40);
    for(int i=0;i<=10;++i)star<<P(200,200)+polar(-90+i*36)*(i%2?56:140);
    for(const Path &p:{wave,zigzag,star})readInk(trace(p),Kind::Curve);
    readInk({{10,10},{11,11},{12,10}},Kind::None);
    readInk(trace({{0,0},{6,6}}),Kind::None);
    readInk(trace(rectangle({100,100},200,200)),Kind::Rectangle);
    readInk(trace(oval({200,200},120,120)),Kind::Circle);
    readInk(trace(oval({200,200},180,60)),Kind::Ellipse);
    for(int start:{0,20,45,70}){
        const auto circle=readInk(trace(oval({300,200},100,96,start),4,2,start+1),Kind::Circle);
        const auto b=circle.boundingRect();
        CHECK(len(b.center()-P(300,200))<4&&std::abs(b.width()-b.height())<.05);
        for(P q:circle)CHECK(std::abs(len(q-b.center())-b.width()/2)<.05);
    }
    box(trace(oval({300,200},140,70,30)),Kind::Ellipse,P(300,200)-turn({140,70},30),280,140,30);
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    Path dirty=flat;dirty.insert(20,{nan,nan});dirty.insert(40,{inf,3});
    CHECK(readInk(dirty,Kind::Rectangle)==readInk(flat,Kind::Rectangle));
    readInk({{nan,nan},{nan,nan},{inf,0}},Kind::None);
    for(const Path &p:{Path{},Path{{3,2}},Path{{3,2},{39,2}},Path(50,P(7,7)),Path{{0,1},{nan,0},{80,1}}})
        readInk(p,Kind::None);
    expect(Shapes::recognise(flat,400),Kind::None);
    expect(Shapes::recognise(flat,nan),Kind::None);
    expect(Shapes::draw(Kind::Line,{0,0},{inf,42}),Kind::None);
    expect(Shapes::draw(Kind::Ellipse,{nan,0},{100,50}),Kind::None);
    expect(Shapes::recognise({{0,0},{5,0},{10,0}},10),Kind::Line);
    Path many;many.reserve(300000);
    for(int i=0;i<300000;++i)many<<P(i/1000.,i/2000.);
    readInk(many,Kind::Line);
}

Path polygon(const Path &verts,Kind kind=Kind::Polygon){
    const auto v=corners(readInk(trace(closed(verts)),kind));
    CHECK(v.size()==verts.size());
    return v;
}
void polygons(){
    for(int n:{3,5,6}){
        const auto v=corners(readInk(trace(regular(n,n==6?0:-90)),n==3?Kind::Triangle:Kind::Polygon));
        CHECK(v.size()==n);
        if(v.size()!=n)continue;
        P centre;
        double level=1e6;
        for(int i=0;i<n;++i){
            const P side=v[(i+1)%n]-v[i];
            CHECK(std::abs(len(side)-len(v[1]-v[0]))<.5);
            level=std::min(level,std::abs(side.y()));
            centre+=v[i];
        }
        if(n==3)CHECK(level<.5&&std::abs(centre.x()/n-200)<5);
    }
    const auto right=polygon({{104,100},{260,300},{100,302}},Kind::Triangle);
    bool square=false;
    for(int i=0;i<right.size();++i){
        const P a=right[(i+1)%right.size()]-right[i],b=right[(i+2)%right.size()]-right[i];
        if(std::abs(std::abs(angle(a,b))-90)<.5)square=true;
    }
    CHECK(square);
    const auto iso=polygon({{200,60},{300,262},{96,258}},Kind::Triangle);
    CHECK(iso.size()==3&&iso[0].y()<iso[1].y()&&std::abs(len(iso[1]-iso[0])-len(iso[2]-iso[0]))<.5);
    const Path uneven{{100,100},{380,170},{170,300}};
    const auto kept=polygon(uneven,Kind::Triangle);
    for(P q:uneven)CHECK(near(kept,q,10));
    const auto par=polygon({{140,100},{380,104},{330,240},{88,238}});
    if(par.size()==4){
        CHECK(std::abs(angle(par[1]-par[0],par[2]-par[3]))<.01);
        CHECK(std::abs(angle(par[2]-par[1],par[3]-par[0]))<.01);
        CHECK(std::abs(par[0].y()-par[1].y())<.5);
    }
    const auto trap=polygon({{160,100},{320,102},{404,260},{80,258}});
    if(trap.size()==4){
        CHECK(std::abs(angle(trap[1]-trap[0],trap[2]-trap[3]))<.01);
        CHECK(std::abs(len(trap[2]-trap[1])-len(trap[3]-trap[0]))<.5);
    }
    polygon({{150,80},{350,120},{300,300},{80,200}});
    polygon({{100,0},{200,180},{0,180}},Kind::Triangle);
}

void arcs(){
    for(bool shallow:{false,true}){
        const auto p=readInk(trace(shallow?arc({200,400},300,-60,-120):arc({200,200},100,0,180)),Kind::Arc);
        if(p.size()<3)continue;
        const P o=p.first(),a=p[p.size()/2]-o,b=p.last()-o;
        const P c=o+turn(a*P::dotProduct(b,b)-b*P::dotProduct(a,a),90)/(2*cross(a,b));
        const double sweep=angle(o-c,o+a-c)+angle(o+a-c,p.last()-c);
        if(shallow)CHECK(sweep <-50&&sweep >-70);
        else{
            CHECK(len(c-P(200,200))<6&&std::abs(len(o-c)-100)<6);
            CHECK(std::abs(sweep-180)<6&&std::abs((o+a).y()-300)<6);
        }
        for(P q:p)CHECK(std::abs(len(q-c)-len(o-c))<1e-5);
    }
    auto shaft=arc({200,300},160,200,340);
    const P tip=shaft.last(),back=polar(340-90)*26;
    shaft<<tip+turn(back,30)<<tip<<tip+turn(back,-30);
    const auto arrow=readInk(trace(shaft,3,1),Kind::CurvedArrow);
    CHECK(!arrow.isEmpty()&&len(arrow.last()-tip)<8);
    auto s=arc({150,150},60,90,270),bottom=arc({150,270},60,-90,90);
    std::reverse(bottom.begin(),bottom.end());
    s+=bottom;
    readInk(trace(s),Kind::Curve);
}

void arrowHead(const Result &r,P from,P to){
    if(r.head.size()!=3)return;
    const P a=r.head.first()-to,b=r.head.last()-to;
    const double arm=std::clamp(.18*len(to-from),10.,28.);
    CHECK(std::abs(len(a)-arm)<1e-7&&std::abs(len(b)-arm)<1e-7);
    CHECK(std::abs(std::abs(angle(from-to,a))-26)<1e-7&&std::abs(angle(from-to,a)+angle(from-to,b))<1e-7);
}
void drag(Kind k,P from,P to){
    const auto r=Shapes::draw(k,from,to);
    expect(r,k);
    if(!r)return;
    const Path &p=r.outline;
    if(k==Kind::Line||k==Kind::Arrow){
        CHECK(p.first()==from&&p.last()==to);
        for(P q:p)CHECK(std::abs(cross(q-from,to-from))<1e-7);
        if(k==Kind::Arrow)arrowHead(r,from,to);
        return;
    }
    if(k==Kind::Circle){
        const double side=std::max(std::abs(to.x()-from.x()),std::abs(to.y()-from.y()));
        to=from+P(to.x()<from.x()?-side:side,to.y()<from.y()?-side:side);
    }
    const P c=(from+to)/2,x(to.x(),from.y()),y(from.x(),to.y());
    if(k==Kind::Circle||k==Kind::Ellipse){
        for(P q:p)CHECK(std::abs(std::hypot((q.x()-c.x())/(to.x()-c.x()),(q.y()-c.y())/(to.y()-c.y()))-1)<1e-7);
        const auto b=p.boundingRect();
        CHECK(len(b.center()-c)<.05&&std::abs(b.width()-std::abs(to.x()-from.x()))<.1);
        CHECK(std::abs(b.height()-std::abs(to.y()-from.y()))<.1);
        return;
    }
    Path wanted;
    if(k==Kind::Rectangle)wanted={from,x,to,y};
    if(k==Kind::Triangle)wanted={(from+x)/2,to,y};
    if(k==Kind::Diamond)wanted={(from+x)/2,(x+to)/2,(to+y)/2,(y+from)/2};
    const auto vertices=corners(p);
    CHECK(vertices.size()==wanted.size());
    for(P q:wanted)CHECK(near(vertices,q));
}
void drawing(){
    const P from(28.5,-38.25);
    for(Kind k:{Kind::Line,Kind::Arrow,Kind::Rectangle,Kind::Diamond,Kind::Triangle,Kind::Circle,Kind::Ellipse}){
        for(int x:{-1,1})for(int y:{-1,1})for(P d:Path{{100,60},{45,250}})
            drag(k,from,from+P(x*d.x(),y*d.y()));
        for(P d:Path{{0,0},{3,4},{5.99,0}})expect(Shapes::draw(k,from,from+d),Kind::None);
        for(P d:Path{{0,200},{-200,0},{1.99,-200},{200,-.01}}){
            if(k==Kind::Rectangle||k==Kind::Ellipse||k==Kind::Triangle)
                expect(Shapes::draw(k,from,from+d),Kind::None);
            else if(k==Kind::Diamond)sampled(Shapes::draw(k,from,from+d));
            else drag(k,from,from+d);
        }
    }
    for(Kind k:{Kind::None,Kind::Arc,Kind::CurvedArrow,Kind::Curve,Kind::Polygon})
        expect(Shapes::draw(k,from,{120,150}),Kind::None);
    for(Kind k:{Kind::Rectangle,Kind::Ellipse,Kind::Triangle})drag(k,from,from+P(2,-600));
    for(double length:{6.,30.,80.,400.})drag(Kind::Arrow,from,from+P(length,0));
}

// PenController decimates against the last point kept, in document coordinates.
double paintedError(const Path &path,Path ideal,double zoom){
    Path stored;
    const double threshold=1.5/zoom;
    const auto samples=Shapes::stroke(path);
    for(P p:samples){
        p/=zoom;
        if(!stored.isEmpty()){
            const P d=p-stored.last();
            if(P::dotProduct(d,d)<threshold*threshold)continue;
            CHECK(len(d)*zoom<=12+1e-8);
        }
        stored<<p;
    }
    if(stored.size()<2||ideal.size()<2)return std::numeric_limits<double>::infinity();
    CHECK(len(stored.first()-path.first()/zoom)<1e-7&&len(stored.last()-path.last()/zoom)<1e-7);
    for(P &v:ideal){v/=zoom;CHECK(near(stored,v));}

    // VectorLayer repeats the endpoints and draws four chords per stored segment.
    double worst=0;
    const int last=int(stored.size())-1;
    for(int i=0;i<last;++i){
        const P a=stored[std::max(0,i-1)],b=stored[i],c=stored[i+1],d=stored[std::min(last,i+2)];
        for(int j=i?1:0;j<=4;++j){
            const double t=j/4.;
            const P p=(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t*t*t)*.5;
            double closest=std::numeric_limits<double>::infinity();
            for(int k=1;k<ideal.size();++k){
                const P v=ideal[k]-ideal[k-1],w=p-ideal[k-1];
                const double u=std::clamp(P::dotProduct(v,w)/P::dotProduct(v,v),0.,1.);
                closest=std::min(closest,len(w-v*u));
            }
            worst=std::max(worst,closest);
        }
    }
    return worst;
}
void sharpness(){
    // The fit-page case has a 1151 px viewport, 5% margins and a 1123 unit page.
    for(double zoom:{.5,1151*.9/1123,1.,2.8}){
        std::printf("Sharp %gx (document units):",zoom);
        auto screen=[zoom](Path p){for(P &q:p)q*=zoom;return p;};
        auto check=[&](const char *name,Kind kind,const Result &r,const Path &ideal){
            expect(r,kind);
            if(!r)return;
            double worst=paintedError(r.outline,ideal,zoom);
            if(!r.head.isEmpty())worst=std::max(worst,paintedError(r.head,r.head,zoom));
            std::printf(" %s=%.6f",name,worst);
            CHECK(worst<=.3);
        };
        const P from=P(200,300)*zoom,to=P(400,400)*zoom;
        check("Rectangle",Kind::Rectangle,Shapes::draw(Kind::Rectangle,from,P(420,400)*zoom),
              screen(rectangle({200,300},220,100)));
        check("Triangle",Kind::Triangle,Shapes::draw(Kind::Triangle,from,to),
              screen({{300,300},{400,400},{200,400},{300,300}}));
        check("Diamond",Kind::Diamond,Shapes::draw(Kind::Diamond,from,to),
              screen({{300,300},{400,350},{300,400},{200,350},{300,300}}));
        const P tip=P(400,300)*zoom;
        check("Arrow",Kind::Arrow,Shapes::draw(Kind::Arrow,from,tip),{from,tip});
        const Path elbow=screen({{0,0},{0,200},{200,200}});
        const Path zigzag=screen({{0,0},{180,0},{0,200},{180,200}});
        check("L",Kind::Curve,Shapes::recognise(trace(elbow,3,0)),elbow);
        check("Z",Kind::Curve,Shapes::recognise(trace(zigzag,3,0)),zigzag);

        // Compare with the fitted sides, independently checking the fitted vertices first.
        const Path hex=screen(regular(6,0));
        const auto polygon=Shapes::recognise(trace(hex,3,0));
        const auto vertices=corners(polygon.outline);
        CHECK(vertices.size()==6);
        for(P p:hex)CHECK(near(vertices,p,3*zoom));
        if(vertices.size()==6)check("Hexagon",Kind::Polygon,polygon,closed(vertices));
        auto held=Shapes::recognise(screen(trace(rectangle({200,300},220,120))));
        auto &path=held.outline;
        const auto box=path.boundingRect();
        CHECK(len(box.topLeft()-from)<5*zoom&&len(box.bottomRight()-P(420,420)*zoom)<5*zoom);
        if(path.size()>8){
            // An on-paper start chosen by Dashes::prepare can be inside an edge.
            path.removeLast();
            std::rotate(path.begin(),path.begin()+path.size()/8,path.end());
            path<<path.first();
        }
        check("HoldRect",Kind::Rectangle,held,rectangle(box.topLeft(),box.width(),box.height()));
        std::puts("");
    }
    // A dash cut across a corner keeps the same endpoints and travelled length.
    for(double before:{1.6,3.2,4.,6.25,11.75}){
        const Path dash{{-before,0},{0,0},{0,12-before}};
        const auto points=Shapes::stroke(dash);
        CHECK(points.first()==dash.first()&&points.last()==dash.last()&&near(points,{}));
        double length=0;
        for(int i=1;i<points.size();++i)length+=len(points[i]-points[i-1]);
        CHECK(std::abs(length-12)<1e-8);
    }
}

Path sine(int count,double wobble,double amplitude=48,double cycles=3){
    Path p;
    for(int i=0;i<count;++i){
        const double t=double(i)/(count-1);
        p<<P(600*t,amplitude*std::sin(360*cycles*t*rad)+wobble*std::sin(360*61*t*rad));
    }
    return p;
}

void pulling(){
    double worst=0;
    auto check=[&](const Result &original,Kind kind,Path edges={}){
        expect(original,kind);
        if(original.kind!=kind||original.outline.size()<2)return;
        const auto &p=original.outline;
        const auto box=p.boundingRect();
        const P g=p.last(),a=original.closed?2*box.center()-g:p.first();
        const P stop=original.closed?g:g+P(-9,6);  // the pen can rest on a barb, away from the tip
        Shapes::Pull pull(original,stop);
        if(kind>=Kind::Rectangle&&kind<=Kind::Polygon)edges=closed(corners(p));
        auto test=[&](double scale,double degrees=0){
            auto map=[&](P pt){return a+turn(pt-a,degrees)*scale;};
            const auto r=pull.at(scale==1?stop:stop+(map(g)-g));
            expect(r,kind);
            if(r.kind!=kind||r.outline.size()<2)return;
            const auto &q=r.outline;
            CHECK(r.closed==original.closed);
            if(!r.closed)CHECK(len(q.first()-a)<1e-7);
            if(scale==1){
                CHECK(q==p&&r.head==original.head);
                return;
            }
            if(scale<0){
                const auto b=q.boundingRect();
                const double d=len(b.bottomRight()-b.topLeft());
                CHECK(d>=24-1e-6&&d<24.35);
                CHECK(P::dotProduct(q.last()-a,g-a)>0);
                if(r.closed)CHECK(len(2*b.center()-q.last()-a)<.3);
                return;
            }
            CHECK(len(q.last()-map(g))<1e-7);
            if(r.closed)CHECK(len(2*q.boundingRect().center()-q.last()-a)<.3);
            // Compare the whole transformed path, independent of the new sample count.
            for(P v:p){
                const P target=map(v);
                double gap=1e9;
                for(int i=1;i<q.size();++i)gap=std::min(gap,Shapes::Detail::segmentDistance(target,q[i-1],q[i]));
                CHECK(gap<.3);
            }
            if(kind==Kind::Circle)for(P v:q)
                CHECK(std::abs(len(v-map(box.center()))-scale*box.width()/2)<1e-6);
            if(kind==Kind::Curve&&edges.isEmpty())
                for(int i=1;i<q.size();++i)CHECK(len(q[i]-q[i-1])<=2.5+1e-8);
            if(kind==Kind::Arrow)arrowHead(r,a,map(g));
            if(kind==Kind::CurvedArrow&&r.head.size()==3)
                for(int i:{0,2})CHECK(len(r.head[i]-map(original.head[i]))<1e-7);
            if(!edges.isEmpty()){
                Path ideal;
                for(P v:edges)ideal<<map(v);
                worst=std::max(worst,paintedError(q,ideal,1));
            }
            if(!r.head.isEmpty())worst=std::max(worst,paintedError(r.head,r.head,1));
        };
        test(2.5);test(.3);test(-1);
        if(!original.closed)test(1.2,31);
        test(1);  // returning to the stop after multiple moves must also be exact
    };
    const P start(20,30),tip(220,90);
    for(Kind k:{Kind::Line,Kind::Arrow}){
        const auto r=Shapes::draw(k,start,tip);
        check(r,k);
        // Move the tail and leave the original arrow tip fixed. Check both sides of 3 degrees.
        Shapes::Pull pull(r,start);
        for(P delta:Path{{-200,-10},{-200,-11},{-10,-200},{-11,-200}}){
            const auto moved=pull.at(tip+delta);
            expect(moved,k);
            if(!moved)continue;
            const P end=tip+P(delta.x()==-10?0:delta.x(),delta.y()==-10?0:delta.y());
            CHECK(len(moved.outline.first()-end)<1e-7&&moved.outline.last()==tip);
            if(k==Kind::Arrow)arrowHead(moved,end,tip);
        }
    }
    for(Kind k:{Kind::Circle,Kind::Rectangle,Kind::Diamond,Kind::Triangle})
        check(Shapes::draw(k,start,{240,150}),k);
    check(Shapes::recognise(trace(oval({300,200},140,70,30))),Kind::Ellipse);
    check(Shapes::recognise(trace(regular(6,0))),Kind::Polygon);
    check(Shapes::recognise(trace(arc({200,200},100,0,180))),Kind::Arc);
    auto shaft=arc({200,300},160,200,340);
    const P t=shaft.last(),back=polar(340-90)*26;
    shaft<<t+turn(back,30)<<t<<t+turn(back,-30);
    check(Shapes::recognise(trace(shaft,3,1)),Kind::CurvedArrow);
    check(Shapes::recognise(sine(601,0)),Kind::Curve);
    const Path elbow{{0,0},{0,200},{200,200}};
    const auto bent=Shapes::recognise(trace(elbow,3,0));
    check(bent,Kind::Curve,elbow);
    // At 45 degrees this L fits a larger box. A valid 25.3 px diagonal must
    // not be inflated to the minimum scale of the unrotated shape.
    Shapes::Pull tilt(bent,elbow.last());
    for(double scale:{.08,.01}){
        const P target=turn(elbow.last(),45)*scale;
        const auto r=tilt.at(target);
        expect(r,Kind::Curve);
        if(!r)continue;
        const auto b=r.outline.boundingRect();
        if(scale==.08)CHECK(len(r.outline.last()-target)<1e-7);
        else CHECK(std::abs(len(b.bottomRight()-b.topLeft())-24)<.01);
    }
    Path star;
    for(int i=0;i<10;++i)star<<P(200,200)+polar(-90+i*36)*(i%2?56:140);
    star<<star.first();
    check(Shapes::recognise(trace(star,3,0)),Kind::Curve,star);
    // The nearest point is inside a straight segment. Tangential motion adds no scale.
    const P stop(73,24),g(73,30),a(187,150);
    const auto box=Shapes::draw(Kind::Rectangle,start,{240,150});
    Shapes::Pull side(box,stop);
    CHECK(!side.beyondThreshold(stop+P(6,0)) && !side.beyondThreshold(stop+P(-4,4)));
    CHECK(side.beyondThreshold(stop+P(6.01,0)) && side.beyondThreshold(stop+P(-4,5)));
    const auto rect=side.at(stop+(g-a)*.5+turn(g-a,90)*.25);
    expect(rect,Kind::Rectangle);
    CHECK(len(rect.outline.boundingRect().topLeft()-(a+(start-a)*1.5))<1e-7);
    std::printf("Pull: worst painted corner error %.6f px\n",worst);
    CHECK(worst<=.3);
}

void wave(const Path &ink,double amplitude,int expected=6,double tolerance=.1){
    const auto p=readInk(ink,Kind::Curve);
    int direction=0,extrema=0;
    for(int i=1;i<p.size();++i){
        const P v=p[i]-p[i-1];
        CHECK(v.x()>0&&len(v)<=2.5+1e-8);
        if(std::abs(v.y())<1e-7)continue;
        const int sign=v.y()>0?1:-1;
        if(direction&&direction!=sign){
            CHECK(std::abs(p[i-1].y()-direction*amplitude)<=tolerance*amplitude);
            ++extrema;
        }
        direction=sign;
    }
    CHECK(extrema==expected);
}

// Zero slope at each end keeps the corner unambiguous despite the wobble.
Path shakyEdge(P a,P b,double amplitude,int cycles){
    Path p{a};
    const P perpendicular=turn(b-a,90)/len(b-a);
    for(int i=1;i<120;++i){
        const double t=i/120.,s=std::sin(360*cycles*t*rad);
        p<<a+(b-a)*t+perpendicular*(amplitude*s*s*s);
    }
    p<<b;return p;
}
void straightness(){
    const P elbow(200,0),end(200,80);
    const Path longSide=shakyEdge({},elbow,10,2),shortSide=shakyEdge(elbow,end,6,1);
    for(const Path &side:{longSide,shortSide}){
        const Path p=readInk(side,Kind::Line);
        CHECK(near(p,side.first())&&near(p,side.last()));
        for(P q:p)CHECK(std::abs(cross(q-side.first(),side.last()-side.first()))<1e-7);
    }
    const auto l=readInk(longSide+shortSide.mid(1),Kind::Curve);
    CHECK(near(l,elbow)&&corners(closed(l)).size()==3);
    Path e=shakyEdge({-70,0},{70,0},7,2);
    for(int i=2;i<=320;i+=2)e<<P(70*polar(-i).x(),90*polar(-i).y());
    const auto rounded=readInk(e,Kind::Curve);
    CHECK(near(rounded,{70,0}));
    for(P q:rounded){
        if(len(q-P(70,0))<1e-7)break;
        CHECK(std::abs(q.y())<1e-7);
    }
    for(double spread:{2.,6.})
        readInk(trace({{0,0},{300,0},{270,-spread},{300,0},{270,spread}},2,0),Kind::Arrow);
    readInk(trace({{0,0},{40,0},{35,2}},1,0),Kind::Arrow);
    // Circular caps immediately above both limits, in both directions.
    for(double width:{80.,300.})for(double sign:{-1.,1.}){
        const double h=std::max(6.,.05*width)+.01,r=width*width/(8*h)+h/2;
        Path cap;
        for(int i=0;i<=100;++i){
            const double x=width*(i/100.-.5);
            cap<<P(x,sign*(std::sqrt(r*r-x*x)-(r-h)));
        }
        readInk(cap,Kind::Arc);
        readInk({cap.first(),cap[50],cap.last()},Kind::Arc);
    }
}
void freehand(){
    Path spiral,eight,a,e,s;
    for(int i=0;i<=360;++i){
        spiral<<polar(2.5*i)*(10+i*.4);
        eight<<P(90*std::sin(2*i*rad),145*std::sin(i*rad));
        const auto u=polar(-35-i);
        a<<P(80*u.x(),95*u.y());
    }
    a<<P(a.last().x(),100);
    e<<P(-70,0);
    for(int i=0;i<=320;i+=2)e<<P(70*polar(-i).x(),90*polar(-i).y());
    for(int i=0;i<=270;i+=2)s<<P(0,-60)+polar(-i)*60;
    for(int i=-88;i<=180;i+=2)s<<P(0,60)+polar(i)*60;
    eight.last()=eight.first();
    readInk(spiral,Kind::Curve);
    CHECK(readInk(eight,Kind::Curve).isClosed());
    eight.last()={.4,-.3};
    CHECK(readInk(eight,Kind::Curve).isClosed());
    eight.resize(351);  // almost closed, but its gap is greater than 5% of its diagonal
    const auto open=readInk(eight,Kind::Curve);
    CHECK(!open.isClosed());
    readInk(trace(a,3,0),Kind::Curve);
    readInk(trace(e,3,0),Kind::Curve);
    readInk(s,Kind::Curve);
    for(const Path &way:{Path{{0,0},{180,0},{0,200},{180,200}},
                         Path{{0,220},{0,0},{100,145},{200,0},{200,220}}}){
        const auto p=readInk(trace(way,3,0),Kind::Curve);
        for(P q:way)CHECK(near(p,q));
        CHECK(corners(closed(p)).size()==way.size());
    }
    for(double wobble:{0.,1.2})wave(sine(601,wobble),48);
    readInk(sine(601,0,30),Kind::Line); // exactly 5% of the chord
    for(double amplitude:{48.,72.})for(double cycles:{1.,1.5,2.5})
        wave(sine(601,0,amplitude,cycles),amplitude,int(2*cycles),.15);
    auto noisy=sine(5000,0);
    std::mt19937 rng(42);
    for(P &q:noisy)q.ry()+=6.*rng()/(rng.max()+1.)-3;
    wave(noisy,48);
}

struct Generator {
    std::mt19937 rng;
    double pick(double lo,double hi){return lo+(hi-lo)*rng()/(rng.max()+1.);}
    // Independent, bounded disk noise, including at corners and at both endpoints.
    Path stroke(Kind k){
        const double size=pick(60,600),rotation=pick(0,360),noise=pick(.01,.03)*size;
        Path path;
        const P tip(size,0);
        if(k==Kind::Line)path={P(),tip};
        if(k==Kind::Arrow){
            const double arm=pick(.13,.22)*size,spread=pick(22,42);
            path={P(),tip,tip-polar(spread)*arm,tip,tip-polar(-spread)*arm};
        }
        if(k==Kind::Circle||k==Kind::Ellipse)path=oval({},size/2,size/2*(k==Kind::Circle?1:pick(.4,.78)));
        if(k==Kind::Rectangle)path=rectangle({},size,size*pick(.45,.95));
        if(k==Kind::Triangle)path={P(),tip,P{size*pick(.3,.7),size*pick(.55,1)},P()};
        if(path.first()==path.last()&&pick(0,1)>.5)std::reverse(path.begin(),path.end());
        Path ink;
        auto sample=[&](P p){
            const double direction=pick(0,360),radius=noise*std::sqrt(pick(0,1));
            ink<<P(125,200)+turn(p,rotation)+polar(direction)*radius;
        };
        for(int i=1;i<path.size();++i){
            const P start=path[i-1],v=path[i]-start;
            const double d=len(v);
            for(double x=0;x<d;x+=size*pick(.35,1.7)/85)sample(start+v*(x/d));
        }
        sample(path.last());
        return ink;
    }
    Path tremor(const Path &ideal,double strength){
        const double rotation=pick(0,360);
        std::array<P,6> phase;
        for(P &p:phase)p={pick(0,360),pick(0,360)};
        std::normal_distribution<double> noise(0,.25);
        Path ink;
        // Cosine easing, then 25 stationary samples with only sensor noise changing.
        for(int i=0;i<=225;++i){
            const double t=(1-std::cos(180*rad*std::min(i,200)/200))/2;
            const double u=t*(ideal.size()-1);
            const int j=std::min(int(u),int(ideal.size())-2);
            P q=turn(ideal[j]+(ideal[j+1]-ideal[j])*(u-j),rotation);
            for(int k=1;k<=6;++k){
                const double a=360*1.7*k*t;
                q+=P(std::sin((a+phase[k-1].x())*rad),std::sin((a+phase[k-1].y())*rad))*(2.2*strength/k);
            }
            ink<<q+P{noise(rng),noise(rng)};
        }
        return ink;
    }
};

double deviation(const Path &p){
    const P v=p.last()-p.first();
    double largest=0;
    for(P q:p)largest=std::max(largest,std::abs(cross(v,q-p.first())));
    return largest/len(v);
}
bool withinLimit(const Path &p){
    return deviation(p)<=std::max(6.,.05*len(p.last()-p.first()));
}
void tremblingLines(){
    constexpr int trials=60;
    Generator g{std::mt19937(0xc0ffee)};
    for(int width:{80,150,300,500})for(double strength:{.6,1.2,2.}){
        int lines=0,within=0,straightened=0;
        for(int i=0;i<trials;++i){
            const auto ink=g.tremor({P(),P(width,0)},strength);
            const auto r=Shapes::recognise(ink);
            sampled(r);
            const bool line=r.kind==Kind::Line;
            if(line){
                ++lines;
                CHECK(deviation(r.outline)<1e-7);
                CHECK(len(r.outline.first()-ink.first())<=1&&len(r.outline.last()-ink.last())<=1);
            }
            if(withinLimit(ink)){
                ++within;
                if(line)++straightened;
            }
        }
        std::printf("Line %3dpx x %.1f: %2d/%d (%6.2f%%), within limit %d/%d\n",
                    width,strength,lines,trials,100.*lines/trials,straightened,within);
        CHECK(straightened==within);
    }
}

// Accumulate turns of the same sign, including partial runs at both ends.
int changes(const Path &p){
    double bend=0;
    int previous=0,count=0;
    for(int i=1;i+1<p.size();++i){
        const double delta=angle(p[i]-p[i-1],p[i+1]-p[i]);
        if(bend*delta<0)bend=0;
        bend+=delta;
        if(std::abs(bend)<1)continue;
        const int sign=bend>0?1:-1;
        if(previous&&sign!=previous)++count;
        previous=sign;
    }
    return count;
}
void tremblingCurves(){
    Path s,parabola,bell;
    for(int i=0;i<=240;++i){
        const double t=i/240.,x=t-.5;
        s<<(t<.5?P(0,-80)+polar(-30-480*t)*80:P(0,80)+polar(-90+480*x)*80);
        parabola<<P(360*t,170*4*x*x);
        bell<<P(400*t,150*std::exp(-x*x/(2*.15*.15)));
    }
    constexpr int trials=60;
    Generator g{std::mt19937(0x51a9)};
    const Path elbow{{0,0},{0,200},{200,200}};
    auto check=[&](const char *name,const Path &ideal,int expected,bool allowArc=false){
        CHECK(changes(ideal)==expected);
        int total=0;
        std::printf("%-9s %d sign changes, x0.6/1.2/2.0:",name,expected);
        for(double strength:{.6,1.2,2.}){
            int ok=0;
            for(int i=0;i<trials;++i){
                const auto ink=g.tremor(ideal,strength);
                const auto r=Shapes::recognise(ink);
                sampled(r);
                // Zero changes alone would accept a rounded corner. At t=.5
                // the sample at the elbow must join the two straight runs.
                if(ideal==elbow&&withinLimit(ink.mid(0,101))&&withinLimit(ink.mid(100))){
                    CHECK(r.kind==Kind::Curve&&near(r.outline,ink[100]));
                    CHECK(!r.outline.isEmpty()&&corners(closed(r.outline)).size()==3);
                }
                if(r.kind!=Kind::Curve&&!(allowArc&&r.kind==Kind::Arc))continue;
                CHECK(len(r.outline.first()-ink.first())<=1&&len(r.outline.last()-ink.last())<=1);
                if(changes(r.outline)==expected)++ok;
            }
            std::printf(" %d/%d",ok,trials);
            total+=ok;
        }
        std::printf(" = %d/%d (%6.2f%%)\n",total,3*trials,100.*total/(3*trials));
        CHECK(total*100>=3*trials*95);
    };
    check("S",s,1);
    check("Parabola",parabola,0,true);
    check("Bell",bell,2);
    check("L",elbow,0);
    // The shallower parabola can fit a circle. Exercise the cubic path too.
    for(P &q:parabola)q.ry()*=1.5;
    check("Tall parabola",parabola,0);
}
void accuracy(){
    constexpr int trials=240;
    for(Kind want:{Kind::Line,Kind::Arrow,Kind::Circle,Kind::Ellipse,Kind::Rectangle,Kind::Triangle}){
        Generator g{std::mt19937(0x5eed1234u+unsigned(want))};
        std::array<int,std::size(names)> counts{};
        for(int i=0;i<trials;++i){
            const auto r=Shapes::recognise(g.stroke(want));
            sampled(r);
            ++counts[int(r.kind)];
        }
        const int ok=counts[int(want)];
        std::printf("%-10s %d/%d  %6.2f%%",names[int(want)],ok,trials,100.*ok/trials);
        for(unsigned i=0;i<counts.size();++i)
            if(i!=unsigned(want)&&counts[i])std::printf("  %s=%d",names[i],counts[i]);
        std::puts(ok*100>=trials*95?"":"  BELOW TARGET");
        CHECK(ok*100>=trials*95);
    }
}
void timing(){
    using Clock=std::chrono::steady_clock;
    const auto ink=sine(5000,1.2);
    readInk(ink,Kind::Curve);
    std::array<double,21> times{};
    for(double &ms:times){
        const auto t=Clock::now();
        const auto r=Shapes::recognise(ink);
        ms=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        expect(r,Kind::Curve);
    }
    std::sort(times.begin(),times.end());
    std::printf("5000 points, 21 runs: median %.3f ms, max %.3f ms\n",times[10],times.back());
    CHECK(times.back()<=5);
}
int main(){
    reference();polygons();arcs();drawing();sharpness();pulling();straightness();freehand();accuracy();
    tremblingLines();tremblingCurves();timing();
    std::printf("%d results checked, %d failures\n",results,failures);
    return failures!=0;
}
