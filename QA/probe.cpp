// Script-driven probe for PenDot. Loaded beside snpendot in a renamed SpeedyNote copy.
#include <QStyleHints>
#include <QtWidgets>
#include <QGenericPlugin>
#include <QtGui/qpa/qwindowsysteminterface.h>
#include <windows.h>
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type t, int k, Qt::KeyboardModifiers mods, const QString &text, bool autorep, ushort count);

static POINT fake={-1,-1};
static BOOL WINAPI getPos(LPPOINT p){if(fake.x==-1)return FALSE;*p=fake;return TRUE;}
static BOOL WINAPI setPos(int x,int y){fake={x,y};return TRUE;}
// Windows answers WindowFromPoint only on the desktop the user sees, and Qt loses WS_VISIBLE in full screen on any other. Same rules here: front to back, skipping what lets clicks through.
static BOOL WINAPI isVisible(HWND h){auto *w=QWidget::find(WId(h));return w?w->isVisible():bool(GetWindowLongW(h,GWL_STYLE)&WS_VISIBLE);}
static HWND WINAPI windowAt(POINT p){
    struct Find{POINT p;HWND hit;} f{p,nullptr};
    EnumWindows([](HWND h,LPARAM a)->BOOL{auto *f=reinterpret_cast<Find*>(a);RECT r;
        if(!isVisible(h)||IsIconic(h)||(GetWindowLongW(h,GWL_EXSTYLE)&WS_EX_TRANSPARENT)||!GetWindowRect(h,&r)||!PtInRect(&r,f->p))return TRUE;
        f->hit=h;return FALSE;},LPARAM(&f));
    return f.hit;}
static int patchImport(const wchar_t *mod,const char *name,void *fn){
    auto *b=reinterpret_cast<BYTE*>(GetModuleHandleW(mod));if(!b)return -1;
    auto *nt=reinterpret_cast<IMAGE_NT_HEADERS*>(b+reinterpret_cast<IMAGE_DOS_HEADER*>(b)->e_lfanew);
    auto d=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];int n=0;
    for(auto *i=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b+d.VirtualAddress);i->Name;++i){
        auto *o=reinterpret_cast<IMAGE_THUNK_DATA*>(b+i->OriginalFirstThunk);auto *t=reinterpret_cast<IMAGE_THUNK_DATA*>(b+i->FirstThunk);
        for(;o->u1.AddressOfData;++o,++t){
            if(IMAGE_SNAP_BY_ORDINAL(o->u1.Ordinal))continue;
            if(strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b+o->u1.AddressOfData)->Name,name))continue;
            DWORD old;VirtualProtect(&t->u1.Function,8,PAGE_READWRITE,&old);t->u1.Function=reinterpret_cast<ULONGLONG>(fn);VirtualProtect(&t->u1.Function,8,old,&old);++n;
        }
    }
    return n;
}
// A Windows Ink pen, as Windows itself reports it: pointer messages with our own pen behind the id.
constexpr UINT32 PTR=0x7a1;
static POINTER_PEN_INFO ptr={};
static BOOL WINAPI ptrType(UINT32 id,POINTER_INPUT_TYPE *t){if(id!=PTR)return GetPointerType(id,t);*t=PT_PEN;return TRUE;}
static BOOL WINAPI ptrInfo(UINT32 id,POINTER_PEN_INFO *p){if(id!=PTR)return GetPointerPenInfo(id,p);*p=ptr;return TRUE;}
static BOOL WINAPI ptrRects(HANDLE,RECT *a,RECT *b){*a=*b={0,0,10000,10000};return TRUE;}
// Windows answers at once when the mouse is not over the window yet: the pen's message comes before its cursor.
static BOOL WINAPI trackMouse(LPTRACKMOUSEEVENT t){
    RECT r;if((t->dwFlags&TME_LEAVE)&&GetWindowRect(t->hwndTrack,&r)&&!PtInRect(&r,fake))PostMessageW(t->hwndTrack,WM_MOUSELEAVE,0,0);
    return TRUE;}
