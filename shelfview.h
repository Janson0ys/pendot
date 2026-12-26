#pragma once
#include "covers.h"
#include "shelficons.h"
#include <QAccessible>
#include <QAbstractButton>
#include <QElapsedTimer>
#include <QLabel>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>
#include <QEvent>
#include <QMouseEvent>
#include <QTabletEvent>

namespace Shelf {
struct Item {
    QString kind,path,name,identity;
    Note note;
    int colour=-1,count=0;
    bool outside=false,open=false;
    Trashed trash{};
};

inline QString age(const QDateTime &date){
    if(!date.isValid())return {};
    const auto t=date.toLocalTime(),now=QDateTime::currentDateTime();
    const auto mins=t.secsTo(now)/60,days=t.date().daysTo(now.date());
    if(mins<1)return "刚刚";
    if(mins<60)return QString::number(mins)+" 分钟前";
    if(days==0)return "今天 "+t.toString("HH:mm");
    if(days==1)return "昨天 "+t.toString("HH:mm");
    if(days==2)return "前天";
    if(days<7)return QString::number(days)+" 天前";
    return t.toString(t.date().year()==now.date().year()?"M 月 d 日":"yyyy 年 M 月 d 日");
}

class Canvas final:public QWidget {
    Q_OBJECT
    struct Tile {
        Item item;
        QRect box,paper,star,more;
        QImage image;
        int pixels=0;
        bool pending=false,ready=false;
        bool recent()const{return item.kind=="recent";}
        bool folder()const{return item.kind=="folder"||(item.kind=="trash"&&item.trash.folder);}
        QString label()const{return item.kind+':'+item.name;}
    };
    Colors c=Colors::of(false);
    QList<Item> source;
    QList<Tile> tiles;
    QList<std::pair<int,QString>> headings;
    QScrollBar *scroll=new QScrollBar(Qt::Vertical,this);
    bool rows=false,flat=false,multi=false;
    QHash<QString,QString> chosen; // one entry per path, even when a note is also in Continue
    QString target;
    int focus=-1,hover=-1,pressed=-1;
    bool keyboard=false,down=false,held=false,pan=false,ctrl=false;
    QPoint start,here;
    int initial=0;
    enum Part {Body,Star,More,Right} button=Body;
    QTimer hold,edge;
    QElapsedTimer pen;
    QList<Item> dragging;
    QLabel *ghost;
    QThreadPool pool;
    int generation=0,working=0;
    int offset()const{return scroll->value();}
    int hit(QPoint p)const{
        if(!rect().contains(p))return -1;
        p.ry()+=offset();
        for(int i=0;i<tiles.size();++i){
            if(tiles[i].box.contains(p))return i;
        }
        return -1;
    }
    Part partAt(int i,QPoint p)const{
        if(i<0||multi)return Body;
        p.ry()+=offset();
        if(tiles[i].star.contains(p))return Star;
        if(tiles[i].more.contains(p))return More;
        return Body;
    }
    static QString location(const Item &it){
        if(it.outside)return QDir::toNativeSeparators(QFileInfo(it.path).absolutePath());
        QString s=it.kind=="trash"?it.trash.from:it.note.folder;
        return s.isEmpty()?QString("书架"):s.replace('/'," / ");
    }
    static QString pages(const Tile &t){
        const auto &it=t.item;
        if(t.folder())return QString::number(it.kind=="trash"?it.trash.notes:it.count)+" 本";
        if(it.kind=="trash")return {};
        if(it.note.broken)return "打不开";
        if(it.note.canvas)return "画布";
        const int n=it.note.pages;
        if(t.recent()&&n>0)return QString("第 %1 页，共 %2 页").arg(std::clamp(it.note.page,0,n-1)+1).arg(n);
        return QString::number(n)+" 页";
    }
    QString timeText(const Tile &t)const{
        return age(t.item.kind=="trash"?t.item.trash.when:t.recent()||byOpened?t.item.note.opened:t.item.note.modified);
    }
    static QString description(const Tile &t){
        return (t.recent()?QString("继续写，"):t.folder()?QString("文件夹，"):QString("笔记，"))+
            t.item.name+"，"+pages(t)+"，"+location(t.item)+(t.item.open?"，开着":"")+(t.item.note.starred?"，已收藏":"");
    }
    void markFocus(int i,bool byKey){
        focus=i;keyboard=byKey;
        setAccessibleName(i<0?QString("书架内容"):description(tiles[i]));
        update();
    }
    // When a screen reader is in use, expose the painted cards as named buttons.
    class ReaderButton:public QAbstractButton {
        void paintEvent(QPaintEvent *)override{}
    public:
        int index=-1;
        Part part=Body;
        explicit ReaderButton(Canvas *view):QAbstractButton(view){
            setAttribute(Qt::WA_TransparentForMouseEvents);
            setFocusPolicy(Qt::NoFocus);
            connect(this,&QAbstractButton::clicked,view,[this,view]{
                if(index<0||index>=view->tiles.size()||view->busy)return;
                const auto &tile=view->tiles[index];
                if(part==More&&view->menu)view->menu(tile.item,mapToGlobal(rect().center()));
                else if(part==Star&&view->star)view->star(tile.item);
                else view->click(index);
            });
        }
    };
    QList<ReaderButton*> readers;
    void accessibleItems(){
        int n=0;
        auto expose=[&](int i,Part part,QRect r,const QString &label){
            const auto box=r.translated(0,-offset()).intersected(rect());
            if(box.isEmpty())return;
            if(n==readers.size())readers<<new ReaderButton(this);
            auto *b=readers[n++];
            b->index=i;b->part=part;
            b->setAccessibleName(label);
            b->setGeometry(box);
            b->show();
        };
        if(QAccessible::isActive()&&isVisible())for(int i=0;i<tiles.size();++i){
            const auto &t=tiles[i];
            if(!t.box.intersects(rect().translated(0,offset())))continue;
            expose(i,Body,t.box,description(t));
            if(multi)continue;
            expose(i,More,t.more,t.item.name+"，更多操作");
            if(t.star.isValid())expose(i,Star,t.star,t.item.name+(t.item.note.starred?"，取消收藏":"，收藏"));
        }
        while(n<readers.size())readers[n++]->hide();
    }
    void arrange(bool refresh=false){
        ++generation;
        const int w=std::max(1,width()-48);
        const auto old=std::exchange(tiles,{});
        const Item current=focus<0?Item{}:old[focus].item;
        const Item pressedItem=pressed<0?Item{}:old[pressed].item;
        QHash<QString,int> covers;
        for(int i=0;i<old.size();++i)if(!old[i].image.isNull())
            covers.insert(old[i].item.kind+old[i].item.path,i);
        headings.clear();
        focus=hover=pressed=-1;
        int y=12;
        for(int first=0;first<source.size();){
            const QString kind=source[first].kind;
            int end=first+1;
            while(end<source.size()&&source[end].kind==kind)++end;
            const bool recent=kind=="recent",folder=kind=="folder";
            int cols=1,dx=16,dy=16,cw=w,ch=44,paper=0;
            if(!rows){
                if(recent){
                    cols=std::min(4,(w+16)/396);
                    if(!cols){first=end;continue;}
                    ch=148;
                }else if(folder){cols=std::max(1,(w+16)/300);ch=68;}
                else{
                    dx=20;dy=24;cols=std::max(1,(w+dx)/200);
                    cw=std::min(216,(w+dx)/cols-dx);
                    paper=qRound(cw*4./3);
                    ch=paper+50+(flat?21:0);
                }
            }else dy=0;
            if(!flat&&kind!="trash"){
                headings.append({y,recent?"继续写":folder?"文件夹":"笔记"});
                y+=32;
            }
            const int count=recent&&!rows?std::min(end-first,cols):end-first;
            for(int k=0;k<count;++k){
                const int col=k%cols;
                const bool equal=recent||folder||rows;
                const int x=24+(equal?col*(w+dx)/cols:cols==1?0:col*(w-cw)/(cols-1));
                const int right=equal?24+(col+1)*(w+dx)/cols-dx:x+cw;
                Tile t;
                t.item=source[first+k];
                t.box={x,y+(k/cols)*(ch+dy),right-x,ch};
                const int top=t.box.top();
                const auto &note=t.item.note;
                // An upright page fills its frame and loses a sliver; any other gets a frame of its own shape.
                const auto fit=[&](int across,int most){
                    const auto ideal=note.size.isEmpty()?most:across*note.size.height()/note.size.width();
                    return ideal>most*.9?most:std::max(24,qRound(ideal));
                };
                if(!rows&&recent){const int h=fit(90,124);t.paper={x+12,top+12+(124-h)/2,96,h};}
                if(paper){
                    const int h=fit(cw-8,paper);
                    t.box.setTop(top+paper-h);
                    t.paper={x,t.box.top(),cw,h};
                }
                if(t.paper.isValid()&&!note.broken&&kind!="trash"){
                    double across=t.paper.width()-(recent?6:8);
                    if(!note.size.isEmpty())across=std::max(across,t.paper.height()*note.size.width()/note.size.height());
                    t.pixels=std::max(1,qCeil(across*devicePixelRatioF()));
                    if(int prev=covers.value(kind+t.item.path,-1);prev>=0){
                        const auto &was=old[prev];
                        if(was.item.note.id==note.id&&was.item.note.modified==note.modified&&(!recent||was.item.note.page==note.page)){
                            t.image=was.image;
                            t.ready=!refresh&&was.ready&&was.pixels==t.pixels;
                        }
                    }
                }
                if(!t.item.outside&&!note.broken&&(kind=="note"||recent)){
                    if(rows)t.star={right-44,top+4,36,36};
                    else t.star={t.paper.right()-38,t.paper.top()+3,36,36};
                }
                if(rows)t.more={right-82,top+4,36,36};
                else if(paper)t.more={right-36,top+paper,36,36};
                else t.more={right-44,top+(recent?8:16),36,36};
                if(current.path==t.item.path&&current.kind==kind)focus=tiles.size();
                if(pressedItem.path==t.item.path&&pressedItem.kind==kind&&pressedItem.note.id==note.id)pressed=tiles.size();
                tiles.append(std::move(t));
            }
            y+=((count+cols-1)/cols)*(ch+dy)-dy+20;
            first=end;
        }
        {
            const QSignalBlocker silent(scroll);
            scroll->setGeometry(width()-10,0,10,height());
            scroll->setPageStep(height());
            scroll->setRange(0,std::max(0,y-height()));
            scroll->setVisible(scroll->maximum()>0);
        }
        if(down&&!pressedItem.kind.isEmpty()&&pressed<0)cancelDrag();
        if(focus<0)keyboard=false;
        markFocus(focus,keyboard);
        accessibleItems();
        requestCovers();
    }
    // Only two jobs can be outstanding. Choose the next one from the current
    // viewport on completion, so a fast scroll never leaves a queue behind.
    void requestCovers(){
        if(rows||!isVisible()||height()<=0)return;
        const auto screen=rect().translated(0,offset());
        const auto nearScreen=screen.adjusted(0,-height(),0,height());
        for(auto &t:tiles)if((t.ready||!t.image.isNull())&&!nearScreen.intersects(t.paper)){
            t.ready=false;t.image={};
        }
        while(working<2){
            int next=-1;
            for(int i=0;i<tiles.size();++i){
                const auto &t=tiles[i];
                if(t.ready||t.pending||!t.pixels||!nearScreen.intersects(t.paper))continue;
                if(screen.intersects(t.paper)){next=i;break;}
                if(next<0)next=i;
            }
            if(next<0)return;
            auto &t=tiles[next];
            t.pending=true;
            ++working;
            pool.start([this,next,gen=generation,note=t.item.note,page=t.recent()?-1:0,pixels=t.pixels]{
                auto img=cover(note,page,pixels);
                QMetaObject::invokeMethod(this,[this,next,gen,img=std::move(img)]{
                    --working;
                    if(gen==generation&&isVisible()){
                        auto &t=tiles[next];
                        t.pending=false;
                        const auto box=t.paper.translated(0,-offset());
                        if(rect().adjusted(0,-height(),0,height()).intersects(box)){
                            t.image=img;t.ready=true;
                            if(box.intersects(rect()))update(box);
                        }
                    }
                    requestCovers();
                },Qt::QueuedConnection);
            });
        }
    }
    static QFont face(int size,bool bold){
        QFont f("Microsoft YaHei UI");
        f.setPixelSize(size);
        if(bold)f.setWeight(QFont::DemiBold);
        return f;
    }
    static void text(QPainter &p,QRect box,const QString &s,QColor ink,int size=12,bool bold=false,int align=Qt::AlignLeft){
        if(s.isEmpty()||box.isEmpty())return;
        p.setFont(face(size,bold));
        p.setPen(ink);
        p.drawText(box,align|Qt::AlignVCenter|Qt::TextSingleLine,p.fontMetrics().elidedText(s,Qt::ElideRight,box.width()));
    }
    static void card(QPainter &p,QRect box,QColor fill,QColor edge,int corner=8){
        p.setPen(QPen(edge,1));
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(box).adjusted(.5,.5,-.5,-.5),corner,corner);
    }
    void symbol(QPainter &p,QRect box,const QString &name,QColor color,int size)const{
        p.drawPixmap(box.x()+(box.width()-size)/2,box.y()+(box.height()-size)/2,glyph(name,color,size,devicePixelRatioF()));
    }
    void paper(QPainter &p,const Tile &t,QRect box,QColor edge,int spine)const{
        const QRectF r=QRectF(box).adjusted(.5,.5,-.5,-.5);
        QPainterPath path;
        path.moveTo(r.left()+2,r.top());
        path.lineTo(r.right()-4,r.top());
        path.quadTo(r.topRight(),r.topRight()+QPointF(0,4));
        path.lineTo(r.right(),r.bottom()-4);
        path.quadTo(r.bottomRight(),r.bottomRight()-QPointF(4,0));
        path.lineTo(r.left()+2,r.bottom());
        path.quadTo(r.bottomLeft(),r.bottomLeft()-QPointF(0,2));
        path.lineTo(r.left(),r.top()+2);
        path.quadTo(r.topLeft(),r.topLeft()+QPointF(2,0));
        path.closeSubpath();
        p.save();
        p.setClipPath(path,Qt::IntersectClip);
        p.fillRect(box,Qt::white);
        p.fillRect(QRect(box.x(),box.y(),spine,box.height()),ink(t.item.colour));
        if(!t.image.isNull()){
            const auto area=box.adjusted(spine,0,0,0);
            auto size=t.image.size().scaled(area.size(),Qt::KeepAspectRatioByExpanding);
            if(size.width()>area.width()*1.15)size=t.image.size().scaled(area.size(),Qt::KeepAspectRatio);
            p.drawImage(QRect(area.topLeft(),size),t.image);
        }else if(t.item.note.broken)text(p,box,"打不开",QColor(0xb3372b),13,false,Qt::AlignHCenter);
        else if(t.item.kind=="trash")symbol(p,box,t.folder()?"folder":"trash",ink(t.item.colour),42);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(edge,c.dark()&&edge==c.accent?2:1));   // blue fades between white paper and a dark page
        p.drawPath(path);
    }
    void title(QPainter &p,const Tile &t,QRect line,bool showMore)const{
        if(showMore)line.setRight(t.more.left()-2);
        if(t.item.open){
            auto word=line;
            if(rows)word.setWidth(std::min(line.width(),QFontMetrics(face(14,true)).horizontalAdvance(t.item.name)+34));
            text(p,word,"开着",c.accent,12,true,Qt::AlignRight);
            line.adjust(0,0,-34,0);
        }
        if(t.item.note.starred&&!rows){
            symbol(p,QRect(line.right()-15,line.y(),16,line.height()),"star",ink(4),16);
            line.adjust(0,0,-22,0);
        }
        text(p,line,t.item.name,c.text,14,true);
    }
    void drawTile(QPainter &p,const Tile &t,int i)const{
        const auto &it=t.item;
        const auto box=t.box;
        const int x=box.x(),y=box.y(),w=box.width();
        const bool selected=chosen.contains(it.path),hot=hover==i&&!down&&!busy;
        const bool active=selected||(!target.isEmpty()&&target==it.path);
        const bool showMore=hot&&!multi;
        const QColor border=active||(it.open&&!multi)?c.accent:c.line;
        const bool lifted=std::any_of(dragging.cbegin(),dragging.cend(),[&](const Item &d){return d.path==it.path;});
        p.setOpacity(lifted?.4:1);
        auto fill=hot?c.hover:c.card;
        if(active)fill=c.dark()?QColor(0x293b50):QColor(0xe6f0ff);
        const auto info=pages(t),when=timeText(t);
        if(rows){
            if(active||hot)card(p,box,fill,active?c.accent:fill,6);
            else{p.setPen(c.line);p.drawLine(box.bottomLeft(),box.bottomRight());}
            if(t.folder())symbol(p,{x+5,y,24,44},"folder",folderInk(it.colour),22);
            else card(p,{x+12,y+8,7,28},ink(it.colour),ink(it.colour),2);
            const int area=w-120,folder=x+32+area*38/100,n=x+32+area*64/100,time=x+32+area*78/100;
            title(p,t,{x+32,y,folder-x-42,44},false);
            if(flat||t.recent())text(p,{folder,y,n-folder-8,44},location(it),c.sub,13);   // elsewhere every row would say the same
            text(p,{n,y,time-n-8,44},info,it.note.broken?c.warn:c.sub,13);
            text(p,{time,y,t.more.left()-time,44},when,c.sub,13);
        }else if(t.recent()){
            card(p,box,fill,border);
            paper(p,t,t.paper,c.line,6);
            title(p,t,{x+124,y+16,w-136-(multi?30:0),20},showMore);
            text(p,{x+124,y+54,w-136,18},location(it),c.sub);
            text(p,{x+124,y+75,w-136,18},info,c.sub);
            text(p,{x+124,y+115,w-136,18},when,c.sub);
        }else if(it.kind=="folder"){
            card(p,box,fill,border);
            symbol(p,{x+16,y,28,68},"folder",folderInk(it.colour),28);
            title(p,t,{x+56,y+13,w-72-(multi?28:0),20},showMore);
            text(p,{x+56,y+37,w-72,18},info,c.sub);
        }else{
            if(active||hot)card(p,box.adjusted(-5,-5,5,5),fill,active?c.accent:fill);
            paper(p,t,t.paper,border,8);
            const int base=t.paper.bottom()+1;
            title(p,t,{x,base+8,w,20},showMore);
            text(p,{x,base+32,w,18},info.isEmpty()?when:when.isEmpty()?info:info+" · "+when,it.note.broken?c.warn:c.sub);
            if(flat)text(p,{x,base+53,w,18},location(it),c.sub);
        }
        const bool showStar=t.star.isValid()&&((hot&&!multi)||(rows&&it.note.starred));
        if(!rows&&!it.note.pdf.isEmpty()){
            QRect tag(t.paper.right()-42-(showStar||(multi&&!t.recent())?34:0),t.paper.y()+8,35,20);
            card(p,tag,c.bg,c.line,2);
            text(p,tag,"PDF",c.sub,12,true,Qt::AlignHCenter);
        }
        if(showStar){
            if(!rows)card(p,t.star.adjusted(3,3,-3,-3),c.card,c.line,6);
            symbol(p,t.star,it.note.starred?"star":"starred",it.note.starred?ink(4):c.sub,20);
        }
        if(showMore)symbol(p,t.more,"more",c.sub,20);
        if(multi&&it.kind!="trash"){
            QRect mark(box.right()-33,y+15,22,22);
            if(rows)mark.moveCenter(t.more.center());
            else if(it.kind=="folder")mark.moveTop(y+23);
            else if(!t.recent())mark.moveTopRight(t.paper.topRight()+QPoint(-8,8));
            const QColor blue(0x1a73e8);
            card(p,mark,selected?blue:c.card,selected?blue:c.sub,5);
            if(selected)symbol(p,mark,"check",Qt::white,16);
        }
        if(keyboard&&focus==i&&hasFocus()){
            p.setPen(QPen(c.text,1,Qt::DashLine));p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(box.adjusted(-2,-2,2,2),8,8);
        }
        p.setOpacity(1);
    }
    void paintEvent(QPaintEvent *e)override{
        QPainter p(this);
        p.fillRect(e->rect(),c.bg);
        p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
        p.translate(0,-offset());
        const auto view=e->rect().translated(0,offset()).adjusted(-6,-6,6,6);
        for(const auto &[y,name]:std::as_const(headings))
            if(y+20>=view.top()&&y<=view.bottom())text(p,{24,y,width()-48,20},name,c.text,14,true);
        for(int i=0;i<tiles.size();++i)if(view.intersects(tiles[i].box))drawTile(p,tiles[i],i);
    }
    void preview(){
        const auto &t=tiles[pressed];
        const auto scale=devicePixelRatioF();
        const QSize size(90,114);
        QPixmap pm(size*scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
        if(t.folder())symbol(p,{0,0,78,78},"folder",folderInk(t.item.colour),78);
        else paper(p,t,{0,0,78,t.paper.isEmpty()?102:78*t.paper.height()/t.paper.width()},c.line,5);
        if(dragging.size()>1){
            const QRect badge(50,0,40,26);
            card(p,badge,c.primary,c.line);
            text(p,badge,QString::number(dragging.size()),c.primaryText,13,true,Qt::AlignHCenter);
        }
        p.end();
        ghost->setPixmap(pm);
        ghost->resize(size);
        ghost->show();
        ghost->raise();
    }
    void choose(int i,bool toggle){
        const auto &it=tiles[i].item;
        if(it.kind=="trash")return;
        if(!multi)setMulti(true);
        if(toggle&&chosen.contains(it.path))chosen.remove(it.path);
        else chosen.insert(it.path,it.kind);
        update();
        if(selectionChanged)selectionChanged();
    }
    void click(int i,bool control=false){
        const Item it=tiles[i].item;
        if(multi||control)choose(i,true);
        else if(it.kind=="trash"){if(menu)menu(it,mapToGlobal(tiles[i].box.center()-QPoint(0,offset())));}
        else if(!it.note.broken&&activate)activate(it);
    }
    void point(QPoint p){
        here=p;
        if(const int i=hit(p);hover!=i){
            hover=i;
            setCursor(i<0||busy?Qt::ArrowCursor:Qt::PointingHandCursor);
            update();
        }
    }
    void press(QPoint p,Qt::MouseButton b,Qt::KeyboardModifiers modifiers){
        if(b!=Qt::LeftButton&&b!=Qt::RightButton)return;
        if(down)cancelDrag();
        setFocus(Qt::MouseFocusReason);
        point(p);
        pressed=hover;start=p;initial=offset();
        markFocus(pressed,false);
        ctrl=modifiers.testFlag(Qt::ControlModifier);
        button=b==Qt::RightButton?Right:partAt(pressed,p);
        down=true;held=pan=false;
        if(!busy&&pressed>=0&&button==Body&&tiles[pressed].item.kind!="trash")hold.start(500);
    }
    void moving(QPoint p){
        point(p);
        if(!down||button==Right)return;
        if(!pan&&dragging.isEmpty()){
            if(QPoint::dotProduct(p-start,p-start)<64)return;
            hold.stop();
            if(pressed<0||busy)pan=true;
            else{
                const auto &it=tiles[pressed].item;
                if(button!=Body||it.kind=="trash"||it.note.broken){held=true;return;}
                dragging=chosen.contains(it.path)?selected():QList<Item>{it};
                for(const auto &item:std::as_const(dragging))if(item.note.broken){
                    dragging.clear();held=true;return;
                }
                preview();
                edge.start(32);
            }
        }
        if(pan){scroll->setValue(initial+start.y()-p.y());return;}
        ghost->move(mapTo(parentWidget(),p)+QPoint(14,14));
        if(drag)drag(dragging,mapToGlobal(p),false);
    }
    void endPress(){
        down=false;pressed=-1;
        edge.stop();hold.stop();
        dragging.clear();
        ghost->hide();
        target.clear();
        update();
    }
    void release(QPoint p){
        if(!down)return;
        const int i=pressed;
        const auto batch=dragging;
        endPress();
        point(p);
        if(!batch.isEmpty()){
            if(drag)drag(busy?QList<Item>{}:batch,mapToGlobal(p),!busy);
            return;
        }
        if(busy||pan||held||i!=hit(p)||!rect().contains(p))return;
        if(button==Right||button==More){
            if(menu)menu(i<0?Item{}:tiles[i].item,mapToGlobal(p));
        }else if(i>=0&&partAt(i,p)==button){
            if(button==Star){if(star)star(tiles[i].item);}
            else click(i,ctrl);
        }
    }
    bool promoted(QMouseEvent *e)const{
        return e->source()!=Qt::MouseEventNotSynthesized&&pen.isValid()&&pen.elapsed()<700;
    }
    void mousePressEvent(QMouseEvent *e)override{
        if(!promoted(e))press(e->position().toPoint(),e->button(),e->modifiers());
    }
    void mouseDoubleClickEvent(QMouseEvent *e)override{mousePressEvent(e);}
    void mouseMoveEvent(QMouseEvent *e)override{
        if(!promoted(e))moving(e->position().toPoint());
    }
    void mouseReleaseEvent(QMouseEvent *e)override{
        if(!promoted(e))release(e->position().toPoint());
    }
    void tabletEvent(QTabletEvent *e)override{
        e->accept();
        pen.start();
        const auto p=e->position().toPoint();
        if(e->type()==QEvent::TabletPress)press(p,e->button(),e->modifiers());
        else if(e->type()==QEvent::TabletRelease)release(p);
        else moving(p);
    }
    void leaveEvent(QEvent *)override{
        if(!down)here={-1,-1};
        hover=-1;update();
    }
    void wheelEvent(QWheelEvent *e)override{
        const int dy=e->pixelDelta().y()?e->pixelDelta().y():qRound(e->angleDelta().y()*.75);
        scroll->setValue(offset()-dy);
        point(e->position().toPoint());
        e->accept();
    }
    void resizeEvent(QResizeEvent *)override{arrange();}
    void hideEvent(QHideEvent *)override{
        ++generation;
        cancelDrag();
        for(auto &t:tiles){t.image={};t.pending=t.ready=false;}
    }
    void showEvent(QShowEvent *)override{accessibleItems();requestCovers();}
    void focusInEvent(QFocusEvent *e)override{
        if((e->reason()==Qt::TabFocusReason||e->reason()==Qt::BacktabFocusReason)&&!tiles.isEmpty())
            markFocus(std::max(0,focus),true);
        else update();
    }
    void focusOutEvent(QFocusEvent *)override{update();}
    bool event(QEvent *e)override{
        if(e->type()==QEvent::DevicePixelRatioChange)arrange();
        return QWidget::event(e);
    }
    int adjacent(int k)const{
        if(focus<0)return 0;
        if(k==Qt::Key_Left)return std::max(0,focus-1);
        if(k==Qt::Key_Right)return std::min(int(tiles.size())-1,focus+1);
        const auto &box=tiles[focus].box;
        const int dir=k==Qt::Key_Down?1:-1;
        int best=focus;
        for(int i=focus+dir;i>=0&&i<tiles.size();i+=dir){
            if(tiles[i].box.bottom()==box.bottom())continue;
            if(best!=focus&&tiles[best].box.bottom()!=tiles[i].box.bottom())break;
            if(best==focus||qAbs(tiles[i].box.center().x()-box.center().x())<
                            qAbs(tiles[best].box.center().x()-box.center().x()))best=i;
        }
        return best;
    }
public:
    bool busy=false,byOpened=false;
    std::function<void(Item)> activate,star,rename;
    std::function<void(QList<Item>)> remove;
    std::function<void(Item,QPoint)> menu;
    std::function<void()> selectionChanged;
    std::function<void(QList<Item>,QPoint,bool)> drag;
    explicit Canvas(QWidget *parent):QWidget(parent),ghost(new QLabel(parent)){
        setObjectName("PenDotShelf.canvas");
        setAccessibleName("书架内容");
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setAttribute(Qt::WA_TabletTracking);
        setMouseTracking(true);
        setAcceptDrops(true);
        pool.setMaxThreadCount(2);
        ghost->setAttribute(Qt::WA_TransparentForMouseEvents);
        ghost->setStyleSheet("QLabel{background:transparent;border:none;padding:0;}");
        ghost->hide();
        scroll->setAccessibleName("滚动书架");
        scroll->setSingleStep(44);
        scroll->setFocusPolicy(Qt::NoFocus);
        connect(scroll,&QScrollBar::valueChanged,this,[this]{
            hover=-1;
            accessibleItems();requestCovers();update();
        });
        hold.setSingleShot(true);
        connect(&hold,&QTimer::timeout,this,[this]{
            if(down&&pressed>=0&&!busy){held=true;choose(pressed,false);}
        });
        connect(&edge,&QTimer::timeout,this,[this]{
            if(!rect().contains(here)||dragging.isEmpty())return;
            const int step=here.y()<36?-16:here.y()>=height()-36?16:0;
            if(!step)return;
            scroll->setValue(offset()+step);
            if(drag)drag(dragging,mapToGlobal(here),false);
        });
        setColors(c);
    }
    ~Canvas()override{pool.waitForDone();}
    void setColors(Colors colors){
        c=colors;
        scroll->setStyleSheet(QStringLiteral(
            "QScrollBar:vertical{width:10px;background:transparent;margin:0;border:0;}"
            "QScrollBar::handle:vertical{background:%1;border-radius:3px;min-height:36px;margin:0 2px;}"
            "QScrollBar::handle:vertical:hover{background:%2;}"
            "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"
            "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;}")
            .arg(c.line.name(),c.sub.name()));
        update();
    }
    void showItems(QList<Item> items,bool list,bool isFlat,bool reset=false){
        source=std::move(items);rows=list;flat=isFlat;
        if(reset){
            cancelDrag();
            chosen.clear();focus=-1;
            const QSignalBlocker silent(scroll);
            scroll->setValue(0);
        }
        arrange(true);
        if(chosen.isEmpty())return;
        QHash<QString,QString> keep;
        for(const auto &t:std::as_const(tiles))if(chosen.contains(t.item.path)){
            if(!keep.contains(t.item.path)||chosen.value(t.item.path)==t.item.kind)keep[t.item.path]=t.item.kind;
        }
        chosen=std::move(keep);
        if(selectionChanged)selectionChanged();
    }
    int contentBottom()const{return tiles.isEmpty()?0:tiles.last().box.bottom()+1-offset();}
    void follow(const QList<LibraryFiles::Shift> &moves){
        QHash<QString,QString> next;
        for(auto it=chosen.cbegin();it!=chosen.cend();++it)
            next.insert(LibraryFiles::remap(it.key(),moves),it.value());
        chosen=std::move(next);
        if(focus>=0){
            auto &item=tiles[focus].item;
            item.path=LibraryFiles::remap(item.path,moves);
            if(item.kind!="folder")item.note.path=item.path;
        }
    }
    void setMulti(bool on){
        const bool changed=multi!=on;
        multi=on;
        if(!multi)chosen.clear();
        if(changed)accessibleItems();
        update();
    }
    void selectAll(){
        multi=true;
        chosen.clear();
        for(const auto &t:std::as_const(tiles))if(!t.recent()&&t.item.kind!="trash")chosen.insert(t.item.path,t.item.kind);
        update();
        if(selectionChanged)selectionChanged();
    }
    QList<Item> selected()const{
        QList<Item> out;
        for(const auto &t:tiles)if(chosen.value(t.item.path)==t.item.kind)out<<t.item;
        return out;
    }
    bool cancelDrag(){
        const bool active=!dragging.isEmpty();
        if(down)endPress();
        if(active&&drag)drag({},{},false);
        return active;
    }
    Item itemAt(QPoint global)const{
        const int i=hit(mapFromGlobal(global));
        return i>=0?tiles[i].item:Item{};
    }
    bool menuHere(){
        if(down||busy||!rect().contains(here))return false;
        const int i=hit(here);
        if(menu)menu(i<0?Item{}:tiles[i].item,mapToGlobal(here));
        return true;
    }
    void highlight(QString absolutePath){
        if(target!=absolutePath){target=std::move(absolutePath);update();}
    }
    bool key(QKeyEvent *e){
        const int k=e->key();
        if(k==Qt::Key_A&&e->modifiers()==Qt::ControlModifier&&multi){selectAll();return true;}
        if(e->modifiers()!=Qt::NoModifier||tiles.isEmpty())return false;
        if(k==Qt::Key_Left||k==Qt::Key_Right||k==Qt::Key_Up||k==Qt::Key_Down){
            setFocus(Qt::OtherFocusReason);
            markFocus(adjacent(k),true);
            const auto r=tiles[focus].box;
            if(r.bottom()+8>=offset()+height())scroll->setValue(r.bottom()+9-height());
            if(r.top()-8<offset())scroll->setValue(r.top()-8);
            return true;
        }
        if(busy)return false;
        if(k==Qt::Key_Delete&&multi&&!chosen.isEmpty()){
            if(remove)remove(selected());
            return true;
        }
        if(focus<0)return false;
        const auto it=tiles[focus].item;
        if(k==Qt::Key_Return||k==Qt::Key_Enter){
            if(!it.note.broken&&activate)activate(it);
        }else if(k==Qt::Key_F2){
            if(!it.outside&&!it.note.broken&&it.kind!="trash"&&rename)rename(it);
        }else if(k==Qt::Key_Delete){
            if(!it.outside&&remove)remove({it});
        }else return false;
        return true;
    }
    Q_INVOKABLE QStringList items()const{
        QStringList out;
        for(const auto &t:tiles)out<<t.label();
        return out;
    }
    Q_INVOKABLE QStringList picked()const{
        QStringList out;
        for(const auto &t:tiles)if(chosen.value(t.item.path)==t.item.kind)out<<t.label();
        return out;
    }
    Q_INVOKABLE QRect itemRect(QString key)const{
        const auto name=key.section(':',1);
        QRect box;
        for(const auto &t:tiles){
            if(t.item.name!=name)continue;
            if(t.label()==key){box=t.box;break;}
            if(key.startsWith("star:"))box=t.star;
            else if(key.startsWith("more:"))box=t.more;
            if(box.isValid()&&!t.recent())break;
        }
        return box.translated(0,-offset());
    }
};
} // namespace Shelf

#include "shelfview.moc"
