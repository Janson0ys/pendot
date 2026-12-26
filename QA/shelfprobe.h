// Commands for the PenDot shelf, all starting with '@'. Names may contain spaces, so each command takes the rest of its line.
#include <functional>
struct ShelfProbe {
    std::function<void(QString)> log;
    std::function<void(QWidget*,QPointF,int,bool,Qt::MouseButton)> raw;   // 0 hover 1 down 2 up 3 drag
    QString dir;
    static QWidget *named(const QString &n){
        QWidget *hidden=nullptr;
        for(auto *w:QApplication::allWidgets())if(w->objectName()==n){if(w->isVisible())return w;hidden=w;}
        return hidden;
    }
    static QStringList list(const char *what){
        QStringList l;if(auto *c=named("PenDotShelf.canvas"))QMetaObject::invokeMethod(c,what,Qt::DirectConnection,Q_RETURN_ARG(QStringList,l));return l;
    }
    static QString words(QWidget *w){
        QStringList s;auto add=[&](QWidget *x){if(!x->isVisible())return;if(auto *l=qobject_cast<QLabel*>(x))s<<l->text();else if(auto *b=qobject_cast<QAbstractButton*>(x))s<<b->text();};
        add(w);for(auto *x:w->findChildren<QWidget*>())add(x);s.removeAll(QString());return s.join(" / ");
    }
    // An item of the canvas ("note:X"), of the tree ("tree:X") or a widget by its object name
    bool find(const QString &t,QWidget *&w,QPointF &p){
        if(t.startsWith("tree:")){
            auto *v=qobject_cast<QTreeView*>(named("PenDotShelf.tree"));
            if(v&&v->isVisible()){std::function<bool(QModelIndex)> in=[&](QModelIndex up){
                    for(int i=0;i<v->model()->rowCount(up);++i){const auto x=v->model()->index(i,0,up);
                        if(x.data().toString()==t.mid(5)){v->scrollTo(x);w=v->viewport();p=QRectF(v->visualRect(x)).center();return true;}
                        if(in(x))return true;}
                    return false;};
                if(in({}))return true;}
        }else if(t.startsWith("at:")){   // a place inside the canvas
            w=named("PenDotShelf.canvas");const auto n=t.mid(3).split(',');if(w&&n.size()==2){p={n[0].toDouble()*w->width(),n[1].toDouble()*w->height()};return true;}
        }else if(t.contains(':')){
            auto *c=named("PenDotShelf.canvas");QRect r;
            if(c&&c->isVisible())QMetaObject::invokeMethod(c,"itemRect",Qt::DirectConnection,Q_RETURN_ARG(QRect,r),Q_ARG(QString,t));
            if(r.isValid()){w=c;p=QRectF(r).center();
                if(!c->rect().contains(p.toPoint())){log("  ERR out of sight "+t);return false;}
                return true;}
        }else if(auto *x=named(t);x&&x->isVisible()){
            if(!x->isEnabled()){log("  ERR disabled "+t);return false;}
            w=x;p=QRectF(x->rect()).center();return true;}
        log("  ERR not there "+t);return false;
    }
    void later(int ms,std::function<void()> f){QTimer::singleShot(ms,qApp,f);}   // a click may open a dialog, which then runs its own loop
    void click(const QString &t,bool pen,Qt::MouseButton b=Qt::LeftButton,int hold=0,bool ctrl=false){
        QWidget *w=nullptr;QPointF p;if(!find(t,w,p))return;
        QPointer<QWidget> k(w);
        if(ctrl){QMouseEvent d(QEvent::MouseButtonPress,p,w->mapToGlobal(p),b,b,Qt::ControlModifier),u(QEvent::MouseButtonRelease,p,w->mapToGlobal(p),b,Qt::NoButton,Qt::ControlModifier);QApplication::sendEvent(w,&d);QApplication::sendEvent(w,&u);return;}
        later(0,[=,this]{if(!k)return;raw(k,p,0,pen,b);raw(k,p,1,pen,b);if(!hold&&k)raw(k,p,2,pen,b);});
        if(hold)later(hold,[=,this]{if(k)raw(k,p,2,pen,b);});
    }
    int run(const QString &line){
        const QString c=line.section(' ',0,0).mid(1),a=line.section(' ',1).trimmed();
        if(c=="items"){log("  items "+list("items").join("|"));return 1;}
        if(c=="picked"){log("  picked "+list("picked").join("|"));return 1;}
        if(c=="shelf"){
            auto *s=named("PenDotShelf");QStringList on;for(auto *b:QApplication::allWidgets())if(b->objectName().startsWith("PenDotShelf.")&&b->isVisible()){auto *x=qobject_cast<QAbstractButton*>(b);if(x&&x->isChecked())on<<b->objectName().mid(12);}
            auto *t=named("PenDotShelf.toast");auto *f=QApplication::focusWidget();auto *p=QApplication::activePopupWidget();auto *m=QApplication::activeModalWidget();
            log(QString("  shelf %1 on[%2] toast[%3] focus[%4] popup[%5] modal[%6]").arg(s?s->isVisible()?"open":"hidden":"none",on.join("|"),t&&t->isVisible()?words(t):QString(),f?f->objectName():QString(),p?p->metaObject()->className():"",m?m->objectName().isEmpty()?QString(m->metaObject()->className()):m->objectName():QString()));return 1;}
        if(c=="see"){auto *w=named(a);log("  see "+a+"="+(w&&w->isVisible()?"1 ":"0 ")+(w?words(w):QString()));return 1;}
        if(c=="point"){QWidget *w=nullptr;QPointF p;if(find(a,w,p))raw(w,p,0,true,Qt::LeftButton);return 100;}
        if(c=="tap"||c=="pentap"){click(a,c=="pentap");return 350;}
        if(c=="ctrl"){click(a,false,Qt::LeftButton,0,true);return 200;}
        if(c=="menu"||c=="penmenu"){click(a,c=="penmenu",Qt::RightButton);return 300;}
        if(c=="hold"){click(a,true,Qt::LeftButton,750);return 1000;}
        if(c=="drag"||c=="pendrag"){   // A -> B [!] : '!' leaves the button down
            const bool pen=c=="pendrag",stay=a.endsWith(" !");const auto n=a.chopped(stay?2:0).split(" -> ");
            QWidget *w=nullptr,*to=nullptr;QPointF p,q;if(n.size()!=2||!find(n[0],w,p)||!find(n[1],to,q))return 10;
            q=w->mapFromGlobal(to->mapToGlobal(q));QPointer<QWidget> k(w);
            later(0,[=,this]{raw(k,p,0,pen,Qt::LeftButton);raw(k,p,1,pen,Qt::LeftButton);});
            for(int i=1;i<=8;++i)later(30*i,[=,this]{if(k)raw(k,p+(q-p)*(i/8.),3,pen,Qt::LeftButton);});
            if(!stay)later(300,[=,this]{if(k)raw(k,q,2,pen,Qt::LeftButton);});
            return stay?350:1100;}
        if(c=="release"){QWidget *w=nullptr;QPointF p;if(find(a,w,p))later(0,[=,this]{raw(w,p,2,false,Qt::LeftButton);});return 300;}
        if(c=="choose"){   // an entry of the open menu, "A > B" for a submenu
            auto *m=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            for(const auto &t:a.split(" > ")){
                QAction *hit=nullptr;if(m)for(auto *x:m->actions())if(x->text().remove('&')==t)hit=x;
                if(!hit||!hit->isEnabled()){QStringList s;if(m)for(auto *x:m->actions())s<<x->text()+(x->isEnabled()?"":"(off)");log("  ERR no entry "+t+" in "+s.join("|"));return 10;}
                if(hit->menu())m=hit->menu();
                else{const QPointer<QAction> k(hit);for(auto *w:QApplication::topLevelWidgets())if(qobject_cast<QMenu*>(w)&&w->isVisible())w->close();later(0,[k]{if(k)k->trigger();});}
            }
            return 500;}
        if(c=="entries"){QStringList s;if(auto *m=qobject_cast<QMenu*>(QApplication::activePopupWidget()))for(auto *x:m->actions())if(!x->isSeparator())s<<x->text()+(x->isEnabled()?"":"(off)");log("  entries "+s.join("|"));return 1;}
        if(c=="type"){auto *f=QApplication::focusWidget();if(!f){log("  ERR nothing to type in");return 1;}QInputMethodEvent e;e.setCommitString(a);QApplication::sendEvent(f,&e);return 350;}
        if(c=="fields"){if(auto *d=QApplication::activeModalWidget())for(auto *l:d->findChildren<QLineEdit*>())log("  field "+l->text());return 1;}
        if(c=="clear"){if(auto *f=qobject_cast<QLineEdit*>(QApplication::focusWidget()))f->selectAll();return 1;}
        if(c=="wheel"){if(auto *w=named("PenDotShelf.canvas")){const QPointF p=QRectF(w->rect()).center();QWheelEvent e(p,w->mapToGlobal(p),QPoint(),QPoint(0,a.toInt()),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(w,&e);}return 200;}
        if(c=="size"){for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher")){const auto n=a.split(' ');w->showNormal();w->resize(n[0].toInt(),n.value(1).toInt());}return 700;}
        if(c=="activate"){for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher")){QEvent d(QEvent::WindowDeactivate),e(QEvent::WindowActivate);QApplication::sendEvent(w,&d);QApplication::sendEvent(w,&e);}return 700;}
        if(c=="disk"){const auto n=a.split(" -> ");if(!QDir().rename(dir+"/"+n[0],dir+"/"+n.value(1)))log("  ERR rename "+a);return 50;}
        if(c=="drop"){   // a file dragged in from outside
            auto *w=named("PenDotShelf.canvas");if(!w){log("  ERR no canvas");return 1;}
            later(0,[=,this]{QMimeData d;d.setUrls({QUrl::fromLocalFile(QDir::isAbsolutePath(a)?a:dir+"/"+a)});const QPointF p=QRectF(w->rect()).center();
                QDragEnterEvent e(p.toPoint(),Qt::CopyAction,&d,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(w,&e);log(QString("  drop taken=%1").arg(e.isAccepted()));
                if(e.isAccepted()){QDropEvent f(p,Qt::CopyAction,&d,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(w,&f);}});
            return 1500;}
        if(c=="file"){auto *d=QApplication::activeModalWidget();auto *l=d?d->findChild<QLineEdit*>("fileNameEdit"):nullptr;if(l){l->setText(QDir::isAbsolutePath(a)?a:dir+"/"+a);later(0,[d]{QMetaObject::invokeMethod(d,"accept");});}else log("  ERR no file dialog");return 1500;}
        if(c=="grab"){for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher")&&w->isVisible()){QPixmap m=w->grab();if(auto *d=QApplication::activeModalWidget();d&&d!=w){QPainter q(&m);q.drawPixmap(d->geometry().topLeft()-w->geometry().topLeft(),d->grab());}if(auto *d=QApplication::activePopupWidget()){QPainter q(&m);q.drawPixmap(d->geometry().topLeft()-w->geometry().topLeft(),d->grab());}m.save(dir+"/"+a+".png");}return 50;}
        if(c=="first"){   // ms from the command that opens the shelf to its first picture, then to the notes being listed
            struct Paint:QObject{QElapsedTimer t;std::function<void(QString)> log;bool seen=false;
                bool eventFilter(QObject *o,QEvent *e)override{if(!seen&&e->type()==QEvent::Paint&&o->objectName()=="PenDotShelf.canvas"){seen=true;log(QString("  first paint %1").arg(t.elapsed()));}return false;}};
            auto *f=new Paint;f->setParent(qApp);f->log=log;qApp->installEventFilter(f);
            for(auto *w:QApplication::topLevelWidgets())if(w->inherits("MainWindow")&&w->isVisible())for(auto *x:w->actions())if(x->objectName()=="navigation.launcher"){later(0,[=]{f->t.start();x->trigger();});return 1500;}
            log("  ERR no window");return 1;}
        if(c=="roll"){   // longest stop of the event loop while scrolling from top to bottom
            auto *w=named("PenDotShelf.canvas");if(!w){log("  ERR no canvas");return 1;}
            auto *t=new QTimer(w);auto last=std::make_shared<QElapsedTimer>();auto worst=std::make_shared<qint64>(0);auto n=std::make_shared<int>(0);last->start();
            QObject::connect(t,&QTimer::timeout,w,[=,this]{*worst=qMax(*worst,last->elapsed());last->start();
                const QPointF p=QRectF(w->rect()).center();QWheelEvent e(p,w->mapToGlobal(p),QPoint(),QPoint(0,-240),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(w,&e);
                if(++*n==120){t->stop();log(QString("  worst gap %1").arg(*worst));}});
            t->start(16);return 4500;}
        log("  ERR unknown @"+c);return 1;
    }
};