#include "../native.h"
#include "shelfprobe.h"
class Probe final:public QObject{
    Q_OBJECT
    QString dir=qEnvironmentVariable("QA_DIR");
    QStringList lines;int at=0;int gap=90;
    QHash<QWidget*,QPointF> pans;
    QPointer<QWidget> view;
    QPointingDevice *pen;
    bool penCursor=true,penMouse=true;int startTries=0;
    void log(const QString &s){QFile f(dir+"/log.txt");if(f.open(QIODevice::Append))f.write((s+"\n").toUtf8());}
    QPointer<QWidget> chosen;
    static QList<QWidget*> windows(){   // notebook windows, left to right
        QList<QWidget*> l;for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow")&&w->isVisible())l<<w;
        std::sort(l.begin(),l.end(),[](QWidget*a,QWidget*b){return a->x()!=b->x()?a->x()<b->x():a<b;});return l;
    }
    static QStringList tabs(QWidget *w){
        QStringList t;for(auto *b:w->findChildren<QTabBar*>())if(b->inherits("TabBar"))for(int i=0;i<b->count();++i)t<<(i==b->currentIndex()?"*":"")+b->tabText(i);return t;
    }
    QWidget *main(){
        QWidget *r=nullptr;
        if(chosen&&chosen->isVisible())return chosen;
        for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow")&&w->isVisible()){r=w;if(w==QApplication::activeWindow())break;}
        return r;
    }
    QList<QWidget*> views(){
        QList<QWidget*> l;auto *m=main();if(!m)return l;
        for(auto *w:m->findChildren<QWidget*>())if(w->inherits("DocumentViewport")&&w->isVisible())l<<w;
        std::sort(l.begin(),l.end(),[](QWidget*a,QWidget*b){return a->mapToGlobal(QPoint()).x()<b->mapToGlobal(QPoint()).x();});
        return l;
    }
    QWidget *cur(){if(view&&view->isVisible())return view;auto l=views();return l.isEmpty()?nullptr:l[0];}
    double camera(QWidget *v,QPointF &pan){
        connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(moved(QPointF)),Qt::UniqueConnection);
        QMetaObject::invokeMethod(v,"scrollBy",Qt::DirectConnection,Q_ARG(QPointF,QPointF()),Q_ARG(bool,false));
        pan=pans.value(v);QPointF c;
        QMetaObject::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,c));
        return v->width()*.5/(c.x()-pan.x());
    }
    // t:NAME tab, w:x,y fractions of the main window, W:x,y its pixels, d:x,y document, v:x,y view pixels, f:x,y view fractions, s:x,y fractions of an overlay window
    QPointF place(const QString &t,QWidget *&w){
        if(t[0]=='t'){
            w=main();for(auto *b:w->findChildren<QTabBar*>())if(b->inherits("TabBar")&&b->isVisible())for(int i=0;i<b->count();++i)
                if(b->tabText(i).endsWith(t.mid(2)))return b->mapTo(w,b->tabRect(i).center()-QPoint(b->tabRect(i).width()/5,0));
            log("  ERR no tab "+t);return {};
        }
        if(t[0]=='n'){   // n: the note's name in the top bar
            w=main();for(auto *b:w->findChildren<QPushButton*>())if(b->isVisible()&&b->parentWidget()->inherits("NavigationBar")&&!b->text().isEmpty())return b->mapTo(w,b->rect().center());
            log("  ERR no name");return {};
        }
        auto n=t.mid(2).split(',');
        if(n.size()<2){log("  ERR bad place "+t);w=nullptr;return {};}QPointF p(n[0].toDouble(),n[1].toDouble());
        if(t[0]=='w'||t[0]=='W'){w=main();return t[0]=='W'?p:QPointF(p.x()*w->width(),p.y()*w->height());}
        if(t[0]=='G'){w=main();return w->mapFromGlobal(p);}   // a place on the screen
        QWidget *a=QApplication::activeWindow();
        if(t[0]=='s'){w=a;return QPointF(p.x()*w->width(),p.y()*w->height());}
        auto *v=cur();w=v;if(!v)return {};
        if(t[0]=='f')p=QPointF(p.x()*v->width(),p.y()*v->height());
        else if(t[0]!='v'){QPointF pan;double z=camera(v,pan);p=(p-pan)*z;}
        // the overlay is on top, so Windows would deliver the pen to it
        if(a&&a->objectName().startsWith("PenDot")&&a->isWindow()&&a!=v->window()){w=a;p=a->mapFromGlobal(v->mapToGlobal(p));}
        return p;
    }
    void raw(QWidget *w,QPointF p,int phase,bool isPen,Qt::MouseButton b=Qt::LeftButton){ // 0 move/hover 1 down 2 up 3 drag
        auto *top=w->window();auto *h=top->windowHandle();if(!h){log("ERR no handle");return;}
        const double R=h->devicePixelRatio();const QPointF g=w->mapToGlobal(p)*R,l=g-top->mapToGlobal(QPointF())*R;
        if(!isPen||penCursor)fake={qRound(g.x()),qRound(g.y())};
        const Qt::MouseButtons held=(phase==1||phase==3)?Qt::MouseButtons(b):Qt::NoButton;
        const auto type=phase==1?QEvent::MouseButtonPress:phase==2?QEvent::MouseButtonRelease:QEvent::MouseMove;
        const auto mb=(phase==1||phase==2)?b:Qt::NoButton;
        if(isPen){
            QWindowSystemInterface::handleTabletEvent(h,GetTickCount64(),pen,l,g,held,held?0.6:0,0,0,0,0,0,Qt::NoModifier);QWindowSystemInterface::flushWindowSystemEvents();
            if(!penMouse)return;
            if(!w->isVisible()&&phase==2){ // Windows sends the promoted mouse-up to whatever is below
                auto *m=main();if(!m)return;h=m->windowHandle();const QPointF ll=g-m->mapToGlobal(QPointF())*R;
                QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(h,GetTickCount64(),ll,g,held,mb,type,Qt::NoModifier,Qt::MouseEventSynthesizedBySystem);return;
            }
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(h,GetTickCount64(),l,g,held,mb,type,Qt::NoModifier,Qt::MouseEventSynthesizedBySystem);
        }else QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(h,GetTickCount64(),l,g,held,mb,type,Qt::NoModifier,Qt::MouseEventNotSynthesized);
    }
    void state(){
        QStringList s;auto *m=main();auto *a=QApplication::activeWindow();
        s<<"active="+(a?QString(a->metaObject()->className())+"/"+a->objectName():QString("-"));
        if(auto *pop=QApplication::activePopupWidget())s<<"popup="+pop->objectName();
        if(auto *mo=QApplication::activeModalWidget())s<<"modal="+QString(mo->metaObject()->className());
        if(!m){log("  state "+s.join(" ")+" no main");return;}
        for(auto *b:m->findChildren<QAbstractButton*>())if(b->inherits("ToolButton")&&b->isVisible()&&b->isChecked())s<<"btn["+b->toolTip()+"]";
        for(auto *w:m->findChildren<QWidget*>())if(w->inherits("ColorPresetButton")&&w->property("selected").toBool()&&QString(w->parentWidget()->metaObject()->className())=="PenSubToolbar")s<<"pen="+w->property("color").value<QColor>().name();
        int i=0;for(auto *v:views()){
            bool sel=false;for(auto *x:m->actions())if(x->objectName()=="object.bring_front")sel=x->isEnabled();
            QPointF pan;double z=camera(v,pan);
            s<<QString("v%1%2(tool=%3 uni=%4 %5x%6 pan=%7,%8 z=%9 cur=%10%11)").arg(i++).arg(v==cur()?"*":"").arg(v->property("pdTool").toString()).arg(v->property("pdUnified").toInt()).arg(v->width()).arg(v->height()).arg(pan.x(),0,'f',1).arg(pan.y(),0,'f',1).arg(z,0,'f',3).arg(int(v->cursor().shape())).arg(v->hasFocus()?" focus":"");
            if(v==cur())s<<"obj="+QString::number(sel);
        }
        {auto l=views();if(l.size()==2)s<<QString("active=")+(l[0]->parentWidget()->styleSheet().contains("solid transparent")?"R":"L");}
        for(auto *d:m->findChildren<QWidget*>("PenDotDrop"))if(d->isVisible())s<<"drop";
        if(auto *cb=m->findChild<QCheckBox*>("PenDotInclude"))s<<"include="+QString::number(cb->isChecked())+(cb->isVisible()?"":"(hidden)");
        if(auto *b=m->findChild<QAbstractButton*>("PenDotShape"))s<<"shape="+QString::number(b->isChecked())+(b->isVisible()?"":"(hidden)");
        for(auto *w:QApplication::allWidgets())if(w->objectName()=="PenDotShapeBar"&&w->isVisible()&&(w->window()==m||w->window()->parentWidget()==m)){
            const auto o=w->mapTo(m,QPoint());s<<QString("bar=%1,%2,%3x%4").arg(o.x()).arg(o.y()).arg(w->width()).arg(w->height());}
        if(auto *l=m->findChild<QLabel*>("PenDotMessage");l&&l->isVisible())s<<"toast="+l->text();
        for(auto *w:QApplication::topLevelWidgets())if(w->inherits("QTipLabel")&&w->isVisible())s<<"tip="+static_cast<QLabel*>(w)->text();
        for(auto *b:m->findChildren<QTabBar*>())if(b->inherits("TabBar")&&b->count()){QStringList t;for(int k=0;k<b->count();k++)t<<(k==b->currentIndex()?"*":"")+b->tabText(k);s<<"tabs["+t.join("|")+"]";}
        for(auto *o:QApplication::topLevelWidgets())if(o->isVisible()&&o!=m&&!o->inherits("QTipLabel"))s<<"top="+QString(o->metaObject()->className())+"/"+o->objectName()+QString("@%1,%2 %3x%4").arg(o->x()).arg(o->y()).arg(o->width()).arg(o->height());
        s<<QString("win=%1,%2 %3x%4%5%6%7").arg(m->x()).arg(m->y()).arg(m->width()).arg(m->height()).arg(m->isMaximized()?" max":"").arg(m->isFullScreen()?" full":"").arg(m->isMinimized()?" min":"");
        log("  state "+s.join(" "));
    }
    static void copyDir(const QString &a,const QString &b){
        QDir().mkpath(b);for(auto i:QDir(a).entryInfoList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden)){
            if(i.isDir())copyDir(i.filePath(),b+"/"+i.fileName());else QFile::copy(i.filePath(),b+"/"+i.fileName());}
    }
    int run(const QString &line){
        if(line[0]=='@'){static ShelfProbe shelf{[this](QString s){log(s);},[this](QWidget *w,QPointF p,int phase,bool isPen,Qt::MouseButton b){raw(w,p,phase,isPen,b);},dir};return shelf.run(line);}
        auto a=line.split(' ',Qt::SkipEmptyParts);const QString c=a.takeFirst();auto *m=main();
        if(c=="wait")return a[0].toInt();
        if(c=="gap"){gap=a[0].toInt();return 1;}
        if(c=="state"){state();return 1;}
        if(c=="note"){return 1;}
        if(c=="windows"){   // every notebook window: place, tabs, tool, pen colour
            for(auto *w:windows()){
                QString s=QString("  win %1,%2 %3x%4%5%6 tabs[%7]").arg(w->x()).arg(w->y()).arg(w->width()).arg(w->height()).arg(w->isMaximized()?" max":"").arg(w->isFullScreen()?" full":"").arg(tabs(w).join("|"));
                for(auto *b:w->findChildren<QAbstractButton*>())if(b->inherits("ToolButton")&&b->isVisible()&&b->isChecked())s+=" btn["+b->toolTip()+"]";
                for(auto *b:w->findChildren<QWidget*>())if(b->inherits("ColorPresetButton")&&b->property("selected").toBool()&&QString(b->parentWidget()->metaObject()->className())=="PenSubToolbar")s+=" pen="+b->property("color").value<QColor>().name();
                for(auto *b:w->findChildren<QAbstractButton*>("PenDotMerge"))if(b->isVisible())s+=" merge";
                log(s+(w==QApplication::activeWindow()?" active":""));}
            for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow")&&!w->isVisible())log("  hidden tabs["+tabs(w).join("|")+"]");
            for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher"))log(QString("  launcher visible=%1").arg(w->isVisible()));
            {const QRect g=QGuiApplication::primaryScreen()->availableGeometry();log(QString("  screen %1,%2 %3x%4").arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()));}
            return 1;}
        if(c=="pick"||c=="shelfback"){   // what a click on the shelf does
            QWidget *la=nullptr;for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher"))la=w;if(!la){log("  ERR no shelf");return gap;}
            const QString f=c=="pick"?dir+"/"+a[0]+".snb":QString();
            QTimer::singleShot(0,la,[la,f]{if(f.isEmpty())QMetaObject::invokeMethod(la,"returnToMainWindowRequested",Qt::DirectConnection);else QMetaObject::invokeMethod(la,"notebookSelected",Qt::DirectConnection,Q_ARG(QString,f));});return 1000;}
        if(c=="readonly"){SetFileAttributesW((LPCWSTR)QDir::toNativeSeparators(dir+"/"+a[0]+".snb/document.json").utf16(),a[1]=="1"?FILE_ATTRIBUTE_READONLY:FILE_ATTRIBUTE_NORMAL);return 1;}
        if(c=="failopen"||c=="vanish"){   // the note's folder is missing when it is opened in the next new window: for that one attempt, or for good
            struct Missing:QObject{QString from,to;QSet<QObject*> old;bool once;int state=0;
                bool eventFilter(QObject *o,QEvent *e)override{
                    if(state==0&&o->inherits("MainWindow")&&!old.contains(o)){state=1;QDir().rename(from,to);}
                    else if(state==1&&e->type()==QEvent::Show&&o->inherits("QMessageBox")){state=once?2:1;if(once)QDir().rename(to,from);QTimer::singleShot(150,o,[o]{static_cast<QDialog*>(o)->reject();});}
                    return false;}};
            auto *f=new Missing;f->setParent(qApp);f->from=dir+"/"+a[0]+".snb";f->to=f->from+".gone";f->once=c=="failopen";
            for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow"))f->old<<w;
            qApp->installEventFilter(f);return 1;}
        if(c=="title"){   // the real Windows move loop (as after Alt+Space, M) with the pointer going from the title bar to a place on the screen
            // "title G:x,y esc" gives up, "size" drags an edge, "nudge" starts 10 px beside that place. There is no real mouse here: arrow keys keep the loop going.
            const auto n=a[0].mid(2).split(',');const double k=m->devicePixelRatio();const HWND h=HWND(m->winId());const QString how=a.value(1);
            const QPoint to(n[0].toInt(),n[1].toInt()),from=how=="nudge"?to-QPoint(10,0):m->mapToGlobal(QPoint(300,-15));
            static const auto at=[](QPoint p,double k){fake={qRound(p.x()*k),qRound(p.y()*k)};};static const auto left=[](HWND h){for(int i=0;i<4;++i){PostMessageW(h,WM_KEYDOWN,VK_LEFT,0x014B0001);PostMessageW(h,WM_KEYUP,VK_LEFT,LPARAM(0xC14B0001));}};
            static int moving;static HHOOK hook;moving=0;
            hook=SetWindowsHookExW(WH_CALLWNDPROC,[](int c,WPARAM w,LPARAM l)->LRESULT{if(c>=0&&reinterpret_cast<CWPSTRUCT*>(l)->message==WM_MOVING)++moving;return CallNextHookEx(hook,c,w,l);},nullptr,GetCurrentThreadId());
            at(from,k);PostMessageW(h,WM_SYSCOMMAND,how=="size"?SC_SIZE:SC_MOVE,0);left(h);
            QTimer::singleShot(120,this,[h,to,k]{at(to,k);left(h);});
            QTimer::singleShot(250,this,[this,h,how]{UnhookWindowsHookEx(hook);if(moving<1&&how!="size")log("  ERR the window did not move");left(h);PostMessageW(h,WM_KEYDOWN,how=="esc"?VK_ESCAPE:VK_RETURN,1);});
            return gap*8;}
        if(c=="cover"){   // another program's window in front
            auto *w=new QWidget(nullptr,Qt::Window);w->setObjectName("QACover");w->setStyleSheet("background:#f3efe6");w->setGeometry(a[0].toInt(),a[1].toInt(),a[2].toInt(),a[3].toInt());w->show();w->raise();return gap*4;}
        if(c=="screen"){   // everything on the screen, the drag picture on top
            const QRect g=QGuiApplication::primaryScreen()->geometry();QPixmap out(g.size()*1.5);out.setDevicePixelRatio(1.5);out.fill(QColor(0x5b6b7c));QPainter q(&out);
            auto put=[&](QWidget *w){QPixmap one(w->size()*1.5);one.setDevicePixelRatio(1.5);one.fill(Qt::transparent);w->render(&one,QPoint(),QRegion(),QWidget::DrawChildren);q.drawPixmap(w->geometry().topLeft()-g.topLeft(),one);};
            QWidget *front=QApplication::activeWindow();
            for(auto *w:QApplication::topLevelWidgets())if(w->isVisible()&&w!=front&&w->inherits("MainWindow"))put(w);
            for(auto *w:QApplication::topLevelWidgets())if(w->isVisible()&&w->objectName()=="QACover")put(w);
            if(front&&front->objectName()!="QACover")put(front);
            for(auto *w:QApplication::allWidgets())if(w->isVisible()&&w->objectName()=="PenDotDrop"){QElapsedTimer t;t.start();QImage i(w->size()*1.5,QImage::Format_ARGB32_Premultiplied);i.setDevicePixelRatio(1.5);i.fill(Qt::transparent);w->render(&i,QPoint(),QRegion(),QWidget::DrawChildren);log(QString("  drag picture %1 ms").arg(t.nsecsElapsed()/1e6,0,'f',1));put(w);}
            out.save(dir+"/"+a[0]+".png");return gap;}
        if(c=="nonative"){QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);return 1;}
        if(c=="dialogtext"){auto *d=QApplication::activeModalWidget();auto *l=d?d->findChild<QLineEdit*>("fileNameEdit"):nullptr;if(l)l->setText(dir+"/"+a[0]);else log("  ERR no file dialog");return gap;}
        // Colours and the solid/dashed switch are inside the pen in use, folded away until its icon is pressed.
        static bool unfolding=false;
        if(c=="pencolor"||(c=="click"&&(a[0]=="虚线"||a[0]=="实线")))if(auto *dash=m->findChild<QCheckBox*>("PenDotDash");dash&&!dash->isVisible()&&!unfolding)
            for(auto *b:m->findChildren<QAbstractButton*>())if(b->inherits("ToolButton")&&b->isChecked()&&(b->toolTip().endsWith("(B)")||b->toolTip().endsWith("(M)"))){
                b->click();QTimer::singleShot(250,b,[this,line]{unfolding=true;run(line);unfolding=false;});return gap+300;}
        if(c=="pencolor"){   // the n-th colour button of the pen, left to right
            QList<QWidget*> l;for(auto *b:m->findChildren<QWidget*>())if(b->inherits("ColorPresetButton")&&b->isVisible()&&QString(b->parentWidget()->metaObject()->className())=="PenSubToolbar")l<<b;
            std::sort(l.begin(),l.end(),[](QWidget*a,QWidget*b){return a->x()<b->x();});
            if(auto *b=l.value(a[0].toInt())){const QPointF p=QRectF(b->rect()).center();raw(b,p,0,false);raw(b,p,1,false);raw(b,p,2,false);}else log("  ERR no colour");return gap;}
        if(c=="use"){   // work in the window that has this tab, "-" for the active one
            chosen=nullptr;if(a[0]=="-")return 1;
            for(auto *w:windows())for(auto &t:tabs(w))if(t.endsWith(a[0]))chosen=w;
            if(!chosen)log("  ERR no window with "+a[0]);else{chosen->activateWindow();}return gap;}
        if(c=="pencursor"){penCursor=a[0].toInt();return 1;}
        if(c=="penmouse"){penMouse=a[0].toInt();return 1;}
        if(c=="cursor"){fake={a[0].toInt(),a[1].toInt()};return 1;}
        if(c=="fire"){QAction *x=nullptr;if(m)for(auto *t:m->actions())if(t->objectName()==a[0])x=t;
            if(!x)log("  ERR no action");else if(!x->isEnabled())log("  disabled");else QTimer::singleShot(0,x,&QAction::trigger);return gap;}
        if(c=="key"){ // key F7 cs [auto]
            QKeySequence ks(a[0]);int k=ks[0].key();Qt::KeyboardModifiers mo;const QString f=a.value(1);
            if(f.contains('c'))mo|=Qt::ControlModifier;if(f.contains('s'))mo|=Qt::ShiftModifier;if(f.contains('a'))mo|=Qt::AltModifier;
            QWidget *t=QApplication::activePopupWidget();if(!t)t=QApplication::activeWindow();if(!t){log("  ERR no active window");return gap;}
            QWindow *h=t->windowHandle();QPointer<QWindow> keep(h);
            // tablet driver: Ctrl, Shift, then the key
            qt_handleKeyEvent(h,QEvent::KeyPress,k,mo,QString(),a.contains("auto"),1);
            if(keep)qt_handleKeyEvent(keep,QEvent::KeyRelease,k,mo,QString(),false,1);
            return gap;}
        if(c=="pen"||c=="mouse"||c=="right"||c=="penright"){ // tap | path; pen d:1,2 d:3,4 ...
            const bool isPen=c.startsWith("pen");const auto b=c.contains("right")?Qt::RightButton:Qt::LeftButton;
            QWidget *w=nullptr;QList<QPointF> p;for(auto &t:a)p<<place(t,w);if(!w){log("  ERR no target");return gap;}
            QPointer<QWidget> keep(w);
            raw(w,p[0],0,isPen,b);raw(w,p[0],1,isPen,b);
            for(int i=1;i<p.size()&&keep;++i)for(int s=1;s<=6&&keep;++s)raw(w,p[i-1]+(p[i]-p[i-1])*(s/6.),3,isPen,b);
            if(keep)raw(w,p.last(),2,isPen,b);
            return gap;}
        if(c=="hover"||c=="penhover"||c=="pendown"||c=="penup"||c=="pendrag"||c=="mdown"||c=="mup"||c=="mdrag"){
            QWidget *w=nullptr;auto p=place(a[0],w);if(!w){log("  ERR");return gap;}
            raw(w,p,c.endsWith("down")?1:c.endsWith("up")?2:c.endsWith("drag")?3:0,c.startsWith("pen"));return gap;}
        if(c=="pendraw"||c=="mdraw"){ // a path without lifting at its end
            QWidget *w=nullptr;QList<QPointF> p;for(auto &t:a)p<<place(t,w);if(!w){log("  ERR no target");return gap;}
            const bool isPen=c.startsWith("pen");
            raw(w,p[0],0,isPen);raw(w,p[0],1,isPen);
            for(int i=1;i<p.size();++i)for(int s=1;s<=4;++s)raw(w,p[i-1]+(p[i]-p[i-1])*(s/4.),3,isPen);
            return gap;}
        if(c=="hit"){ // a button by its object name
            for(auto *x:QApplication::allWidgets())if(auto *b=qobject_cast<QAbstractButton*>(x);b&&b->objectName()==a[0]&&(!m||b->window()==m||b->window()->parentWidget()==m)){
                if(!b->isVisible())log("  ERR hidden "+a[0]);else b->click();return gap;}
            log("  ERR no "+a[0]);return gap;}
        if(c=="rect"||c=="penrect"){ // loop around doc box x y w h
            double x=a[0].toDouble(),y=a[1].toDouble(),w=a[2].toDouble(),h=a[3].toDouble();
            auto t=[](double x,double y){return QString("d:%1,%2").arg(x).arg(y);};
            return run((c=="rect"?"mouse ":"pen ")+QStringList{t(x,y),t(x+w,y),t(x+w,y+h),t(x,y+h),t(x,y+4)}.join(' '));}
        if(c=="menu"||c=="menuclick"){
            QMenu *q=nullptr;for(auto *w:QApplication::topLevelWidgets())if(w->objectName().startsWith("PenDot")&&w->isVisible()&&w->inherits("QMenu"))q=qobject_cast<QMenu*>(w);
            if(!q){log("  FAIL no menu");return gap;}
            if(a.isEmpty()){QStringList s;for(auto *x:q->actions())if(!x->isSeparator())s<<x->text()+(x->isEnabled()?"":"(off)");log(QString("  menu @%1,%2 ").arg(q->x()).arg(q->y())+s.join(" "));return 1;}
            for(auto *x:q->actions())if(x->objectName()=="pd."+a[0]){
                if(!x->isEnabled()){log("  FAIL disabled "+a[0]);q->close();return gap;}
                if(c=="menu")x->trigger();
                else{auto p=QPointF(q->actionGeometry(x).center());QPointer<QWidget> k(q);raw(q,p,0,true);raw(q,p,1,true);if(k)raw(q,p,2,true);}
                return gap;}
            log("  FAIL no item "+a[0]);q->close();return gap;}
        if(c=="menuclose"){if(auto *p=QApplication::activePopupWidget())p->close();return gap;}
        if(c=="include"){auto *cb=m->findChild<QCheckBox*>("PenDotInclude");if(!cb)log("  FAIL no switch");else if(cb->isChecked()!=(a[0]=="1"))cb->click();return gap;}
        if(c=="view"){auto l=views();view=a[0]=="-"?nullptr:l.value(a[0].toInt());return 1;}
        if(c=="focus"){if(cur())cur()->setFocus();return gap;}
        if(c=="wheel"){auto *w=cur();const QPointF p=QRectF(w->rect()).center();QWheelEvent e(p,w->mapToGlobal(p),QPoint(),QPoint(0,a[0].toInt()),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(w,&e);return gap;}
        if(c=="page"){QMetaObject::invokeMethod(cur(),"scrollToPage",Qt::DirectConnection,Q_ARG(int,a[0].toInt()));return gap*3;}
        if(c=="tab"){for(auto *b:m->findChildren<QTabBar*>())if(b->inherits("TabBar"))for(int i=0;i<b->count();i++)if(b->tabText(i).endsWith(a[0]))b->setCurrentIndex(i);return gap*3;}
        if(c=="closetab"){for(auto *b:m->findChildren<QTabBar*>())if(b->inherits("TabBar"))for(int i=0;i<b->count();i++)if(b->tabText(i).endsWith(a[0])){QMetaObject::invokeMethod(b,"tabCloseRequested",Qt::DirectConnection,Q_ARG(int,i));return gap*4;}log("  ERR no tab "+a[0]);return gap;}
        if(c=="split"){for(auto *b:m->findChildren<QTabBar*>())if(b->inherits("TabBar"))for(int i=0;i<b->count();i++)if(b->tabText(i).endsWith(a[0])){QMetaObject::invokeMethod(b,"splitRequested",Qt::DirectConnection,Q_ARG(int,i));return gap*4;}return gap;}
        if(c=="ratio"){for(auto *b:m->findChildren<QSplitter*>())if(b->count()==2&&qobject_cast<QStackedWidget*>(b->widget(1))){int n=b->width();b->setSizes({int(n*a[0].toDouble()),n-int(n*a[0].toDouble())});QMetaObject::invokeMethod(b,"splitterMoved",Qt::DirectConnection,Q_ARG(int,1),Q_ARG(int,1));}return gap*3;}
        if(c=="open"){QProcess::startDetached(QCoreApplication::applicationFilePath(),{dir+"/"+a[0]});return 1500;}
        if(c=="win"){m->showNormal();m->setGeometry(a[0].toInt(),a[1].toInt(),a[2].toInt(),a[3].toInt());return gap*4;}
        if(c=="max"){m->showMaximized();return gap*4;} if(c=="min"){m->showMinimized();return gap*4;}
        if(c=="normal"){m->showNormal();return gap*4;} if(c=="activate"&&m){m->activateWindow();return gap;}
        if(c=="hide"){if(m)m->hide();return gap;} if(c=="show"){for(auto *w:QApplication::topLevelWidgets()){if(w->inherits("MainWindow")){w->show();w->activateWindow();}else if(w->inherits("Launcher"))w->hide();}return gap*4;}
        if(c=="clip"){QImage i(a[0].toInt(),a[1].toInt(),QImage::Format_RGB32);i.fill(QColor(a[2]));QGuiApplication::clipboard()->setImage(i);return gap;}
        if(c=="cliptext"){QGuiApplication::clipboard()->setText(a[0]);return gap;}
        if(c=="clipinfo"){auto *d=QGuiApplication::clipboard()->mimeData();log("  clip "+(d?d->formats().join(","):QString("-"))+" img="+(d&&d->hasImage()?QString("%1x%2").arg(QGuiApplication::clipboard()->image().width()).arg(QGuiApplication::clipboard()->image().height()):"0"));return 1;}
        if(c=="snap"){if(m)for(auto *t:m->actions())if(t->objectName()=="file.save"&&t->isEnabled())t->trigger();
            QTimer::singleShot(200,this,[this,a]{for(auto i:QDir(dir).entryInfoList({"*.snb"},QDir::Dirs))copyDir(i.filePath(),dir+"/snap-"+a[0]+"/"+i.fileName());});return 520;}
        if(c=="grab"){QScreen *s=QGuiApplication::primaryScreen();Q_UNUSED(s);
            if(auto *p=QApplication::activePopupWidget())p->grab().save(dir+"/"+a[0]+"-popup.png");
            auto *x=QApplication::activeWindow();if(x&&x!=m&&!x->inherits("MainWindow"))x->grab().save(dir+"/"+a[0]+"-top.png");
            if(m)m->grab().save(dir+"/"+a[0]+".png");return gap;}
        if(c=="tree"){   // class, name, place and style of every visible widget in the active window
            auto *x=QApplication::activeWindow();if(!x)return 1;
            std::function<void(QWidget*,int)> t=[&](QWidget *w,int d){
                if(!w->isVisible())return;const QPoint o=w->mapTo(x,QPoint());
                log(QString("  ")+QString(d,' ')+w->metaObject()->className()+"#"+w->objectName()+QString(" %1,%2 %3x%4 ss=%5 bg=%6").arg(o.x()).arg(o.y()).arg(w->width()).arg(w->height()).arg(w->styleSheet().size()).arg(w->palette().color(w->backgroundRole()).name()));
                for(auto *k:w->children())if(k->isWidgetType()&&!static_cast<QWidget*>(k)->isWindow())t(static_cast<QWidget*>(k),d+1);};
            if(x!=m)t(x,0);else t(m,0);return 1;}
        if(c=="methods"){for(auto *o:m->findChildren<QObject*>())if(o->inherits(a[0].toUtf8())){auto *mo=o->metaObject();for(int i=mo->methodOffset();i<mo->methodCount();++i)log("  "+mo->method(i).methodSignature());for(int i=mo->propertyOffset();i<mo->propertyCount();++i)log(QString("  prop ")+mo->property(i).name());break;}return 1;}
        if(c=="actions"){QStringList s;for(auto *t:m->actions())s<<t->objectName()+"="+t->shortcut().toString()+(t->isEnabled()?"":"(off)");log("  "+s.join(" "));return 1;}
        if(c=="click"){for(auto *b:m->findChildren<QAbstractButton*>())if(b->isVisible()&&(b->toolTip().contains(a.join(' '))||b->text()==a.join(' '))){b->click();return gap;}log("  ERR no button");return gap;}
        if(c=="press"){   // like click, but the script goes on while the dialog it opens is up
            for(auto *b:m->findChildren<QAbstractButton*>())if(b->isVisible()&&(b->toolTip().contains(a.join(' '))||b->text()==a.join(' '))){QTimer::singleShot(0,b,&QAbstractButton::click);return gap*3;}log("  ERR no button");return gap;}
        if(c=="emit"){   // a signal of a widget of the window, by class name
            for(auto *w:m->findChildren<QWidget*>())if(w->inherits(a[0].toUtf8())){QTimer::singleShot(0,w,[w,n=a[1].toUtf8(),f=a.value(2)]{if(f.isEmpty())QMetaObject::invokeMethod(w,n.constData(),Qt::DirectConnection);else QMetaObject::invokeMethod(w,n.constData(),Qt::DirectConnection,Q_ARG(bool,f=="1"));});return gap*3;}
            log("  ERR no "+a[0]);return gap;}
        if(c=="thumbs"){   // the page list and the button under it
            QListView *l=nullptr;for(auto *w:m->findChildren<QListView*>())if(w->inherits("PagePanelListView"))l=w;
            auto *b=m->findChild<QWidget*>("PenDotAddPage");if(!l||!l->model()){log("  ERR no page list");return gap;}
            int bottom=0,now=-1;const int n=l->model()->rowCount();
            for(int i=0;i<n;++i){const auto x=l->model()->index(i,0);bottom=qMax(bottom,l->visualRect(x).bottom());if(x.data(Qt::UserRole+3).toBool())now=i;}
            auto box=[&](QWidget *w){const QPoint o=w->mapTo(m,QPoint());return QString("%1,%2,%3,%4").arg(o.x()).arg(o.y()).arg(w->width()).arg(w->height());};
            log(QString("  thumbs rows=%1 now=%2 end=%3 list=%4 panel=%5 scroll=%6/%7 button=%8").arg(n).arg(now).arg(l->viewport()->mapTo(m,QPoint(0,bottom)).y()).arg(box(l)).arg(box(l->parentWidget()))
                .arg(l->verticalScrollBar()->value()).arg(l->verticalScrollBar()->maximum()).arg(!b?"none":b->isVisible()?box(b):"hidden"));return 1;}
        if(c=="onbutton"){   // onbutton NAME pen|mouse [times] : press a named button where it is on the screen
            QWidget *b=nullptr;for(auto *w:QApplication::allWidgets())if(w->objectName()==a[0]&&w->isVisible())b=w;
            if(!b){log("  ERR no "+a[0]);return gap;}
            for(int i=0;i<qMax(1,a.value(2).toInt());++i)QTimer::singleShot(i*260,b,[this,b,pen=a.value(1)=="pen"]{const QPointF p=QRectF(b->rect()).center();raw(b,p,0,pen);raw(b,p,1,pen);raw(b,p,2,pen);});
            return gap+qMax(1,a.value(2).toInt())*260;}
        if(c=="filedrop"){   // filedrop x,y a.pdf b.pdf : files dragged in from outside, delivered as Windows would
            const auto n=a.takeFirst().split(',');const QPoint p(int(n[0].toDouble()*m->width()),int(n[1].toDouble()*m->height()));QList<QUrl> u;for(auto &f:a)u<<QUrl::fromLocalFile(dir+"/"+f);
            QTimer::singleShot(0,m,[this,m,p,u]{QMimeData d;d.setUrls(u);QWidget *w=m->childAt(p);
                for(;w;w=w->isWindow()?nullptr:w->parentWidget()){if(!w->acceptDrops())continue;QDragEnterEvent e(w->mapFrom(m,p),Qt::CopyAction,&d,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(w,&e);if(e.isAccepted())break;}
                log(QString("  drop on ")+(w?w->metaObject()->className():"-"));if(!w)return;
                QDropEvent f(w->mapFrom(m,p),Qt::CopyAction,&d,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(w,&f);});
            return gap*4;}
        if(c=="focusname"){for(auto *w:QApplication::allWidgets())if(w->objectName()==a[0]&&w->isVisible()){w->setFocus();return gap;}log("  ERR no "+a[0]);return gap;}
        if(c=="movepage"){for(auto *w:m->findChildren<QWidget*>())if(w->inherits("PagePanel"))QMetaObject::invokeMethod(w,"pageDropped",Qt::DirectConnection,Q_ARG(int,a[0].toInt()),Q_ARG(int,a[1].toInt()));return gap;}   // a thumbnail dragged to another place
        if(c=="sidewidth"){for(auto *x:m->findChildren<QSplitter*>())if(x->count()>1&&x->widget(0)->inherits("LeftSidebarContainer")){x->setSizes({a[0].toInt(),x->width()-a[0].toInt()});return gap*5;}
            for(auto *w:m->findChildren<QWidget*>())if(w->inherits("LeftSidebarContainer"))if(auto *x=qobject_cast<QSplitter*>(w->parentWidget())){auto l=x->sizes();const int i=x->indexOf(w);l[i==0?1:0]+=l[i]-a[0].toInt();l[i]=a[0].toInt();x->setSizes(l);return gap*5;}
            log("  ERR no side bar");return gap;}
        if(c=="insertbox"){   // what the insert dialog shows
            auto *d=QApplication::activeModalWidget();if(!d||d->objectName()!="PenDotInsertPdf"){log(QString("  box none ")+(d?d->metaObject()->className():""));return 1;}
            QStringList s;for(auto *x:d->findChildren<QLabel*>())if(x->isVisible()&&!x->text().isEmpty())s<<x->text();
            QStringList t;for(auto *x:d->findChildren<QAbstractButton*>())if(x->isVisible())t<<x->objectName().section('.',1)+"="+x->text()+(x->isEnabled()?"":"(off)");
            auto *f=QApplication::focusWidget();log("  box "+s.join(" / ")+" ["+t.join("|")+"] focus="+(f?f->objectName():"-"));return 1;}
        if(c=="native"){int k=0;for(auto *w:QApplication::topLevelWidgets())if(w->inherits("PageRangeSelectDialog"))k++;log("  native dialogs "+QString::number(k));return 1;}
        if(c=="pagepanel"){   // the page thumbnails on the left
            for(auto *w:m->findChildren<QTabWidget*>())if(w->inherits("LeftSidebarContainer")){
                for(int i=0;i<w->count();++i)if(w->widget(i)->inherits("PagePanel")||w->widget(i)->findChildren<QWidget*>().size()&&[&]{for(auto *x:w->widget(i)->findChildren<QWidget*>())if(x->inherits("PagePanel"))return true;return false;}())w->setCurrentIndex(i);
                if(!w->isVisible())for(auto *t:m->actions())if(t->objectName()=="view.left_sidebar")t->trigger();
                return gap*4;}
            log("  ERR no page panel");return gap;}
        if(c=="findint"){   // offsets of a number in the current sheet's object: how the place of a member was found
            auto *v=reinterpret_cast<const char*>(cur());static QSet<int> left;QSet<int> now;
            for(int i=0;i<8192;i+=4)if(!IsBadReadPtr(v+i,4)&&*reinterpret_cast<const int*>(v+i)==a[0].toInt())now<<i;
            left=a.value(1)=="first"?now:left&now;QStringList s;QList<int> l=left.values();std::sort(l.begin(),l.end());for(int i:l)s<<QString::number(i);
            log("  offsets "+(l.size()>40?QString::number(l.size()):s.join(",")));return gap;}
        if(c=="dialog"){auto *d=QApplication::activeModalWidget();if(!d){log("  no dialog");return 1;}
            for(auto *l:d->findChildren<QLabel*>())if(!l->text().isEmpty())log("  dlg "+l->text().left(160));
            for(auto *b:d->findChildren<QAbstractButton*>())if(b->text().remove('&')==a.value(0)){b->click();return gap*3;}
            QStringList s;for(auto *b:d->findChildren<QAbstractButton*>())s<<b->text();log("  buttons "+s.join("|"));return 1;}
        if(c=="scheme"){QGuiApplication::styleHints()->setColorScheme(a[0]=="dark"?Qt::ColorScheme::Dark:Qt::ColorScheme::Light);return gap*4;}
        if(c=="lineedit"){auto *e=new QLineEdit(m);e->setObjectName("QAEdit");e->show();e->setFocus();return gap;}
        if(c=="lineeditoff"){delete m->findChild<QLineEdit*>("QAEdit");return gap;}
        if(c=="tools"){   // the four tools that open, and the solid/dashed switch: x from the left of the toolbar, width, what is shown
            QWidget *bar=nullptr;for(auto *w:m->findChildren<QWidget*>())if(w->inherits("Toolbar"))bar=w;
            QStringList s;QString at="-";auto *dash=m->findChild<QCheckBox*>("PenDotDash");
            for(auto *w:bar->findChildren<QWidget*>())if(w->inherits("ExpandableToolButton")){
                QAbstractButton *b=nullptr;QWidget *in=nullptr;
                for(auto *k:w->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly)){if(k->inherits("ToolButton"))b=qobject_cast<QAbstractButton*>(k);else if(k->inherits("SubToolbar"))in=k;}
                if(!b||!b->toolTip().endsWith(')'))continue;
                const QString n=b->toolTip().right(2).left(1);if(dash&&w->isAncestorOf(dash))at=n;
                s<<QString("%1%2:%3/%4/%5").arg(n).arg(b->isChecked()?"*":"").arg(w->mapTo(bar,QPoint()).x()).arg(w->width()).arg(in&&in->isVisible()?1:0);}
            log("  tools "+s.join(" ")+QString(" dash=%1/%2/%3 bar=%4").arg(at).arg(dash&&dash->isVisible()).arg(dash&&dash->isChecked()).arg(bar->width()));return 1;}
        if(c=="toolhover"){for(auto *b:m->findChildren<QAbstractButton*>())if(b->inherits("ToolButton")&&b->isVisible()&&b->toolTip().endsWith("("+a[0]+")")){raw(b,QRectF(b->rect()).center(),0,false);return gap;}return gap;}
        if(c=="toolclick"){   // toolclick B pen|mouse : the icon of a tool, where it is on the screen
            if(!m){log("  ERR no window");return gap;}for(auto *b:m->findChildren<QAbstractButton*>())if(b->inherits("ToolButton")&&b->isVisible()&&b->toolTip().endsWith("("+a[0]+")")){
                const QPointF p=QRectF(b->rect()).center();const bool pen=a.value(1)=="pen";raw(b,p,0,pen);raw(b,p,1,pen);raw(b,p,2,pen);return gap;}
            log("  ERR no tool "+a[0]);return gap;}
        if(c=="clipfile"){   // clipfile a.png 120 80 #00aa00 : an image file copied in Explorer
            QImage i(a[1].toInt(),a[2].toInt(),QImage::Format_RGB32);i.fill(QColor(a[3]));i.save(dir+"/"+a[0]);
            auto *d=new QMimeData;d->setUrls({QUrl::fromLocalFile(dir+"/"+a[0])});QGuiApplication::clipboard()->setMimeData(d);return gap;}
        if(c=="pagebar"){   // what the title row, the paste strip and the list show
            QStringList s;for(auto *w:m->findChildren<QWidget*>())if((w->objectName().startsWith("PenDotPages")||w->objectName().startsWith("PenDotPageClip"))&&w->isVisible()){
                auto *b=qobject_cast<QAbstractButton*>(w);auto *t=qobject_cast<QLabel*>(w);
                s<<w->objectName().mid(6)+QString("=%1x%2").arg(w->width()).arg(w->height())+(b&&!b->isEnabled()?"(off)":"")+"'"+(b?b->text():t?t->text():"")+"'";}
            log("  bar "+s.join(" "));
            QListView *l=nullptr;for(auto *w:m->findChildren<QListView*>())if(w->inherits("PagePanelListView"))l=w;
            QStringList h,k;for(int i=0;l&&i<l->model()->rowCount();++i)if(!l->isRowHidden(i))h<<QString::number(i+1);
            QList<int> z;if(l)for(auto x:l->selectionModel()->selectedIndexes())z<<x.row()+1;std::sort(z.begin(),z.end());for(int i:z)k<<QString::number(i);
            log(QString("  list shown=%1 picked=%2 mode=%3").arg(h.join(",")).arg(k.join(",")).arg(l&&l->selectionMode()==QListView::NoSelection?"pick":"read"));return 1;}
        if(c=="thumb"){   // thumb 2 mark|more|body|badge pen|mouse : press on a page's thumbnail, pages from 1
            QListView *l=nullptr;for(auto *w:m->findChildren<QListView*>())if(w->inherits("PagePanelListView"))l=w;
            auto *o=m->findChild<QWidget*>("PenDotPageMarks");const int i=a[0].toInt()-1;if(!l||!o){log("  ERR no marks");return gap;}
            l->scrollTo(l->model()->index(i,0),QListView::PositionAtTop);
            const QRect cell=l->visualRect(l->model()->index(i,0));QRect z;QPointF p;
            if(a[1]=="mark"||a[1]=="more"){if(!QMetaObject::invokeMethod(o,a[1]=="mark"?"markRect":"moreRect",Qt::DirectConnection,Q_RETURN_ARG(QRect,z),Q_ARG(int,i))||z.isEmpty()){log("  ERR no rect "+a[1]);return gap;}p=QRectF(z).center();}
            else if(a[1]=="badge")p=QPointF(cell.x()+(cell.width()-l->sizeHintForIndex(l->model()->index(i,0)).width()+16)/2.+14,cell.y()+20);
            else p=QRectF(cell).center();
            const bool pen=a.value(2)=="pen";raw(l->viewport(),p,0,pen);raw(l->viewport(),p,1,pen);raw(l->viewport(),p,2,pen);return gap*2;}
        if(c=="nat"){   // the host's own functions, as native.h calls them
            QWidget *v=cur();auto *d=Native::document(v);const int n=a.value(1).toInt();
            if(a[0]=="ready")log(QString("  nat ready %1").arg(Native::ready()));
            if(a[0]=="info"){auto *p=Native::page(d,n);log(QString("  nat page %1 id %2 loaded %3 mark %4 keys %5 at %6").arg(n).arg(Native::pageId(d,n).left(8)).arg(Native::isPageLoaded(d,n)).arg(Native::hasBookmark(d,n)).arg(Native::pageJson(p).keys().join(",").left(150)).arg(Native::pageIndex(d,Native::pageId(d,n))));}
            if(a[0]=="mark"){Native::setBookmark(d,n,!Native::hasBookmark(d,n));log(QString("  nat mark %1 %2").arg(n).arg(Native::hasBookmark(d,n)));}
            if(a[0]=="self"){log(QString("  nat self %1").arg(Native::importPages(v,d,{Native::pageId(d,0),Native::pageId(d,1)},n)));Native::refreshAfterImport(m,v,n);}
            if(a[0]=="disk"){QElapsedTimer t;t.start();auto s=Native::load(dir+"/"+a[2]);log(QString("  nat load %1").arg(bool(s)));if(s){log(QString("  nat disk %1").arg(Native::importPages(v,s.get(),{Native::pageId(s.get(),0),Native::pageId(s.get(),1)},n)));s.reset();Native::refreshAfterImport(m,v,n);log("  nat ms "+QString::number(t.elapsed()));}}
            if(a[0]=="pdf"){QElapsedTimer t;t.start();auto r=Native::exportPdf(d,{dir+"/"+a[2],a[1]});log(QString("  nat pdf %1 [%2] pages %3 bytes %4 ms %5").arg(r.ok).arg(r.error).arg(r.pages).arg(r.bytes).arg(t.elapsed()));}
            if(a[0]=="step"){Native::pushStep(v,n);log(QString("  nat step %1 top %2 redo %3").arg(n).arg(Native::topStep(v,false)).arg(Native::topStep(v,true)));}
            if(a[0]=="bundle")log(QString("  nat bundled %1").arg(Native::bundleSources(d)));
            if(a[0]=="top")log(QString("  nat top %1 redo %2").arg(Native::topStep(v,false)).arg(Native::topStep(v,true)));
            if(a[0]=="source"){auto j=Native::pageJson(Native::page(d,n));auto *s=Native::pdfSource(d,j["pdfSourceId"].toString());log(QString("  nat source %1 bg %2 pdf %3 path %4 pages %5 bundled %6 [%7] map %8 primary %9").arg(n).arg(j["backgroundType"].toInt()).arg(j["pdfPageNumber"].toInt()).arg(s?QFileInfo(s->path).fileName():"-").arg(s?s->pages:0).arg(s?s->bundled:0).arg(s?s->bundledFile:"").arg(s?s->bundledPages.size():0).arg(s?s->primary:0));}
            if(a[0]=="back"){   // take a page out and put it back 100 wider, with the second page of a PDF behind it
                auto j=Native::pageJson(Native::page(d,n));auto t=Native::fromPdf("x",dir+"/"+a[2]);log(QString("  nat fromPdf %1").arg(bool(t)));
                const auto id=Native::adoptSource(d,t.get(),{});t.reset();j["width"]=j["width"].toDouble()+100;j["backgroundType"]=1;j["pdfPageNumber"]=1;j["pdfSourceId"]=id;
                Native::forgetObjects(v);log(QString("  nat back %1 %2 id %3").arg(Native::removePage(d,n)).arg(Native::restorePage(d,n,j)).arg(id.left(8)));Native::pushStep(v,7);Native::refreshAfterImport(m,v,n);}
            return gap*3;}
        if(c=="ptr"){   // ptr enter|move|down|drag|up|leave QaA:x,y   fractions of that window's sheet
            static const int hooked=patchImport(L"qwindows.dll","GetPointerType",(void*)ptrType)+patchImport(L"qwindows.dll","GetPointerPenInfo",(void*)ptrInfo)+patchImport(L"qwindows.dll","GetPointerDeviceRects",(void*)ptrRects)+patchImport(L"qwindows.dll","TrackMouseEvent",(void*)trackMouse);
            if(hooked!=4){log("  ERR ptr hooks "+QString::number(hooked));return 1;}
            const auto name=a[1].section(':',0,0);const auto n=a[1].section(':',1).split(',');QWidget *w=nullptr,*sheet=nullptr;
            for(auto *x:windows())for(auto &t:tabs(x))if(t.endsWith(name)&&!w)w=x;
            if(w)for(auto *x:w->findChildren<QWidget*>())if(x->inherits("DocumentViewport")&&x->isVisible())sheet=x;
            if(!sheet){log("  ERR no sheet "+name);return 1;}
            const double R=w->devicePixelRatioF();const QPoint g=(QPointF(sheet->mapToGlobal(QPointF(n[0].toDouble()*sheet->width(),n[1].toDouble()*sheet->height())))*R).toPoint();
            const bool contact=a[0]=="down"||a[0]=="drag";
            ptr={};ptr.pointerInfo.pointerType=PT_PEN;ptr.pointerInfo.pointerId=PTR;ptr.pointerInfo.historyCount=1;ptr.pointerInfo.ptPixelLocation=ptr.pointerInfo.ptHimetricLocation={g.x(),g.y()};
            ptr.penMask=PEN_MASK_PRESSURE;ptr.pressure=contact?600:0;
            const UINT m=a[0]=="enter"?WM_POINTERENTER:a[0]=="leave"?WM_POINTERLEAVE:a[0]=="down"?WM_POINTERDOWN:a[0]=="up"?WM_POINTERUP:WM_POINTERUPDATE;
            SendMessageW(HWND(w->winId()),m,MAKEWPARAM(PTR,contact?4:0),MAKELPARAM(g.x(),g.y()));
            if(m!=WM_POINTERENTER&&m!=WM_POINTERLEAVE)fake={g.x(),g.y()};
            return a.value(2).isEmpty()?30:a[2].toInt();}
        if(c=="border"){SetCursor(LoadCursorA(nullptr,LPCSTR(IDC_ARROW)));return 1;}   // crossing a window's frame, where Windows sets its own
        if(c=="shown"){   // the pointer Windows would really show
            const auto h=GetCursor();ICONINFO info={};BITMAP bits={};if(h&&GetIconInfo(h,&info)){GetObjectW(info.hbmColor?info.hbmColor:info.hbmMask,sizeof bits,&bits);if(a.size()&&info.hbmColor)log(QString("  saved %1").arg(QImage::fromHBITMAP(info.hbmColor).save(dir+"/"+a[0]+".png")));DeleteObject(info.hbmMask);DeleteObject(info.hbmColor);}
            QStringList u;for(auto *x:windows())for(auto *v:x->findChildren<QWidget*>())if(v->inherits("DocumentViewport")&&v->isVisible())u<<QString("%1:under=%2,cur=%3").arg(tabs(x).join("|")).arg(v->underMouse()).arg(int(v->cursor().shape()));
            log(QString("  shown %1 %2x%3 %4").arg(!h?"none":bits.bmWidth>=32?"arrow":"dot").arg(bits.bmWidth).arg(bits.bmHeight).arg(u.join(" ")));return 1;}
        if(c=="lock"||c=="unlock"){static HANDLE mx=CreateMutexW(nullptr,FALSE,L"Local\\PenDotQAClip");if(c=="lock")WaitForSingleObject(mx,25000);else ReleaseMutex(mx);return 1;}
        if(c=="time"){static QElapsedTimer t;if(t.isValid())log("  ms "+QString::number(t.elapsed()));t.start();return 1;}
        if(c=="quit"){QTimer::singleShot(0,qApp,[]{QApplication::closeAllWindows();});return 1200;}
        if(c=="busy"){Sleep(a[0].toInt());return gap;}
        if(c=="closewin"){QTimer::singleShot(0,m,&QWidget::close);return gap*4;}
        log("  ERR unknown "+c);return 1;
    }
    int late=0;
    static bool ready(const QString &l){   // a dialog comes later on a busy computer
        auto *d=QApplication::activeModalWidget();
        if(l.startsWith("@file ")||l.startsWith("dialogtext "))return d&&d->findChild<QLineEdit*>("fileNameEdit");
        if(l=="insertbox")return d&&d->objectName()=="PenDotInsertPdf";
        if(l.startsWith("hit "))for(auto *w:QApplication::allWidgets())if(w->objectName()==l.mid(4)&&w->isVisible())return true;
        return !l.startsWith("hit ");
    }
private slots:
    void moved(QPointF p){pans[static_cast<QWidget*>(sender())]=p;}
    void step(){
        if(at==0&&!qEnvironmentVariableIsSet("QA_NOWAIT")){
            if(views().isEmpty()||!QApplication::activeWindow()){
                if(++startTries>70){log("ABORT not ready active="+QString(QApplication::activeWindow()?QApplication::activeWindow()->metaObject()->className():"-"));if(!views().isEmpty())state();log("DONE");return;}
                if(startTries%5==0&&main())main()->activateWindow();
                QTimer::singleShot(150,this,&Probe::step);return;}
        }
        if(at==0&&!qEnvironmentVariableIsSet("QA_KEEPSESSION"))if(auto *d=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
            log("start dialog: "+d->text().left(120));if(qEnvironmentVariableIsSet("QA_YES")&&d->button(QMessageBox::Yes))d->button(QMessageBox::Yes)->click();else if(d->button(QMessageBox::No))d->button(QMessageBox::No)->click();else d->reject();QTimer::singleShot(500,this,&Probe::step);return;}
        if(at>=lines.size()){log("DONE");return;}
        const QString l=lines[at++].trimmed();
        if(l.isEmpty()||l.startsWith('#')){step();return;}
        if(!ready(l)&&late<30){--at;++late;QTimer::singleShot(100,this,&Probe::step);return;}
        late=0;
        log("> "+l);
        QTimer::singleShot(0,this,[this,l]{int w=run(l);QTimer::singleShot(qMax(1,w),this,&Probe::step);});
    }
public:
    Probe(){
        pen=new QPointingDevice("QA pen",77,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
            QInputDevice::Capability::Position|QInputDevice::Capability::Pressure|QInputDevice::Capability::Hover,1,3,QString(),QPointingDeviceUniqueId(),this);
        QWindowSystemInterface::registerInputDevice(pen);
        if(!qEnvironmentVariableIsSet("QA_SHOW"))patchImport(L"snpendot.dll","IsWindowVisible",(void*)isVisible);
        log(QString("hooks %1 %2 %3").arg(patchImport(L"qwindows.dll","GetCursorPos",(void*)getPos)).arg(patchImport(L"qwindows.dll","SetCursorPos",(void*)setPos)).arg(qEnvironmentVariableIsSet("QA_SHOW")?0:patchImport(L"snpendot.dll","WindowFromPoint",(void*)windowAt)));
        fake={600,400};
        QFile f(dir+"/script.txt");if(f.open(QIODevice::ReadOnly))lines=QString::fromUtf8(f.readAll()).split('\n');
        QTimer::singleShot(900,this,&Probe::step);
    }
};
class P:public QGenericPlugin{Q_OBJECT Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "probe.json")
public:QObject *create(const QString&,const QString&)override{return QRegularExpression("/sn[1-7]\\.exe$").match(QCoreApplication::applicationFilePath()).hasMatch()?new Probe:nullptr;}};
#include "probe.moc"
