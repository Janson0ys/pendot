#include <QApplication>
#include <QSplitter>
#include <QTabBar>
#include <QLayout>
#include <QMetaMethod>
#include <QMessageBox>
#include <QCheckBox>
#include <QMenu>
#include <QLabel>
#include <QTabletEvent>
#include <QGenericPlugin>
#include <QFile>
#include <QPointer>
#include <QTimer>
#include <QMouseEvent>
#include <QWidget>
#include <QAction>
#include <QAbstractButton>
#include <QTextStream>
#include <QDir>
#include <QColor>
#include <QImage>
#include <QClipboard>
#include <QDateTime>
#include <windows.h>

class Verify final:public QObject {
    Q_OBJECT
    QPointer<QWidget> win,v;
    QString book=qEnvironmentVariable("SN_QA_NAME"),dir=qEnvironmentVariable("SN_QA_DIR");
    int stage=0,tries=0;
    QPointF pan;
    void log(const QString &s){
        QFile f(dir+"/"+book+".log"); if(f.open(QIODevice::Append)){QTextStream out(&f);out<<stage<<" "<<s<<"\n";}
    }
    template<typename T> void key(T *to,int k,Qt::KeyboardModifiers m=Qt::ControlModifier|Qt::ShiftModifier){
        QKeyEvent a(QEvent::KeyPress,k,m),b(QEvent::KeyRelease,k,m);
        QApplication::sendEvent(to,&a);QApplication::sendEvent(to,&b);
    }
    void mouse(QWidget *w,QPointF p,int phase) {
        QMouseEvent e(phase==1?QEvent::MouseButtonPress:phase==2?QEvent::MouseButtonRelease:QEvent::MouseMove,
            p,w->mapToGlobal(p),phase==0?Qt::NoButton:Qt::LeftButton,phase==2?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(w,&e);
    }
    bool fire(const char *id){
        for(auto *a:win->actions())if(a->objectName()==id && a->isEnabled()){a->trigger();return true;}
        log(QString("disabled: ")+id);return false;
    }
    void snapshot(QString tag) {
        fire("file.save");
        QTimer::singleShot(190,this,[this,tag]{
            const auto orig=dir+"/"+book+".snb";
            const auto dest=dir+"/"+book+"-"+tag;
            QDir().mkpath(dest+"/pages");
            QFile::copy(orig+"/document.json",dest+"/document.json");
            for(auto file:QDir(orig+"/pages").entryList({"*.json"},QDir::Files))QFile::copy(orig+"/pages/"+file,dest+"/pages/"+file);
        });
    }

    double scale=1;
    QPointF at(int x,int y) {return (QPointF(x,y)-pan)*scale;}
    void tap(QPointF p){mouse(v,p,1);mouse(v,p,2);}
    void rect(int x,int y,int w,int h){
        auto a=at(x,y);
        mouse(v,a,1);mouse(v,at(x+w,y),0);mouse(v,at(x+w,y+h),0);
        mouse(v,at(x,y+h),0);mouse(v,a,0);mouse(v,a,2);
    }
    void right(QPointF p){
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,p,v->mapToGlobal(p),Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(v,&e);
        }
    }
    void choose(const QString& name){
        auto *menu=win->findChild<QMenu*>("PenDotEdit");
        if(menu)for(auto *a:menu->actions()){
            if(a->objectName()=="pd."+name && a->isEnabled()){
                log("menu "+name);
                a->trigger();return;
            }
        }
        log("FAIL menu "+name);if(menu)menu->close();
    }
    void status(){
        bool selected=false;
        for(auto *a:win->actions())if(a->objectName()=="object.bring_front")selected=a->isEnabled();
        auto *cb=win->findChild<QCheckBox*>("PenDotInclude");
        auto *l=win->findChild<QLabel*>("PenDotMessage");
        log(QString("tool=%1 obj=%2 include=%3 %4").arg(v->property("pdTool").toInt()).arg(selected)
            .arg(cb?int(cb->isChecked()):-1).arg(l&&l->isVisible()?l->text():""));
    }
    void camera(){
        QMetaObject::invokeMethod(v,"scrollBy",Qt::DirectConnection,Q_ARG(QPointF,QPointF()),Q_ARG(bool,false));
        QPointF c;
        QMetaObject::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,c));
        scale=v->width()*.5/(c.x()-pan.x());
        log(QString("width=%1 center=%2,%3 zoom=%4 pan=%5,%6 auto=%7 book=%8 full=%9").arg(v->width()).arg(c.x()).arg(c.y())
            .arg(scale).arg(pan.x()).arg(pan.y()).arg(v->property("pdAuto").toBool()).arg(v->property("pdKey").toString()).arg(win->isFullScreen()));
    }
    void next(int ms=175){++stage;QTimer::singleShot(ms,this,&Verify::step);}
