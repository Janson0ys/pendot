#pragma once
#include "shelfdialogs.h"
#include "theme.h"
#include "addpage.h"
#include "notebooks.h"
#include <QBitArray>

static QString parsePageRange(const QString &text,QBitArray &selected){
    static const QRegularExpression range(R"(^\s*([0-9]+)(?:\s*[\p{Pd}−~～〜]\s*([0-9]+))?\s*$)");
    const int total=selected.size();
    selected.fill(false);
    for(const auto &part:text.split(QRegularExpression("[,，、]"))){
        const auto m=range.match(part);
        if(!m.hasMatch())return "页码写成 3-7, 12 这样";
        const int a=m.captured(1).toInt(),b=m.hasCaptured(2)?m.captured(2).toInt():a;
        if(a<1||a>total||b<1||b>total)
            return QString("只有 %1 页，没有第 %2 页").arg(total).arg(m.captured(a<1||a>total?1:2));
        selected.fill(true,qMin(a,b)-1,qMax(a,b));
    }
    return {};
}

static QString pageRanges(const QBitArray &selected){
    QStringList ranges;
    for(int i=0;i<selected.size();++i)if(selected.testBit(i)){
        const int first=i+1;
        while(i+1<selected.size()&&selected.testBit(i+1))++i;
        ranges<<(first==i+1?QString::number(first):QString("%1-%2").arg(first).arg(i+1));
    }
    return ranges.join(',');
}

static QString pdfDirectory(const QString &chosen={}){
    QSettings app(penDotOrganization(),"App");
    const auto key="FileDialogs/lastOpenDirectory";
    if(!chosen.isEmpty())app.setValue(key,QFileInfo(chosen).absolutePath());
    const auto dir=app.value(key).toString();
    return dir.isEmpty() || !QDir(dir).exists()?QDir::homePath():dir;
}

