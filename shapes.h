#pragma once
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

// Recognition adapted from inksnap, cubic fitting from fit-curve. See THIRD_PARTY.md.
namespace Shapes {
enum class Kind { None, Line, Arrow, Arc, CurvedArrow, Circle, Ellipse, Rectangle, Diamond, Triangle, Polygon, Curve };
struct Result {
    Kind kind = Kind::None;
    QPolygonF outline;
    QPolygonF head;   // Second stroke: barb, tip, barb.
    bool closed = false;
    // Retain the fitted geometry, before the choice of screen-pixel spacing.
    struct Span {QPointF end,control1={},control2={};bool cubic=false;};
    QList<Span> spans={};   // starting at outline.first()
    struct Conic {QPointF center,u,v;double sweep=0;};
    Conic conic={};         // ellipse axes, or the starting radius and signed arc sweep
    explicit operator bool() const { return kind != Kind::None; }
};

namespace Detail {
using Point = QPointF;
using Path = QPolygonF;
constexpr double pi=std::numbers::pi, degree=pi/180, inf=std::numeric_limits<double>::infinity();
constexpr double maxLength=1e7;  // Bound allocations for corrupt screen coordinates.
inline double dot(Point a,Point b){return QPointF::dotProduct(a,b);}
inline double cross(Point a,Point b){return a.x()*b.y()-a.y()*b.x();}
inline double squared(Point v){return dot(v,v);}
inline double len(Point v){return std::sqrt(squared(v));}
inline Point unit(Point v){double d=len(v);return d>0?v/d:Point();}
inline Point normal(Point v){return {-v.y(),v.x()};}
inline Point axis(double a){return {std::cos(a),std::sin(a)};}
inline double angle(Point v){return std::atan2(v.y(),v.x());}
inline double turn(Point a,Point b){return std::abs(std::atan2(cross(a,b),dot(a,b)));}
inline bool valid(Point p){return std::isfinite(p.x())&&std::isfinite(p.y());}
inline bool similar(double a,double b){return std::abs(a-b)<=.05*(a+b);}
inline Point mean(const Path &p){Point c;for(Point q:p)c+=q;return c/p.size();}
inline double segmentDistance(Point p,Point a,Point b){
    const Point v=b-a;
    return len(p-a-v*(squared(v)>0?std::clamp(dot(p-a,v)/squared(v),0.,1.):0.));
}

// Leave room to replace a near-duplicate sample with an exact end point.
inline void append(Path &out,Point p,bool end=false){
    if(end)while(out.size()>1&&squared(out.last()-p)<=.05*.05)out.removeLast();
    if(out.isEmpty()||squared(out.last()-p)>.05*.05)out<<p;
}
inline void straight(Path &out,Point b,double spacing=12){
    const Point a=out.last();
    const int n=int(std::ceil(len(b-a)/spacing));
    for(int i=1;i<n;++i)out<<a+(b-a)*(double(i)/n);
    append(out,b,true);
}
inline void edge(Result &r,Point b,double spacing=12){
    r.spans<<Result::Span{b};
    straight(r.outline,b,spacing);
}
inline Result polygon(Kind k,const Path &corners){
    Result r{k,{corners.first()},{},true};
    for(int i=1;i<corners.size();++i)edge(r,corners[i]);
    edge(r,corners.first());
    return r;
}
inline Path head(Point tip,Point way,double length){
    const double arm=std::clamp(.18*length,10.,28.);
    const Point base=tip-way*(arm*std::cos(26*degree)),side=normal(way)*(arm*std::sin(26*degree));
    return {base-side,tip,base+side};
}
inline Result line(Kind k,Point a,Point b){
    Path out{a};straight(out,b);
    return {k,out,k==Kind::Arrow?head(b,unit(b-a),len(b-a)):Path(),false};
}
inline Result oval(Kind k,Point c,Point u,Point v){
    // Sample each quadrant separately so all four extrema survive even on a thin oval.
    const Result::Conic axes{c,u,v};
    const int n=std::max(2,int(std::ceil(pi/2*std::max(len(u),len(v))/2.35)));
    Path out{c+u};out.reserve(4*n+1);
    for(int q=0;q<4;++q){
        for(int i=1;i<n;++i){
            const Point t=axis(pi/2*i/n);
            append(out,c+u*t.x()+v*t.y());
        }
        append(out,c+v,true);
        Point old=u;u=v;v=-old;
    }
    return {k,out,{},true,{},axes};
}
inline Result box(Kind k,Point c,Point u,Point v){
    if(k==Kind::Rectangle)return polygon(k,{c-u-v,c+u-v,c+u+v,c-u+v});
    if(k==Kind::Diamond)return polygon(k,{c-v,c+u,c+v,c-u});
    return oval(k,c,u,v);
}
} // namespace Detail

inline QPointF snap(QPointF from,QPointF to){
    const auto d=to-from;
    constexpr double slope=.05240777928304121;   // tan(3 degrees)
    if(qAbs(d.y())<=slope*qAbs(d.x()))to.setY(from.y());
    else if(qAbs(d.x())<=slope*qAbs(d.y()))to.setX(from.x());
    return to;
}

// Sample a single solid stroke after choosing its start and cutting any dashes.
// Catmull-Rom borrows a tangent from the next edge. Keep its first sample
// close to the vertex, with some clearance above the pen's 1.5 px cutoff.
inline QPolygonF stroke(const QPolygonF &path){
    using namespace Detail;
    if(path.size()<3)return path;
    Path out{path.first()};
    out.reserve(path.size()+8);
    for(int i=1;i<path.size();++i){
        const Point b=path[i];
        if(i+1<path.size()&&turn(b-path[i-1],path[i+1]-b)<1e-7)continue;
        if(i+1==path.size()&&out.size()==1)return path;  // no corners
        const Point a=out.last();
        const double d=len(b-a);
        constexpr double minimum=1.55;
        if(d>=3*minimum){
            const Point step=(b-a)*std::min(1./3,1.8/d);
            out<<a+step;
            straight(out,b-step);
        }else if(d>=2*minimum)out<<(a+b)/2;
        out<<b;
    }
    return out;
}

inline Result draw(Kind kind,const QPointF &from,const QPointF &to){
    using namespace Detail;
    Point d=to-from;
    const double length=len(d);
    if(!std::isfinite(length)||length<6||length>maxLength)return {};
    if(kind==Kind::Line||kind==Kind::Arrow)return line(kind,from,to);
    double w=std::abs(d.x()),h=std::abs(d.y());
    if(kind==Kind::Circle){
        w=h=std::max(w,h);
        d={d.x()<0?-w:w,d.y()<0?-h:h};
    }else if(kind==Kind::Diamond){
        if(!w||!h)return {};
    }else{
        if(w<2||h<2)return {};
        if(kind==Kind::Triangle)return polygon(kind,{{from.x()+d.x()/2,from.y()},to,{from.x(),to.y()}});
        if(kind!=Kind::Rectangle&&kind!=Kind::Ellipse)return {};
    }
    return box(kind,from+d/2,{w/2,0},{0,h/2});
}

namespace Detail {
inline double lengthOf(const Path &p){
    double s=0;
    for(int i=1;i<p.size();++i)s+=len(p[i]-p[i-1]);
    return s;
}
inline Path resample(const Path &p,int count){
    const double step=lengthOf(p)/(count-1);
    if(step==0)return Path(count,p.first());
    Path out{p.first()};out.reserve(count);
    double walked=0;
    for(int i=1;i<p.size();++i){
        const Point v=p[i]-p[i-1];
        const double d=len(v);
        while(d>0&&out.size()<count-1&&step*out.size()<=walked+d)
            out<<p[i-1]+v*((step*out.size()-walked)/d);
        walked+=d;
    }
    out<<p.last();
    return out;
}
inline Path filtered(const Path &p){
    Path out{p.first()};out.reserve(p.size());
    for(int i=1;i+1<p.size();++i)out<<(p[i-1]+p[i]*2+p[i+1])/4;
    out<<p.last();
    return out;
}
inline Point farBarb(const Path &p,int tip){
    Point far;
    for(int i=tip+1;i<p.size();++i)if(squared(p[i]-p[tip])>squared(far))far=p[i]-p[tip];
    return far;
}
// Measure against the actual endpoints, before resampling can hide a peak.
inline bool straightRun(const Path &p){
    const Point a=p.first(),v=p.last()-a;
    const double chord=len(v),limit=chord*std::max(6.,.05*chord);
    if(chord<=.05)return false;
    for(Point q:p)if(std::abs(cross(v,q-a))>limit+1e-9)return false;
    return true;
}
inline double rmsOffset(const Path &samples){
    double sum=0;
    for(Point q:samples){
        const double d=segmentDistance(q,samples.first(),samples.last());
        sum+=d*d;
    }
    return std::sqrt(sum/samples.size());
}
// Even very narrow barbs are distinct if the pen came back to the tip
// between strokes on opposite sides of the shaft.
inline bool twoBarbs(const Path &p,int tip,Point shaft,double reach){
    double side=0;
    bool returned=false;
    for(int i=tip+1;i<p.size();++i){
        const Point v=p[i]-p[tip];
        if(side&&len(v)<.3*reach)returned=true;
        if(len(v)<.5*reach)continue;
        const double y=cross(shaft,v);
        if(returned&&side*y<0)return true;
        if(!returned)side=y;
    }
    return false;
}
inline Result straightArrow(const Path &p,bool narrow){
    const Point a=p.first();
    double far=0;
    for(Point b:p)far=std::max(far,len(b-a));
    int i=0;
    while(i+1<p.size()&&len(p[i]-a)<far*.97)++i;
    while(i+1<p.size()&&squared(p[i+1]-a)>=squared(p[i]-a))++i;
    const Point tip=p[i],v=tip-a;
    const double shaft=len(v);
    const Point barb=farBarb(p,i);
    const double reach=len(barb);
    if(reach<.06*shaft||reach>.35*shaft||-dot(barb,v)<std::cos(75*degree)*shaft*reach)return {};
    // A few samples wandering at pen-up are not a barb.
    if(narrow){
        if(rmsOffset(p.mid(0,i+1))>.035*shaft)return {};
        if(!twoBarbs(p,i,v,reach)&&
           (std::abs(cross(barb,v))<.05*reach*shaft||lengthOf(p.mid(i))>1.15*len(p.last()-tip)))return {};
    }
    for(int j=1;j<=i;++j)
        if(std::abs(cross(p[j]-a,v))>shaft*std::max(6.,.05*shaft))return {};
    return line(Kind::Arrow,a,tip);
}

inline Result circular(Point c,double r,double start,double sweep,const Path &arrow){
    const int n=2*int(std::ceil(r*std::abs(sweep)/4.8));
    Path out;out.reserve(n+1);
    for(int i=0;i<n;++i)append(out,c+axis(start+sweep*i/n)*r);
    append(out,c+axis(start+sweep)*r,true);
    return {arrow.isEmpty()?Kind::Arc:Kind::CurvedArrow,out,arrow,false,{},{c,axis(start)*r,{},sweep}};
}
// Fit the centre on the perpendicular bisector to keep both endpoints exact.
inline Result arc(const Path &p,int last){
    const auto chord=len(p[last]-p.first());
    if(chord<=.05)return {};
    const Point m=(p.first()+p[last])/2,u=normal(p[last]-p.first())/chord;
    double yy=0,yr=0;
    for(int i=1;i<last;++i){
        const Point v=p[i]-m;
        const double y=dot(v,u);
        yy+=y*y;yr+=y*(squared(v)-.25*chord*chord);
    }
    if(yy<=1e-9*chord*chord)return {};
    const Point c=m+u*(yr/(2*yy));
    const double r=len(p.first()-c);
    const double start=angle(p.first()-c);
    double total=0,forward=0,backward=0,a=start;
    for(int i=0;i<=last;++i){
        const double off=std::abs(len(p[i]-c)-r);
        if(off>chord*.08)return {};
        total+=off;
        if(i==last||i%std::max(1,(last+1)/16)==0){
            const double delta=std::remainder(angle(p[i]-c)-a,2*pi);
            if(delta>0)forward+=delta;else backward-=delta;
            a+=delta;
        }
    }
    const double sweep=a-start;
    // The raw chord test already excluded lines. A sparsely sampled cap
    // can lose some of its sagitta during resampling.
    if(total>.03*chord*(last+1)||std::min(forward,backward)>8*degree||
       std::abs(sweep)>320*degree||std::tan(std::abs(sweep)/4)<.075)return {};
    Path arrow;
    if(last+1<p.size()){
        const Point barb=farBarb(p,last),way=normal(axis(a))*(sweep<0?-1:1);
        const double reach=len(barb);
        if(reach<.03*chord||reach>.35*chord||-dot(barb,way)<std::cos(75*degree)*reach)return {};
        arrow=head(c+axis(a)*r,way,r*std::abs(sweep));
    }
    return circular(c,r,start,sweep,arrow);
}
inline Result openStroke(const Path &p){
    const int last=p.size()-1;
    for(int i=int(.55*p.size());i<last;++i){
        if(turn(p[i]-p[i-3],p[std::min(last,i+3)]-p[i])>=100*degree){
            if(auto found=arc(p,i))return found;
            break;
        }
    }
    return arc(p,last);
}

// The minimum-area frame is aligned with a hull edge. The diamond's axis
// follows the most distant pair of hull points instead.
struct Frame {Point c;double a,w,h;};
inline Path hullOf(Path p){
    std::sort(p.begin(),p.end(),[](Point a,Point b){
        return a.x()!=b.x()?a.x()<b.x():a.y()<b.y();
    });
    Path hull;
    for(int pass=0;pass<2;++pass){
        const int base=hull.size();
        for(Point q:p){
            while(hull.size()>=base+2&&cross(hull.last()-hull[hull.size()-2],q-hull.last())<=0)
                hull.removeLast();
            hull<<q;
        }
        hull.removeLast();
        std::reverse(p.begin(),p.end());
    }
    return hull;
}
inline Frame frameAt(const Path &hull,Point u){
    const Point v=normal(u);
    double x0=inf,x1=-inf,y0=inf,y1=-inf;
    for(Point p:hull){
        const double x=dot(p,u),y=dot(p,v);
        x0=std::min(x0,x);x1=std::max(x1,x);
        y0=std::min(y0,y);y1=std::max(y1,y);
    }
    return {u*((x0+x1)/2)+v*((y0+y1)/2),angle(u),x1-x0,y1-y0};
}
inline double errorOf(const Path &p,Frame f,Kind k){
    if(f.w<=.1||f.h<=.1)return inf;
    const Point u=axis(f.a)*(2/f.w),v=normal(axis(f.a))*(2/f.h);
    double total=0;
    for(Point q:p){
        const double x=std::abs(dot(q-f.c,u)),y=std::abs(dot(q-f.c,v));
        const double r=k==Kind::Diamond?x+y:k==Kind::Rectangle?std::max(x,y):std::sqrt(x*x+y*y);
        total+=std::abs(r-1);
    }
    return total/p.size();
}
inline Result fittedBox(Kind k,Frame f){
    if(k==Kind::Ellipse&&similar(f.w,f.h)){
        k=Kind::Circle;f.w=f.h=(f.w+f.h)/2;f.a=0;
    }
    while(f.a>pi/4){f.a-=pi/2;std::swap(f.w,f.h);}
    while(f.a<=-pi/4){f.a+=pi/2;std::swap(f.w,f.h);}
    const Point u=axis(std::abs(f.a)<10*degree?0:std::round(f.a/degree)*degree);
    return box(k,f.c,u*(f.w/2),normal(u)*(f.h/2));
}
inline double area2(const Path &p){
    double a=0;
    for(int i=1;i+1<p.size();++i)a+=cross(p[i]-p[0],p[i+1]-p[0]);
    return a;
}
struct Side {Point p,v;};
inline Side sideOf(const Path &p,int from,int to){
    const int n=p.size(),steps=(to-from+n)%n,trim=steps>8?2:0;
    Point c;
    for(int i=trim;i<=steps-trim;++i)c+=p[(from+i)%n];
    c/=steps+1-2*trim;
    double xx=0,xy=0,yy=0;
    for(int i=trim;i<=steps-trim;++i){
        const Point v=p[(from+i)%n]-c;
        xx+=v.x()*v.x();xy+=v.x()*v.y();yy+=v.y()*v.y();
    }
    return {c,axis(std::atan2(2*xy,xx-yy)/2)};
}
inline Path cornersOf(const Path &p){
    const int n=p.size();
    QList<double> bends(n);
    QList<int> peaks;
    for(int i=0;i<n;++i)bends[i]=turn(p[i]-p[(i+n-3)%n],p[(i+3)%n]-p[i]);
    for(int i=0;i<n;++i){
        if(bends[i]<40*degree)continue;
        bool peak=true;
        for(int j=1;j<=3;++j)
            if(bends[(i+n-j)%n]>=bends[i]||bends[(i+j)%n]>bends[i])peak=false;
        if(peak)peaks<<i;
    }
    const double perimeter=lengthOf(p)+len(p.first()-p.last());
    while(peaks.size()>=3&&peaks.size()<=6){
        const int count=peaks.size();
        Side sides[6];
        for(int i=0;i<count;++i)sides[i]=sideOf(p,peaks[i],peaks[(i+1)%count]);
        Path corners;
        int weak=-1;
        for(int i=0;i<count;++i){
            const Side a=sides[(i+count-1)%count],b=sides[i];
            const double det=cross(a.v,b.v);
            if(std::abs(det)<std::sin(12*degree)){weak=i;break;}
            corners<<a.p+a.v*(cross(b.p-a.p,b.v)/det);
        }
        for(int i=0;i<count&&weak<0;++i){
            const int j=(i+1)%count;
            if(len(corners[i]-corners[j])<.06*perimeter)weak=bends[peaks[i]]<bends[peaks[j]]?i:j;
        }
        if(weak<0)return corners;
        peaks.removeAt(weak);
    }
    return {};
}
inline double polygonError(const Path &loop,const Path &v,double scale){
    if(v.isEmpty()||scale<=0)return inf;
    double total=0;
    for(Point p:loop){
        double d=inf;
        for(int i=0;i<v.size();++i)d=std::min(d,segmentDistance(p,v[i],v[(i+1)%v.size()]));
        if(d>.25*scale)return inf;
        total+=d;
    }
    return total/(loop.size()*scale);
}
inline bool boxLike(const Path &p){
    if(p.size()!=4)return false;
    const double side=(lengthOf(p)+len(p.first()-p.last()))/4;
    bool right=true,equal=true;
    for(int i=0;i<4;++i){
        const Point a=p[i]-p[(i+3)%4],b=p[(i+1)%4]-p[i];
        if(std::abs(turn(a,b)-pi/2)>15*degree)right=false;
        if(std::abs(len(a)-side)>.1*side)equal=false;
    }
    return right||equal;
}
inline bool regularise(Path &p){
    const int n=p.size();
    const Point c=mean(p);
    const double side=(lengthOf(p)+len(p.first()-p.last()))/n;
    double radius=0;
    for(int i=0;i<n;++i){
        const Point a=p[i]-p[(i+n-1)%n],b=p[(i+1)%n]-p[i];
        if(std::abs(len(a)-side)>.15*side||std::abs(turn(a,b)-2*pi/n)>10*degree)return false;
        radius+=len(p[i]-c);
    }
    const double first=angle(p.first()-c);
    for(int i=0;i<n;++i)p[i]=c+axis(first+2*pi*i/n)*(radius/n);
    return true;
}
inline void triangle(Path &p){
    for(int i=0;i<3;++i){
        const Point c=p[i];
        int a=(i+1)%3,b=(i+2)%3;
        if(std::abs(turn(p[a]-c,p[b]-c)-pi/2)>10*degree)continue;
        if(squared(p[a]-c)<squared(p[b]-c))std::swap(a,b);
        double w=len(p[a]-c),h=len(p[b]-c);
        if(similar(w,h))w=h=(w+h)/2;
        const Point u=unit(p[a]-c),v=normal(u);
        p[a]=c+u*w;p[b]=c+v*(dot(p[b]-c,v)<0?-h:h);
        return;
    }
    for(int i=0;i<3;++i){
        const Point a=p[(i+1)%3],b=p[(i+2)%3];
        if(similar(len(p[i]-a),len(p[i]-b))){
            const Point m=(a+b)/2,v=normal(unit(b-a));
            p[i]=m+v*dot(p[i]-m,v);
            return;
        }
    }
}
inline void quadrilateral(Path &p){
    const Point a=p[1]-p[0],b=p[2]-p[1],c=p[3]-p[2],d=p[0]-p[3];
    const bool ac=turn(a,-c)<=10*degree,bd=turn(b,-d)<=10*degree;
    if(ac&&bd){
        const Point u=(a-c)/4,v=(b-d)/4,m=mean(p);
        p=Path{m-u-v,m+u-v,m+u+v,m-u+v};
    }else if(ac||bd){
        if(bd)std::rotate(p.begin(),p.begin()+1,p.end());
        const Point top=(p[0]+p[1])/2;
        Point bottom=(p[2]+p[3])/2;
        const Point u=unit(unit(p[1]-p[0])+unit(p[2]-p[3]));
        if(similar(len(p[2]-p[1]),len(p[3]-p[0])))bottom-=u*dot(bottom-top,u);
        const Point t=u*(len(p[1]-p[0])/2),s=u*(len(p[2]-p[3])/2);
        p=Path{top-t,top+t,bottom+s,bottom-s};
    }
}
inline Result fittedPolygon(Path p){
    const int n=p.size();
    if(area2(p)<0)std::reverse(p.begin(),p.end());
    if(n==4)quadrilateral(p);
    else if(!regularise(p)&&n==3)triangle(p);
    double tilt=pi;
    for(int i=0;i<n;++i){
        const double t=std::remainder(angle(p[(i+1)%n]-p[i]),pi/2);
        if(std::abs(t)<std::abs(tilt))tilt=t;
    }
    if(std::abs(tilt)<10*degree){
        const Point c=mean(p),u=axis(-tilt);
        for(Point &q:p)q=c+u*(q.x()-c.x())+normal(u)*(q.y()-c.y());
    }
    int first=0;
    for(int i=1;i<n;++i)
        if(p[i].y()<p[first].y()-.5||(std::abs(p[i].y()-p[first].y())<=.5&&p[i].x()<p[first].x()))first=i;
    std::rotate(p.begin(),p.begin()+first,p.end());
    return polygon(n==3?Kind::Triangle:Kind::Polygon,p);
}
inline Result closedStroke(const Path &p,int end){
    const Path hull=hullOf(p),loop=p.mid(0,end);
    const int n=hull.size();
    // A figure eight cancels much of its own area.
    if(n<3||std::abs(area2(loop))<.65*area2(hull))return {};
    Frame tight{{},0,inf,inf};
    Point longest;
    for(int i=0;i<n;++i){
        const Frame f=frameAt(hull,unit(hull[(i+1)%n]-hull[i]));
        if(f.w*f.h<tight.w*tight.h)tight=f;
        for(int j=i+1;j<n;++j)
            if(squared(hull[j]-hull[i])>squared(longest))longest=hull[j]-hull[i];
    }
    // An overshoot tracks the start of the loop. A letter's stem departs from it.
    for(int i=end+1;i<p.size();++i){
        double gap=inf;
        for(int j=1;j<=end/2;++j)gap=std::min(gap,segmentDistance(p[i],p[j-1],p[j]));
        if(gap>.08*len(longest))return {};
    }
    const Frame diagonal=frameAt(hull,unit(longest));
    const double rt=std::abs(std::remainder(tight.a,pi/2)),dt=std::abs(std::remainder(diagonal.a,pi/2));
    const double rect=errorOf(p,tight,Kind::Rectangle),ellipse=errorOf(p,tight,Kind::Ellipse);
    const double diamond=dt<=20*degree?errorOf(p,diagonal,Kind::Diamond):inf;
    // Only use tilt to break a close tie. A clearly rectangular fit wins
    // even when a diagonal happens to be vertical.
    const bool square=std::abs(tight.w-tight.h)<.02*(tight.w+tight.h);
    const bool tie=rect<=.1&&diamond<=.1&&(square||std::abs(rect-diamond)<.015);
    const bool standing=tie?dt<rt:diamond<rect;
    const double boxError=standing?diamond:rect;
    const Path corners=cornersOf(loop);
    const double poly=polygonError(loop,corners,(tight.w+tight.h)/4);
    if(poly<=.1&&!boxLike(corners)&&poly<boxError&&poly<.85*ellipse)return fittedPolygon(corners);
    if(std::min(ellipse,boxError)>.1)return {};
    if(ellipse<boxError)return fittedBox(Kind::Ellipse,tight);
    return standing?fittedBox(Kind::Diamond,diagonal):fittedBox(Kind::Rectangle,tight);
}

// Schneider's cubic fit, with a shared tangent at each knot.
struct Cubic {
    Point a,b,c,d;
    Point at(double t)const{
        const double s=1-t;
        return a*(s*s*s)+b*(3*s*s*t)+c*(3*s*t*t)+d*(t*t*t);
    }
    double refine(Point p,double t)const{
        const double s=1-t;
        const Point delta=at(t)-p,v=((b-a)*(s*s)+(c-b)*(2*s*t)+(d-c)*(t*t))*3;
        const Point acc=((c-b*2+a)*s+(d-c*2+b)*t)*6;
        const double denom=squared(v)+dot(acc,delta);
        return denom>1e-12?t-dot(delta,v)/denom:t;
    }
    void sample(Path &out)const{
        // A cubic's speed is bounded by three times its longest control edge.
        const int count=std::max(1,int(std::ceil(std::max({len(b-a),len(c-b),len(d-c)})*3/2.35)));
        for(int i=1;i<count;++i)append(out,at(double(i)/count));
        append(out,d,true);
    }
};
inline Cubic controls(const Point *p,int n,const double *u,Point left,Point right,double length){
    const Point a=p[0],d=p[n-1];
    double xx=0,xy=0,yy=0,x=0,y=0;
    for(int i=1;i<n-1;++i){
        const double t=u[i],s=1-t;
        const Point l=left*(3*t*s*s),r=right*(3*t*t*s),delta=p[i]-a-(d-a)*(t*t*(3-2*t));
        xx+=squared(l);xy+=dot(l,r);yy+=squared(r);
        x+=dot(l,delta);y+=dot(r,delta);
    }
    const double det=xx*yy-xy*xy;
    double l=0,r=0;
    if(det>1e-12){l=(x*yy-y*xy)/det;r=(y*xx-x*xy)/det;}
    if(std::min(l,r)<=1e-6*length||std::max(l,r)>length)l=r=len(d-a)/3;
    // On a convex span keep the handles inside the triangle formed by
    // the two tangents. Overshooting their intersection adds a false bend.
    const Point v=d-a;
    const double area=cross(left,right);
    if(cross(v,left)*cross(v,right)>0&&std::abs(area)>1e-9){
        l=std::min(l,cross(v,right)/area);
        r=std::min(r,cross(v,left)/area);
    }
    return {a,a+left*l,d+right*r,d};
}
inline void fit(Result &result,const Point *p,int n,Point left,Point right,double *u){
    u[0]=0;
    for(int i=1;i<n;++i)u[i]=u[i-1]+len(p[i]-p[i-1]);
    const double length=u[n-1];
    if(length<=.05){edge(result,p[n-1]);return;}
    for(int i=1;i<n;++i)u[i]/=length;
    Cubic curve=controls(p,n,u,left,right,length);
    for(int pass=0;pass<4;++pass){
        // Keep the parameters ordered during Newton refinement.
        for(int i=1;i<n-1;++i){
            const double t=curve.refine(p[i],u[i]);
            if(t>u[i-1]&&t<u[i+1])u[i]=t;
        }
        curve=controls(p,n,u,left,right,length);
    }
    result.spans<<Result::Span{curve.d,curve.b,curve.c,true};
    curve.sample(result.outline);
}

// A sharp turn persists as the measurement window shrinks. A smooth bend
// loses most of its turn. Keep indices in the original ink to pin the tips.
inline QList<int> sharpTurns(const Path &p,double radius){
    const int n=p.size();
    QList<double> s(n);
    s[0]=0;
    for(int i=1;i<n;++i)s[i]=s[i-1]+len(p[i]-p[i-1]);
    int cursors[6]={};
    auto at=[&](double d,int slot){
        int &i=cursors[slot];
        while(i+2<n&&s[i+1]<d)++i;
        if(s[i+1]==s[i])return p[i];
        return p[i]+(p[i+1]-p[i])*std::clamp((d-s[i])/(s[i+1]-s[i]),0.,1.);
    };
    QList<int> corners{0};
    double best=0;
    for(int i=1;i+1<n;++i){
        if(std::min(s[i],s.last()-s[i])<radius*.45)continue;
        const Point a=at(s[i]-radius,0),b=at(s[i]+radius,1);
        // Pen-up jitter can accumulate a long path without going anywhere.
        if(std::min(len(p[i]-a),len(b-p[i]))<radius*.45)continue;
        const double mid=turn(p[i]-a,b-p[i]);
        if(mid<42*degree)continue;
        const Point l=at(s[i]-2*radius,2),r=at(s[i]+2*radius,3);
        const double broad=turn(p[i]-l,r-p[i]);
        if(broad<45*degree||mid<.70*broad)continue;
        const double fine=turn(p[i]-at(s[i]-.25*radius,4),at(s[i]+.25*radius,5)-p[i]);
        if(fine<.8*mid||fine<.65*broad)continue;
        const double score=mid+broad+std::min(fine,mid);
        if(corners.size()==1||s[i]-s[corners.last()]>=radius){
            corners<<i;best=score;
        }else if(score>best){
            corners.last()=i;best=score;
        }
    }
    corners<<n-1;
    return corners;
}
inline int farthest(const Path &p,int a,int b,double tolerance){
    int split=a;
    for(int i=a+1;i<b;++i){
        const double d=segmentDistance(p[i],p[a],p[b]);
        if(d>tolerance){split=i;tolerance=d;}
    }
    return split;
}
// Use Douglas-Peucker on the denoised path to place knots at significant
// bends. Splitting on the raw cubic residual would fit the tremor as well.
inline void knots(const Path &p,int a,int b,double tolerance,QList<int> &indices){
    const int split=farthest(p,a,b,tolerance);
    if(split!=a){
        knots(p,a,split,tolerance,indices);
        knots(p,split,b,tolerance,indices);
    }else indices<<b;
}
// Estimate the endpoint tangent over half a span. Keep the first bend
// convex even when the nearest samples drift across the chord.
inline Point endTangent(Point a,Point mid,Point b,Point atB){
    const Point v=unit(b-a),u=unit(mid-a);
    if(dot(v,u)>0&&cross(v,u)*cross(v,atB)<0)return u;
    return unit(v*3-atB);
}
inline void smoothPart(Result &out,const Path &part,double scale){
    const Point a=part.first(),b=part.last();
    const double chord=len(b-a);
    if(straightRun(part)){
        edge(out,b,chord>12?12:2.4);
        return;
    }
    const double length=lengthOf(part);
    const int count=std::clamp(int(std::ceil(length/std::max(1.,scale*.01))),16,256);
    const Path clean=filtered(filtered(resample(part,count)));
    QList<int> index{0};
    // Keep the noise floor proportional on very small or very large strokes.
    const double extent=std::min(scale,length);
    knots(clean,0,count-1,std::clamp(6.,.018*extent,.03*extent),index);
    if(index.size()==2){edge(out,b,2.4);return;}
    Path tangent;
    for(int i=1;i+1<index.size();++i){
        const Point q=clean[index[i]];
        tangent<<unit(unit(q-clean[index[i-1]])+unit(clean[index[i+1]]-q));
    }
    const int first=index[1],last=index[index.size()-2];
    tangent.prepend(endTangent(a,clean[first/2],clean[first],tangent.first()));
    tangent.append(-endTangent(b,clean[(last+count-1)/2],clean[last],-tangent.last()));
    QList<double> params(count);
    for(int i=1;i<index.size();++i)
        fit(out,clean.constData()+index[i-1],index[i]-index[i-1]+1,tangent[i-1],-tangent[i],params.data());
}
// Dense stationary jitter can multiply the measured path length. Use a
// short moving average before measuring turns when the two lengths diverge.
inline Path guide(const Path &p,double scale,double coarse){
    const double length=lengthOf(p);
    if(coarse<=0||length<1.12*coarse||length>.04*scale*p.size())return p;
    const int radius=int(std::min(.125,.009*scale/coarse)*p.size());
    if(!radius)return p;
    Path clean;clean.reserve(p.size());
    Point sum;
    int l=0,r=0;
    for(int i=0;i<p.size();++i){
        const int w=std::min({radius,i,int(p.size())-i-1});
        while(r<=i+w)sum+=p[r++];
        while(l<i-w)sum-=p[l++];
        clean<<(w?sum/(2*w+1):p[i]);
    }
    return clean;
}
// Two long, straight sides support a corner even if local tremor masks it.
// Measure RMS across each side, giving the stationary tail no extra weight.
inline bool straightSide(const Path &raw,const Path &samples){
    if(straightRun(raw))return true;
    const double chord=len(raw.last()-raw.first()),length=lengthOf(samples);
    return length<1.2*chord&&lengthOf(raw)>1.01*length&&rmsOffset(samples)<=std::max(8.,.035*chord);
}
inline Result smooth(const Path &ink,double scale,double coarse){
    const int peak=farthest(ink,0,ink.size()-1,.15*scale);
    const double bend=turn(ink[peak]-ink.first(),ink.last()-ink[peak]);
    if(peak&&len(ink.last()-ink.first())>.2*scale&&bend>55*degree){
        const Path left=ink.mid(0,peak+1),right=ink.mid(peak);
        constexpr int count=48,quarter=count/4;
        const Path before=filtered(resample(left,count)),after=filtered(resample(right,count));
        const double local=turn(ink[peak]-before[count-3],after[2]-ink[peak]);
        // A rounded peak has nearly parallel incoming and outgoing tails.
        const double outer=turn(before[quarter]-ink.first(),ink.last()-after[count-1-quarter]);
        if(local>45*degree&&outer>.55*bend&&straightSide(left,before)&&straightSide(right,after)){
            Result out{Kind::Curve,{ink.first()},{},false};
            edge(out,ink[peak]);edge(out,ink.last());
            return out;
        }
    }
    const Path p=guide(ink,scale,coarse);
    const auto cuts=sharpTurns(p,std::clamp(scale*.065,8.,44.));
    // Closing the loop must also respect the one-pixel endpoint tolerance.
    const bool closed=len(p.last()-p.first())<std::min(1.,.05*scale);
    Result out{Kind::Curve,{p.first()},{},closed};
    for(int i=1;i<cuts.size();++i){
        const Point end=closed&&i+1==cuts.size()?ink.first():ink[cuts[i]];
        if(cuts[i]==cuts[i-1]+1){
            edge(out,end,len(end-out.outline.last())>12?12:2.4);
            continue;
        }
        Path part=p.mid(cuts[i-1],cuts[i]-cuts[i-1]+1);
        part.first()=ink[cuts[i-1]];part.last()=end;
        smoothPart(out,part,scale);
    }
    return out;
}
} // namespace Detail

inline Result recognise(const QPolygonF &ink,qreal minSize=24){
    using namespace Detail;
    if(!std::isfinite(minSize))return {};
    Path p;p.reserve(ink.size());
    double x0=inf,y0=inf,x1=-inf,y1=-inf;
    for(Point q:ink){
        if(!valid(q)||(!p.isEmpty()&&squared(q-p.last())==0))continue;
        p<<q;
        x0=std::min(x0,q.x());x1=std::max(x1,q.x());
        y0=std::min(y0,q.y());y1=std::max(y1,q.y());
    }
    const double diagonal=len({x1-x0,y1-y0}),travel=lengthOf(p);
    if(p.size()<3||diagonal<minSize||diagonal<=.05||!std::isfinite(diagonal)||travel>maxLength)return {};
    const Path samples=filtered(resample(p,96));
    const double chord=len(p.last()-p.first());
    if(chord>.2*diagonal){
        const bool narrow=straightRun(p);
        if(auto arrow=straightArrow(samples,narrow))return arrow;
        // Dense noise can inflate travel and put isolated points outside the band.
        if(narrow||(travel>1.12*chord&&straightRun(samples)&&rmsOffset(samples)<.03*chord))
            return line(Kind::Line,p.first(),p.last());
    }
    int end=int(.65*samples.size());
    for(int i=end+1;i<samples.size();++i)
        if(squared(samples[i]-samples[0])<squared(samples[end]-samples[0]))end=i;
    const Result found=len(samples[end]-samples[0])<=.2*diagonal?closedStroke(samples,end):openStroke(samples);
    if(found)return found;
    return smooth(p,diagonal,lengthOf(samples));
}

// Always transform the fit at pen-down size. A preview is never the next input.
class Pull {
    Result original;
    QPointF stopped,fixed,reach;
    double diagonal=0,travel=0;
    bool reverse=false;

