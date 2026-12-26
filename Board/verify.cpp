#include <QApplication>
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
    void line(int j){
        const QPointF s(v->width()*.41,v->height()*.28+j*32);
        mouse(v,s,1);for(int i=1;i<=8;i++)mouse(v,s+QPointF(i*15,i*2),0);
        mouse(v,s+QPointF(120,16),2);
    }
    bool fire(const char *id){
        for(auto *a:win->actions())if(a->objectName()==id && a->isEnabled()){a->trigger();return true;}
        log(QString("disabled: ")+id);return false;
    }
    void state(){
        QString s;
        for (auto *b:win->findChildren<QAbstractButton*>())if(b->inherits("ToolButton") && b->isChecked())s+=b->toolTip()+" ";
        for(auto *w:win->findChildren<QWidget*>()){
            if(w->inherits("ColorPresetButton") && w->property("selected").toBool())s+=QString(w->parentWidget()->metaObject()->className())+"="+w->property("color").value<QColor>().name()+" ";
        }
        log(s);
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
    void next(int ms=330) {++stage;QTimer::singleShot(ms,this,&Verify::step);}
private slots:
    void moved(QPointF p){pan=p;}
    void page(int i){log(QString("page %1").arg(i));}
    void step(){
        QWidget *a=QApplication::activeWindow();
        if(stage==0) {
            if(!a || !a->inherits("MainWindow") || !a->windowTitle().startsWith(book)) {
                if(++tries<25)QTimer::singleShot(250,this,&Verify::step);
                else log("stop no active test book");return;
            }
            win=a;
            for(auto *o:win->findChildren<QWidget*>()) if(o->inherits("DocumentViewport")&&o->isVisible()){v=o;break;}
            if(!v || !v->isVisible()){log("no viewport");return;}
            connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(moved(QPointF)));
            connect(v,SIGNAL(currentPageChanged(int)),this,SLOT(page(int)));
        }
        if(!win || !v || !v->isVisible() || !win->windowTitle().startsWith(book) || !a ||
             (a!=win && a->objectName()!="PenDotCrop" && a->objectName()!="PenDotPlace")){log("stop focus changed");return;}
        if(a!=win && stage!=10 && stage!=12 && stage!=13){log("unexpected overlay "+a->objectName());return;}
        auto *view=v.data();
        switch(stage){
        case 0:{
            log(QString("ready %1x%2").arg(v->width()).arg(v->height()));
            v->setFocus();fire("zoom.fit_width");fire("tool.pen");state();
            QMetaObject::invokeMethod(v,"scrollToPage",Qt::DirectConnection,Q_ARG(int,0));
            next(550);return;}
        case 1:key(view,Qt::Key_F9);state();line(1);next(600);return;
        case 2:key(view,Qt::Key_F9);state();line(2);next(600);return;
        case 3:key(view,Qt::Key_F9);state();next(135);return;
        case 4:key(view,Qt::Key_F9);state();line(3);next();return;
        case 5:key(view,Qt::Key_F9);state();line(4);next();return;
        case 6:snapshot("colors");next(450);return;
        case 7:key(view,Qt::Key_F8);next(480);return;
        case 8:line(1);snapshot("page");next(450);return;
        case 9:key(view,Qt::Key_F7);next();return;
        case 10:log("cancel "+a->objectName());if(a!=win)key(a,Qt::Key_Escape,Qt::NoModifier);next();return;
        case 11:if(a!=win)return;v->setFocus();key(view,Qt::Key_F7);next();return;
        case 12:{
            log("crop "+a->objectName()); if(a->objectName()!="PenDotCrop")return;
            auto pos=a->mapFromGlobal(v->mapToGlobal(QPoint(qRound(v->width()*.41)-15,qRound(v->height()*.28)+18)));
            mouse(a,pos,1);mouse(a,pos+QPoint(164,54),0);mouse(a,pos+QPoint(164,54),2);next(370);return;}
        case 13:{
            log("place "+a->objectName());if(a->objectName()!="PenDotPlace")return;
            QPointF c;QMetaObject::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,c));
            QPoint point(v->width()*.68,v->height()*.61);
            auto target=pan+(point*(1.0))*((c.x()-pan.x())*2/v->width());
            log(QString("pan %1,%2 center %3,%4 target %5,%6").arg(pan.x()).arg(pan.y()).arg(c.x()).arg(c.y()).arg(target.x()).arg(target.y()));
            mouse(a,point,1);mouse(a,point,2);next(520);return;}
        case 14:state();log(QString("restored pan %1,%2").arg(pan.x()).arg(pan.y()));snapshot("shot");next(500);return;
        case 15:fire("edit.undo");next(380);return;
        case 16:snapshot("undo");next(450);return;
        case 17:fire("edit.redo");next(350);return;
        case 18:snapshot("redo");next(440);return;
        case 19:log("DONE");return;
        }
    }
public:
    Verify(){if(book.startsWith("BoardQA")&&QFile::exists(dir+"/"+book+".origin"))QTimer::singleShot(1300,this,&Verify::step);}
};
class Probe:public QGenericPlugin {
 Q_OBJECT
 Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "verify.json")
public: QObject* create(const QString&,const QString&) override {return new Verify;}
};
#include "verify.moc"