class InsertPdfDialog final:public Shelf::DialogDetail::Dialog {
public:
    int at=0;
    QString pages;
    InsertPdfDialog(QWidget *parent,QString path,int total,int current,int rows):Dialog(parent,"PenDotInsertPdf","插入 PDF"){
        auto *veil=new Shelf::Veil(parent);
        connect(this,&QDialog::finished,veil,&QWidget::hide);
        connect(this,&QObject::destroyed,veil,&QObject::deleteLater);
        const auto c=Shelf::Colors::current();
        const auto secondary="color:"+c.sub.name();
        body->setSpacing(8);
        auto *info=row();info->setSpacing(16);
        auto *file=new QLabel(this),*number=new QLabel(QString("共 %1 页").arg(total),this);
        file->setTextFormat(Qt::PlainText);file->setStyleSheet("font-size:14px;");number->setStyleSheet(secondary);
        info->addWidget(file,1);info->addWidget(number);
        file->ensurePolished();
        file->setText(file->fontMetrics().elidedText(QFileInfo(path).fileName(),Qt::ElideMiddle,400-info->spacing()-number->sizeHint().width()));
        body->addSpacing(8);label("页码")->setStyleSheet(secondary);
        input({},"留空就是全部，也可以写 3-7, 12");
        name->setObjectName(objectName()+".pages");name->setAccessibleName("页码");
        reason->setStyleSheet("font-size:12px;");
        connect(name,&QLineEdit::textChanged,this,[this]{
            if(!name->styleSheet().isEmpty()){name->setStyleSheet({});adjustSize();}
        });
        body->addSpacing(8);label("放在哪里")->setStyleSheet(secondary);
        auto place=[&](QString id,QString text,int position,QByteArray lines){
            const bool main=id=="after";
            auto *b=button<PenButton>(id,text);
            b->setFocusPolicy(Qt::TabFocus);b->setAutoDefault(true);b->setProperty("primary",main);b->setFixedHeight(main?48:42);
            b->setStyleSheet(QString("QPushButton{text-align:left;padding-left:43px;font-size:14px;%1}").arg(main?"font-weight:600;":""));
            // Paths from design/insert/icons, sharing the same stroke and view box.
            auto svg=R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d=")"+lines+R"("/></svg>)";
            auto *icon=new QLabel(b);
            icon->setAttribute(Qt::WA_TransparentForMouseEvents);icon->setGeometry(14,(b->height()-20)/2,20,20);
            icon->setPixmap(tintedSvg(svg,main?c.primaryText:QColor(c.dark()?0xb4b8be:0x43484f),{20,20},devicePixelRatioF()));
            connect(b,&QPushButton::clicked,this,[this,position,total]{
                QBitArray selected(total);
                const auto text=name->text().trimmed();
                const auto error=text.isEmpty()?QString():parsePageRange(text,selected);
                if(error.isEmpty()){
                    pages=text.isEmpty() || selected.count(true)==total?"all":pageRanges(selected);
                    at=position;accept();return;
                }
                reason->setText(error);reason->show();adjustSize();name->setFocus();
                name->setStyleSheet("QLineEdit{border-color:"+Shelf::Colors::current().warn.name()+";}");
            });
            return b;
        };
        auto *after=place("after",QString("第 %1 页后面").arg(current+1),current+1,"M4 5H20M4 12H10M7.5 9.5L10 12 7.5 14.5M14 12H20M4 19H20");
        body->addWidget(after);after->setDefault(true);after->ensurePolished();
        auto *hint=new QLabel("当前页",after);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        hint->setStyleSheet(c.dark()?"font-size:12px;color:#5A6068;":"font-size:12px;color:#A4A9B0;");
        hint->setGeometry(54+after->fontMetrics().horizontalAdvance(after->text()),0,80,48);
        auto *ends=row();
        ends->addWidget(place("front","最前面",0,"M4 6H10M7.5 3.5L10 6 7.5 8.5M14 6H20M4 13H20M4 18.5H20"),1);
        if(current+1<rows)ends->addWidget(place("back","最后面",rows,"M4 5.5H20M4 11H20M4 18H10M7.5 15.5L10 18 7.5 20.5M14 18H20"),1);
        auto *cancel=button<PenButton>("cancel","取消");
        cancel->setMinimumWidth(92);cancel->setFocusPolicy(Qt::TabFocus);cancel->setAutoDefault(true);
        cancel->setStyleSheet(QString("QPushButton{border:none;background:%1;}QPushButton:hover{background:%2;}QPushButton:pressed{background:%3;}")
            .arg(c.dark()?"#17181A":"#D9DCE1",c.dark()?"#202226":"#C9CCD1",c.dark()?"#121315":"#B8BDC6"));
        body->addSpacing(12);body->addWidget(cancel,0,Qt::AlignRight);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        setFocus(); // Dialog::input focuses the edit. Keep Enter's default without focusing a control.
    }
};

struct PageState {
    int rows=0,current=-1;
    explicit PageState(QWidget *win){
        auto *list=pageList(win);
        if(auto *m=list?list->model():nullptr){
            rows=m->rowCount();
            for(int i=0;i<rows;++i)if(m->index(i,0).data(Qt::UserRole+3).toBool()){current=i;break;}
        }
    }
    int *checked(QWidget *view)const{
        // Only the launcher-pinned build has currentPageIndex at this offset.
        if(current<0 || current>=rows || !view->inherits("DocumentViewport"))return nullptr;
        auto *index=reinterpret_cast<int*>(reinterpret_cast<char*>(view)+384);
        return *index==current?index:nullptr;
    }
};

