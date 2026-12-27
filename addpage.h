#pragma once
#include "theme.h"
#include <QDeadlineTimer>
#include <QListView>
#include <QScrollBar>

static QListView *pageList(QWidget *win){
    return qobject_cast<QListView*>(part(win,"PagePanelListView"));
}

class AddPage final:public PenButton {
    QPointer<QListView> list;
    QFrame *strip;
    QTimer layoutTimer;
    QDeadlineTimer keepBottom;
    bool dark=false;
    void paintEvent(QPaintEvent *)override{
        const bool down=isDown(),hot=down||underMouse();
        const QColor ink=hot?(dark?0xececec:0x1b1b1b):(dark?0xb4b8be:0x4e545c);
        const QColor edge=hot?(dark?(down?0x686e77:0x787f88):0x8a9099):(dark?0x565c64:0xb8bdc6);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(edge,1,down?Qt::SolidLine:Qt::DashLine));
        if(hot)p.setBrush(QColor(down?(dark?0x22262a:0xd9dce1):(dark?0x363b40:0xe6e8eb)));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),6,6);
        QFont f("Microsoft YaHei UI");f.setPixelSize(13);
        p.setFont(f);p.setPen(ink);
        const int x=(width()-22-p.fontMetrics().horizontalAdvance(text()))/2;
        const auto plus=R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <line x1="12" y1="5" x2="12" y2="19" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
  <line x1="5" y1="12" x2="19" y2="12" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
</svg>)svg";
        p.drawPixmap(x,12,tintedSvg(plus,ink,{16,16},devicePixelRatioF()));
        p.drawText(rect().adjusted(x+22,0,0,0),Qt::AlignLeft|Qt::AlignVCenter,text());
    }
    void place(){
        auto *m=list?list->model():nullptr;
        const int n=m?m->rowCount():0;
        if(!n || !list->isVisible() || list->selectionMode()==QListView::NoSelection || list->property("pdFavourites").toBool()){
            hide();strip->hide();return;
        }
        const bool night=list->styleSheet().contains("#2a2e32",Qt::CaseInsensitive);
        if(strip->styleSheet().isEmpty() || dark!=night){
            dark=night;
            strip->setStyleSheet(dark?"background:#2a2e32;border-top:1px solid #3e4349;":
                                       "background:#f5f5f5;border-top:1px solid #d9dce1;");
            update();
        }
        auto thumb=[&](int i){
            const auto index=m->index(i,0);
            const QRect cell=list->visualRect(index);
            const int w=list->sizeHintForIndex(index).width()-16;
            return QRect(cell.x()+(cell.width()-w)/2,cell.y(),w,cell.height());
        };
        QRect span=thumb(0),last=list->visualRect(m->index(n-1,0));
        if(span.isEmpty() || last.isEmpty())return;
        if(n>1){
            span|=thumb(1);
            last|=list->visualRect(m->index(n-2,0));
        }
        // Measure at the top of the full panel, even when the strip has shortened a scrolled list.
        const QPoint origin=list->viewport()->mapTo(parentWidget(),QPoint());
        const int offset=list->verticalScrollMode()==QListView::ScrollPerPixel?list->verticalScrollBar()->value():qMax(0,-span.top());
        const int y=origin.y()+last.bottom()+5+offset;
        const bool pinned=y+40+12>parentWidget()->height();
        if(strip->isVisible()!=pinned){
            strip->setVisible(pinned);
            parentWidget()->layout()->activate();
            raise();
        }
        setGeometry(origin.x()+span.x(),pinned?strip->y()+11:y,span.width(),40);
        if(isHidden()){show();raise();}
    }
    void schedule(){layoutTimer.start();}
    void scrollChanged(){
        // PagePanel scrolls back to the current page on delayed timers. Correct it before the next paint.
        if(list && !keepBottom.hasExpired() && !list->property("pdFavourites").toBool()){
            auto *bar=list->verticalScrollBar();
            if(bar->value()!=bar->maximum())bar->setValue(bar->maximum());
        }
        schedule();
    }
    bool eventFilter(QObject *o,QEvent *e)override{
        const auto t=e->type();
        if(o==list && t==QEvent::DynamicPropertyChange &&
           static_cast<QDynamicPropertyChangeEvent*>(e)->propertyName()=="pdFavourites"){keepBottom={};schedule();}
        if(o!=parentWidget() && (t==QEvent::Wheel || t==QEvent::MouseButtonPress || t==QEvent::MouseButtonDblClick ||
           t==QEvent::TabletPress || t==QEvent::TouchBegin || t==QEvent::KeyPress))keepBottom={};
        // A deferred thumbnail resize can leave both the viewport and its scroll range unchanged.
        if(t==QEvent::LayoutRequest || t==QEvent::Resize || t==QEvent::Show || t==QEvent::Hide || t==QEvent::StyleChange ||
           (t==QEvent::Paint && list && o==list->viewport()))schedule();
        return false;
    }
    explicit AddPage(QListView *v):PenButton("加一页",v->parentWidget()),list(v),strip(new QFrame(parentWidget())){
        setObjectName("PenDotAddPage");setFocusPolicy(Qt::NoFocus);setAttribute(Qt::WA_Hover);hide();
        strip->setFixedHeight(63);strip->hide();parentWidget()->layout()->addWidget(strip);
        layoutTimer.setSingleShot(true);
        connect(&layoutTimer,&QTimer::timeout,this,&AddPage::place);
        connect(parentWidget(),SIGNAL(selectModeChanged(bool)),&layoutTimer,SLOT(start()));
        parentWidget()->installEventFilter(this);v->installEventFilter(this);v->viewport()->installEventFilter(this);
        if(auto *m=v->model()){
            connect(m,&QAbstractItemModel::modelReset,this,[this]{keepBottom={};schedule();});
            connect(m,&QAbstractItemModel::rowsInserted,this,&AddPage::schedule);
            connect(m,&QAbstractItemModel::rowsRemoved,this,&AddPage::schedule);
            connect(m,&QAbstractItemModel::layoutChanged,this,&AddPage::schedule);
        }
        auto *bar=v->verticalScrollBar();
        bar->installEventFilter(this);
        connect(bar,&QScrollBar::valueChanged,this,&AddPage::scrollChanged);
        connect(bar,&QScrollBar::rangeChanged,this,&AddPage::scrollChanged);
        connect(this,&QPushButton::clicked,this,[this]{
            QMetaObject::invokeMethod(window(),"addPageToDocument",Qt::DirectConnection);
            keepBottom.setRemainingTime(400,Qt::PreciseTimer);
            scrollChanged();
        });
        schedule();
    }
public:
    static void install(QWidget *win){
        auto *v=pageList(win);
        if(v && v->parentWidget()->layout() && !win->findChild<QPushButton*>("PenDotAddPage"))new AddPage(v);
    }
};