private slots:
    void moved(QPointF p){pan=p;}
    void step(){
        QWidget *a=QApplication::activeWindow();
        if(stage==0){
            if(auto *box=qobject_cast<QMessageBox*>(a);box && box->text().contains("Restore them?") && QCoreApplication::arguments().join(" ").contains(book)){
                if(box->button(QMessageBox::No))box->button(QMessageBox::No)->click();else box->reject();QTimer::singleShot(450,this,&Verify::step);return;
            }
            if(!a||!a->inherits("MainWindow")||!a->windowTitle().startsWith(book)){
                if(++tries<65)QTimer::singleShot(250,this,&Verify::step);else log("stop no test book");return;
            }
            win=a;
            for(auto *o:win->findChildren<QWidget*>()) if(o->inherits("DocumentViewport")&&o->isVisible()){v=o;break;}
            if(!v || !v->isVisible()){log("no viewport");return;}
            connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(moved(QPointF)));
        }
        if(!win||!v||!win->windowTitle().startsWith(book)||!v->isVisible() ||
            (a!=win && (!a || a->objectName()!="PenDotEdit"))){log("stop focus changed");return;}
        auto *view=v.data();
        auto *cb=win->findChild<QCheckBox*>("PenDotInclude");
        if(!cb){log("FAIL no switch");return;}
        auto upper=[&]{key(view,Qt::Key_F6);};auto lower=[&]{key(view,Qt::Key_F5);};
        switch(stage){
        case 0:
            camera();
            log(QString("geometry %1,%2 %3x%4").arg(win->x()).arg(win->y()).arg(win->width()).arg(win->height()));
            for(auto *o:win->findChildren<QObject*>())if(o->inherits("SplitViewManager")){
                auto *mo=o->metaObject();
                for(int i=mo->methodOffset();i<mo->methodCount();++i)log("manager "+mo->method(i).methodSignature());
            }
            for(auto *act:win->actions())if(act->objectName().contains("split")||act->objectName().contains("window"))log("cmd "+act->objectName()+" "+act->shortcut().toString());
            if(qEnvironmentVariableIsSet("SN_QA_REOPEN")){log("DONE");return;}
            v->setFocus();fire("tool.pen");fire("zoom.fit_width");
            QMetaObject::invokeMethod(v,"scrollToPage",Qt::DirectConnection,Q_ARG(int,0));
            next(450);return;
        case 1:camera();lower();status();lower();status();upper();status();if(cb->isChecked())cb->click();tap(at(150,105));break;
        case 2:status();cb->click();rect(79,57,175,104);break;
        case 3:status(); {QImage stale(70,50,QImage::Format_RGB32);stale.fill(Qt::yellow);QApplication::clipboard()->setImage(stale);} lower();break;
        case 4:choose("copy");break;
        case 5:status();tap(at(513,90));next(320);return;
        case 6:status();snapshot("copy");next(420);return;
        case 7:right(at(550,120));break;
        case 8:choose("cut");break;
        case 9:status();snapshot("cut");next(420);return;
        case 10:tap(at(495,215));next(320);return;
        case 11:status();snapshot("paste");next(420);return;
        case 12:mouse(v,at(560,245),1);mouse(v,at(570,244),0);mouse(v,at(600,215),0);mouse(v,at(606,210),2);break;
        case 13:status();snapshot("drag");next(420);return;
        case 14:lower();break;
        case 15:choose("delete");break;
        case 16:snapshot("delete");next(420);return;
        case 17:fire("edit.undo");break;
        case 18:snapshot("undo");next(420);return;
        case 19:upper();status();upper();status();tap(at(150,105));break;
        case 20:status();upper();upper();rect(290,77,200,80);break;
        case 21:status();right(at(390,105));break;
        case 22:choose("copy");break;
        case 23:status();tap(at(310,285));next(300);return;
        case 24:upper();snapshot("ink");next(450);return;
        case 25:status();upper();rect(70,55,410,116);next(260);return;
        case 26:status();lower();break;
        case 27:choose("image");break;
        case 28:status();upper();win->showNormal();win->setGeometry(1281,30,1277,1361);next(520);return;
        case 29:fire("zoom.fit_width");next(620);return;
        case 30:camera();log("DONE");return;
        }
        next();
    }
    void pairCheck(){
        QWidget *top=QApplication::activeModalWidget();
        if(auto *box=qobject_cast<QMessageBox*>(top);box&&box->text().contains("Restore them?")&&box->button(QMessageBox::Yes)){
            box->button(QMessageBox::Yes)->click();QTimer::singleShot(1000,this,&Verify::pairCheck);return;
        }
        for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow") && w->isVisible())win=w;
        if(!win||!win->windowTitle().startsWith("BoardQA")){log("unexpected test window");return;}
        QList<QTabBar*> tabs;
        for(auto *bar:win->findChildren<QTabBar*>())if(bar->inherits("TabBar")&&bar->count()>0)tabs<<bar;
        auto g=win->geometry();log(QString("client %1,%2 %3x%4").arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()));
        int count=0;
        for(auto *bar:tabs){
            log("tabBar "+QString::number(bar->parentWidget()->layout()->indexOf(bar))+" count "+QString::number(bar->count()));
            for(int i=0;i<bar->count();i++){
                auto title=bar->tabText(i);log("tab "+title);
                if(title!="BoardQAS2"&&title!="BoardQAS3"){log("unexpected title");return;}++count;
            }
        }
        if(count!=2){log("unexpected tab count");return;}
        if(stage==0&&qEnvironmentVariableIsSet("SN_QA_SPLIT")&&tabs.size()==1){
            int ix=tabs[0]->tabText(0)=="BoardQAS2"?0:1;
            tabs[0]->setCurrentIndex(ix);fire("view.split_right");stage=1;
            QTimer::singleShot(540,this,&Verify::pairCheck);return;
        }
        auto views=0;
        for(auto *v:win->findChildren<QWidget*>())if(v->inherits("DocumentViewport")&&v->isVisible()){
            ++views;
            auto *s=qobject_cast<QSplitter*>(v->parentWidget()->parentWidget());
            log("viewport "+QString::number(v->width())+" "+v->parentWidget()->styleSheet());
            if(stage==1&&s&&s->count()==2){s->setSizes({505,769});s->splitterMoved(505,1);}
        }
        if(stage==1){stage=2;QTimer::singleShot(620,this,&Verify::pairCheck);return;}
        log(QString("visible views %1 DONE").arg(views));
    }
public:
    Verify(){if(book.startsWith("BoardQA")&&QFile::exists(dir+"/"+book+".origin"))QTimer::singleShot(1300,this,&Verify::pairCheck);}
};
class Probe:public QGenericPlugin {
 Q_OBJECT
 Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "verify.json")
public: QObject* create(const QString&,const QString&) override {return new Verify;}
};
#include "verify.moc"