// The host consults currentPageIndex just after its private range dialog returns.
class PdfRange final:public QObject {
    QPointer<QWidget> win,view;
    const int rows,at;
    const QString pages;
    bool seen=false;
    int *patched=nullptr;
    int original=-1;
    bool current()const{return win && view && activePaper(win)==view;}
    void restore(){
        if(view && original>=0){
            if(patched)*patched=original;
            else if(at>0)scroll(view,original);
        }
        original=-1;
    }
    void confirm(QDialog *d){
        auto *line=d->findChild<QLineEdit*>();
        if(!line || !current() || !win->isVisible())return;
        line->setMaxLength(qMax(line->maxLength(),int(pages.size())));
        line->setText(pages);
        for(auto *b:d->findChildren<QPushButton*>())if(b->isDefault() && b->isEnabled()){
            const PageState state(win);
            if(state.rows!=rows || state.current<0)return;
            original=state.current;
            patched=state.checked(view);
            if(patched)*patched=at-1;
            else if(!at || !scroll(view,at-1) || !current() || PageState(win).current!=at-1)return;
            b->click();
            return;
        }
    }
    bool eventFilter(QObject *o,QEvent *e)override{
        if((e->type()!=QEvent::Polish && e->type()!=QEvent::Show) || !win || o->parent()!=win)return false;
        if(o->inherits("QMessageBox")){seen=true;restore();} // No negative page in a nested error loop.
        if(seen || !o->inherits("PageRangeSelectDialog"))return false;
        QPointer<QDialog> d=static_cast<QDialog*>(o);
        d->setAttribute(Qt::WA_DontShowOnScreen);
        if(e->type()!=QEvent::Show)return false;
        seen=true;
        QTimer::singleShot(0,this,[this,d]{
            if(d)confirm(d);
            if(d && d->isVisible()){restore();d->reject();}
        });
        return false;
    }
public:
    PdfRange(QWidget *v,int n,int position,const QString &range):
        win(v->window()),view(v),rows(n),at(position),pages(range){}
    static bool scroll(QWidget *v,int page){
        return QMetaObject::invokeMethod(v,"scrollToPage",Qt::DirectConnection,Q_ARG(int,page));
    }
    int insert(const QString &path){
        qApp->installEventFilter(this);
        QMetaObject::invokeMethod(win,"addPagesFromPdf",Qt::DirectConnection,Q_ARG(QString,path));
        qApp->removeEventFilter(this);
        // Another process can switch tabs in the native loop. A different tab's
        // row count must never be grounds for deleting a potentially live PDF.
        if(original>=0 && win && view && !current()){
            if(patched && *patched<0)*patched=original;
            view->setProperty("pdImported",true);
            return -1;
        }
        const int added=current() && original>=0?PageState(win).rows-rows:0;
        if(added<=0){restore();return 0;}
        if(patched && (*patched<0 || *patched>=rows+added))*patched=at;
        view->setProperty("pdImported",true);
        return added;
    }
};