    static double sizeOf(const QPolygonF &path){
        const auto box=path.boundingRect();
        return Detail::len(box.bottomRight()-box.topLeft());
    }
    Result sample(QPointF factor)const{
        using namespace Detail;
        // A complex multiplier applies a uniform scale and a rotation, never a reflection.
        auto rotate=[factor](Point p){return factor*p.x()+normal(factor)*p.y();};
        auto map=[&](Point p){return fixed+rotate(p-fixed);};
        const auto &c=original.conic;
        if(original.kind==Kind::Circle || original.kind==Kind::Ellipse)
            return oval(original.kind,map(c.center),rotate(c.u),rotate(c.v));
        if(c.sweep){
            Path arrow;
            for(Point p:original.head)arrow<<map(p);
            const Point radius=rotate(c.u);
            return circular(map(c.center),len(radius),angle(radius),c.sweep,arrow);
        }
        Result out{original.kind,{map(original.outline.first())},{},original.closed};
        for(const auto &s:original.spans){
            const Point end=map(s.end);
            if(s.cubic){
                const Cubic curve{out.outline.last(),map(s.control1),map(s.control2),end};
                out.spans<<Result::Span{end,curve.b,curve.c,true};
                curve.sample(out.outline);
            }else edge(out,end,original.kind==Kind::Curve && len(end-out.outline.last())<=12?2.4:12);
        }
        return out;
    }
public:
    Pull(const Result &shape,QPointF stop):original(shape),stopped(stop){
        using namespace Detail;
        const auto &path=shape.outline;
        if(path.size()<2)return;
        diagonal=sizeOf(path);travel=lengthOf(path);
        Point grip=path.last();
        fixed=path.first();
        if(shape.closed){
            // Project onto the segments, including the interior of a straight side.
            double best=inf;
            for(int i=1;i<path.size();++i){
                const Point a=path[i-1],v=path[i]-a;
                if(!squared(v))continue;
                const Point q=a+v*std::clamp(dot(stop-a,v)/squared(v),0.,1.);
                const double d=squared(stop-q);
                if(d<best){best=d;grip=q;}
            }
            fixed=path.boundingRect().center()*2-grip;
        }else if((shape.kind==Kind::Line || shape.kind==Kind::Arrow) && squared(stop-fixed)<squared(stop-grip)){
            reverse=true;std::swap(fixed,grip);
        }
        reach=grip-fixed;
    }
    bool beyondThreshold(QPointF p)const{return Detail::squared(p-stopped)>6*6;}
    Result at(QPointF p)const{
        using namespace Detail;
        if(!valid(p) || !valid(stopped))return {};
        if(p==stopped || squared(reach)<1e-12 || !diagonal)return original;
        constexpr double minimum=24;
        Point target=reach+(p-stopped),factor;
        if(original.closed){
            factor={std::max(minimum/diagonal,dot(target,reach)/squared(reach)),0};
        }else{
            // Pushing back through the anchor stops there. A sideways drag can still turn.
            if(dot(target,reach)<=0 && segmentDistance({},reach,target)<minimum*len(reach)/diagonal)
                target=reach*(minimum/diagonal);
            if(original.kind==Kind::Line || original.kind==Kind::Arrow){
                target=snap({},target);
                if(len(target)>maxLength)return {};
                if(len(target)<minimum)target=unit(target)*minimum;
                return reverse?line(original.kind,fixed+target,fixed):line(original.kind,fixed,fixed+target);
            }
            factor=Point(dot(reach,target),cross(reach,target))/squared(reach);
        }
        if(!valid(factor) || len(factor)*travel>maxLength)return {};
        // Rotation changes an open curve's bounding box. Measure the resampled
        // extrema as well, since they need not fall on the old sample indices.
        // A rotated box's diagonal can increase by up to sqrt(2). Only rule
        // out scales below that bound before measuring the new box.
        const double least=minimum/(std::numbers::sqrt2*diagonal);
        if(len(factor)<least)factor=unit(factor)*least;
        Result out=sample(factor);
        for(int i=0;i<3;++i){
            const double d=sizeOf(out.outline);
            if(d>=minimum-1e-9 || !d)break;
            factor*=(minimum+1e-7)/d;
            out=sample(factor);
        }
        return out;
    }
};
} // namespace Shapes