class PageActions final:public QObject {
    Q_OBJECT
    QPointer<QAction> shortcut;
    bool busy=false,cleared=false;
    static bool identical(const QString &a,const QString &b){
        QFile x(a),y(b);
        if(x.size()!=y.size() || !x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly))return false;
        while(!x.atEnd()){
            const auto block=x.read(1024*1024);
            if(block.isEmpty() || block!=y.read(block.size()))return false;
        }
        return y.atEnd() && x.error()==QFile::NoError && y.error()==QFile::NoError;
    }
    static QString store(QWidget *v,const QString &path,QString &copy){
        using namespace Shelf::LibraryFiles;
        auto *index=NotebookIndex::of(v->window());
        const QString dir=index?index->folder(v):QString();
        if(dir.isEmpty())return path;
        for(const auto &f:QDir(dir).entryInfoList({"*.pdf"},QDir::Files|QDir::Hidden|QDir::NoSymLinks))
            if(identical(path,f.filePath()))return f.filePath();
        const auto target=dir+"/source-"+uuid()+".pdf";
        if(!QFile::copy(path,target))return {};
        copy=target;
        return writableCopy(copy)?copy:QString();
    }
    static bool ask(QWidget *v,QDialog *d,auto read){
        QPointer<QDialog> alive=d;
        connect(v,&QObject::destroyed,d,&QDialog::reject);
        const bool ok=d->exec()==QDialog::Accepted && alive;
        if(ok)read();
        delete alive.data();
        return ok;
    }
    void insert(QPointer<QWidget> win,QStringList paths={}){
        if(busy || !win || !win->isVisible())return;
        QScopedValueRollback guard(busy,true);
        QPointer<QWidget> v=activePaper(win);
        if(!v)return;
        if(!PageState(win).rows){toast(win,"画布没有页，放不进 PDF",2300);return;}
        // Another process can open a tab in either dialog's event loop.
        auto resume=[&]{
            if(!win || !win->isVisible() || !v || v->window()!=win)return false;
            if(activePaper(win)==v)return true;
            activatePaper(v);
            return win && v && activePaper(win)==v;
        };
        if(paths.isEmpty()){
            auto *picker=new QFileDialog(win,"插入 PDF",pdfDirectory(),"PDF (*.pdf)");
            picker->setFileMode(QFileDialog::ExistingFile);
            if(!ask(v,picker,[&]{paths=picker->selectedFiles();}))return;
            if(paths.isEmpty())return;
            pdfDirectory(paths.first());
        }
        while(!paths.isEmpty() && resume()){
            const auto path=paths.takeFirst();
            const int total=Shelf::pdfSizes(path).size();
            if(!total){toast(win,"这份 PDF 打不开，可能已损坏或需要密码",2600);return;}
            const PageState state(win);
            if(state.current<0){toast(win,"没能插入 PDF",2300);return;}
            auto *d=new InsertPdfDialog(win,path,total,state.current,state.rows);
            int at=0;
            QString pages;
            if(!ask(v,d,[&]{at=d->at;pages=d->pages;}) || !resume())return;
            QString copy;
            const auto local=store(v,path,copy);
            const int added=local.isEmpty()?0:PdfRange(v,state.rows,at,pages).insert(local);
            if(added<0){toast(win,"请在原笔记里核对插入结果",2500);return;}
            if(!added){
                if(!copy.isEmpty())Shelf::LibraryFiles::discardFile(copy);
                toast(win,local.isEmpty()?"PDF 没能存进这本笔记":"没能插入 PDF",2300);
                return;
            }
            const auto message=QString("已插入 %1 页").arg(added);
            if(!paths.isEmpty() && (!v || !PdfRange::scroll(v,at+added-1) || !win ||
               PageState(win).current!=at+added-1)){
                toast(win,message+"，未继续插入下一份 PDF",2500);return;
            }
            toast(win,message,2100);
        }
    }
private slots:
    void open(){
        auto *bar=qobject_cast<QWidget*>(sender());
        insert(bar?bar->window():QApplication::activeWindow());
    }
    void transferred(){sender()->setProperty("pdImported",true);}
    void undoChanged(bool available){if(!available)cleared=true;}
    void shifted(){
        auto *widget=qobject_cast<QWidget*>(sender());
        auto *win=widget?widget->window():QApplication::activeWindow();
        QPointer<QWidget> v=activePaper(win);
        if(!v || !v->property("pdImported").toBool())return;
        const PageState state(win);
        auto *index=state.checked(v);
        if(!index)return;
        cleared=false;
        auto observe=connect(v,SIGNAL(undoAvailableChanged(bool)),this,SLOT(undoChanged(bool)));
        // An invalid insert at -1 clears all position-based undo/redo entries before it fails.
        *index=-2;
        const bool invoked=QMetaObject::invokeMethod(win,"insertPageInDocument",Qt::DirectConnection);
        disconnect(observe);
        if(!v)return;
        *index=state.current;
        if(invoked)v->setProperty("pdImported",false);
        if(cleared)QTimer::singleShot(0,win,[win]{toast(win,"页的位置变了，之前的步骤不能再撤销",2500);});
    }
public:
    void attach(QWidget *v){
        connect(v,SIGNAL(pageTransferDropped(QString,QStringList,int)),this,SLOT(transferred()));
    }
    void install(QWidget *win){
        if(auto *bar=part(win,"PagePanelActionBar")){
            disconnect(bar,SIGNAL(addPdfPagesClicked()),win,nullptr);
            connect(bar,SIGNAL(addPdfPagesClicked()),this,SLOT(open()));
            connect(bar,SIGNAL(insertPageClicked()),this,SLOT(shifted()));
        }
        if(auto *panel=part(win,"PagePanel"))connect(panel,SIGNAL(pageDropped(int,int)),this,SLOT(shifted()));
        if(auto *a=action(win,"document.insert_page"))connect(a,&QAction::triggered,this,&PageActions::shifted,Qt::UniqueConnection);
        // ShortcutManager shares these actions across all notebook windows.
        if(auto *a=action(win,"file.open_pdf");a && a!=shortcut){
            shortcut=a;
            auto *manager=a->parent();
            disconnect(a,&QAction::triggered,manager && manager->inherits("ShortcutManager")?manager:nullptr,nullptr);
            connect(a,&QAction::triggered,this,&PageActions::open);
        }
    }
    bool watch(QObject *o,QEvent *e){
        if(e->type()==QEvent::Show && o->inherits("QMenu")){
            auto *menu=static_cast<QMenu*>(o);
            auto *win=menu->parentWidget();
            const auto items=menu->actions();
            if(win && win->inherits("MainWindow") && items.size()==5 && items[2]->isSeparator() &&
               items[3]->text().contains("PDF",Qt::CaseInsensitive)){
                auto *item=win->findChild<QAction*>("PenDotInsertAction",Qt::FindDirectChildrenOnly);
                if(!item){
                    item=new QAction("插入 PDF…",win);item->setObjectName("PenDotInsertAction");
                    connect(item,&QAction::triggered,win,[this,win]{insert(win);},Qt::QueuedConnection);
                }
                item->setShortcut(items[3]->shortcut());item->setEnabled(PageState(win).rows>0);
                menu->removeAction(items[3]);menu->insertAction(items[4],item);
            }
        }
        if(e->type()!=QEvent::Drop || !o->isWidgetType())return false;
        auto *w=static_cast<QWidget*>(o),*win=w->window();
        auto *drop=static_cast<QDropEvent*>(e);
        if(!win->inherits("MainWindow") || !drop->mimeData() || !drop->mimeData()->hasUrls())return false;
        QStringList pdf;
        QList<QUrl> keep;
        for(const auto &url:drop->mimeData()->urls()){
            if(url.isLocalFile() && url.toLocalFile().endsWith(".pdf",Qt::CaseInsensitive))pdf<<url.toLocalFile();
            else keep<<url;
        }
        if(pdf.isEmpty())return false;
        const auto pos=w->mapTo(win,drop->position());
        QPointer<QWidget> target=activePaper(win);
        if(auto *split=paperSplitter(win);split && split->count()==2){
            const int x=split->mapFrom(win,pos).x();
            auto *stack=qobject_cast<QStackedWidget*>(split->widget(x<split->widget(1)->x()?0:1));
            if(stack && stack->currentWidget())target=stack->currentWidget();
        }
        QPointer<QWidget> owner=win;
        if(!keep.isEmpty()){
            QMimeData data;data.setUrls(keep);
            QDropEvent rest(pos,drop->possibleActions(),&data,drop->buttons(),drop->modifiers());
            QCoreApplication::sendEvent(win,&rest);
        }
        drop->acceptProposedAction();
        if(!busy && owner && target)QTimer::singleShot(0,owner,[this,win,target,pdf]{
            if(busy || !target || target->window()!=win || !win->isVisible())return;
            if(!win->isActiveWindow())frontWindow(win);
            if(activePaper(win)==target || selectPaper(target))insert(win,pdf);
        });
        return true;
    }
};
#include "insertpdf.moc"
