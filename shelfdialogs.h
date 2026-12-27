#pragma once
#include "library.h"
#include "motion.h"
#include "shelficons.h"
#include <QButtonGroup>
#include <QCollator>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <memory>
#include <optional>

namespace Shelf {
class FolderTree:public QTreeWidget {
    // The branch and the name are separate cells; one shape behind both keeps the row whole.
    void backdrop(QPainter *p,const QRect &r,const QModelIndex &index)const{
        if(!selectionModel()->isSelected(index))return;
        const auto c=Colors::current();
        p->save();p->setClipRect(r);p->setRenderHint(QPainter::Antialiasing);p->setPen(Qt::NoPen);p->setBrush(plain?c.hover:c.card);
        p->drawRoundedRect(QRect(0,r.y(),viewport()->width(),r.height()),6,6);
        p->restore();
    }
    void drawRow(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
        backdrop(p,QRect(0,option.rect.y(),viewport()->width(),option.rect.height()),index);
        QTreeWidget::drawRow(p,option,index);
    }
    void drawBranches(QPainter *p,const QRect &r,const QModelIndex &index)const override{
        const auto c=Colors::current();
        const int step=qMax(indentation(),1),x=r.right()-step/2;
        backdrop(p,r,index);   // covers the accent bar Windows puts there
        p->save();p->setPen(c.line);
        for(int i=x-step;i>=r.left();i-=step)p->drawLine(i,r.top(),i,r.bottom());
        if(model()->hasChildren(index))
            p->drawPixmap(x-8,r.center().y()-8,glyph(isExpanded(index)?"down":"next",c.sub,16,devicePixelRatioF()));
        p->restore();
    }
public:
    bool plain=false;   // on a card, where the card colour would not show
    using QTreeWidget::QTreeWidget;
};
class Menu final:public QMenu {
    // A style sheet has no way to colour one item.
    void paintEvent(QPaintEvent *e)override{
        QMenu::paintEvent(e);
        const auto c=Colors::current();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for(auto *a:actions())if(a->property("warning").toBool()){
            const auto r=actionGeometry(a);
            p.setPen(Qt::NoPen);p.setBrush(activeAction()==a?c.hover:c.card);p.drawRoundedRect(r,4,4);
            p.setPen(c.warn);p.drawText(r.adjusted(20,0,-20,0),Qt::AlignVCenter,a->text());
        }
    }
public:
    using QMenu::QMenu;
};
// Dims the shelf behind a dialog, so a white card does not melt into white pages.
class Veil final:public QWidget {
    qreal opacity=0;
    void paintEvent(QPaintEvent *)override{
        QPainter(this).fillRect(rect(),QColor(0,0,0,qRound(opacity*(Colors::current().dark()?120:64))));
    }
    bool eventFilter(QObject *o,QEvent *e)override{
        if(e->type()==QEvent::Resize)setGeometry(static_cast<QWidget*>(o)->rect());
        return false;
    }
public:
    explicit Veil(QWidget *parent):QWidget(parent){
        parent->installEventFilter(this);setGeometry(parent->rect());show();
        animate(this,"PenDotVeil",0,1,150,[this](qreal t){opacity=t;update();});
    }
};

inline QHash<QString,QTreeWidgetItem*> fillTree(QTreeWidget *tree,QList<Folder> folders,std::function<bool(QString)> allowed={}){
    tree->clear();
    QCollator order{QLocale(QLocale::Chinese)};
    order.setNumericMode(true);
    std::sort(folders.begin(),folders.end(),[&](const Folder &a,const Folder &b){
        const auto x=a.path.count('/'),y=b.path.count('/');
        return x==y?order(a.name,b.name):x<y;
    });
    QHash<QString,QTreeWidgetItem*> items;
    const auto dpr=tree->devicePixelRatioF();
    if(allowed){
        auto *home=new QTreeWidgetItem(tree,QStringList{"书架"});
        home->setIcon(0,icon("all",Colors::current().sub,16,dpr));
        home->setDisabled(!allowed({}));
        items.insert({},home);
    }
    for(const auto &f:std::as_const(folders)){
        const auto up=f.path.contains('/')?f.path.section('/',0,-2):QString();
        auto *v=new QTreeWidgetItem(items.value(up,tree->invisibleRootItem()),QStringList{f.name});
        const auto key=f.path.section('/',0,0);
        const int colour=f.colour<0?autoInk(key):f.colour;
        v->setIcon(0,icon("folder",folderInk(colour),14,dpr));
        v->setData(0,Qt::UserRole,f.path);
        v->setDisabled(allowed&&!allowed(f.path));
        items.insert(f.path,v);
    }
    return items;
}

namespace DialogDetail {
inline const QStringList colours{"自动","蓝","绿","橙","紫","金","灰","红","青"};

inline PaperLook paperLook(){
    QSettings app(penDotOrganization(),"App");
    const bool dark=Colors::current().dark();
    return {QColor(app.value("background/color",dark?"#2b2b2b":"#ffffff").toString()),
            QColor(app.value("background/gridColor",dark?"#404040":"#c8c8c8").toString()),
            app.value("background/gridSpacing",32).toInt(),app.value("background/lineSpacing",32).toInt()};
}

class Sample final:public QAbstractButton {
    Paper paper;
    bool dark=Colors::current().dark();
    PaperLook look=paperLook();
    void paintEvent(QPaintEvent *)override{
        const auto c=Colors::current();
        if(dark!=c.dark()){dark=c.dark();look=paperLook();}
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(isChecked()||hasFocus()?c.text:c.line,isChecked()?2:1,hasFocus()?Qt::DashLine:Qt::SolidLine));
        p.setBrush(underMouse()?c.hover:isChecked()?c.bg:c.card);
        p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),6,6);
        const bool canvas=paper==Paper::Canvas;
        const QRectF sheet(width()/2.-(canvas?32:21),canvas?14:9,canvas?64:42,canvas?46:56);
        p.setPen(QPen(canvas?c.sub:c.line,1,canvas?Qt::DashLine:Qt::SolidLine));
        p.setBrush(look.paper);
        p.drawRoundedRect(sheet,2,2);
        if(paper==Paper::Lines||paper==Paper::Grid){
            p.setPen(QPen(look.line,1));
            const int step=qBound(4,(paper==Paper::Grid?look.grid:look.lines)/4,16);
            for(int y=step;y<sheet.height();y+=step)p.drawLine(sheet.topLeft()+QPointF(0,y),sheet.topRight()+QPointF(0,y));
            if(paper==Paper::Grid)for(int x=step;x<sheet.width();x+=step)
                p.drawLine(sheet.topLeft()+QPointF(x,0),sheet.bottomLeft()+QPointF(x,0));
        }
        p.setPen(c.text);
        p.drawText(QRect(0,66,width(),26),Qt::AlignCenter,text());
    }
public:
    Sample(QWidget *parent,Paper kind,QString label):QAbstractButton(parent),paper(kind){
        setText(label);setAccessibleName(label);setCheckable(true);setFixedHeight(96);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setAttribute(Qt::WA_Hover);
    }
};

class SizeChoice final:public QComboBox {
    void paintEvent(QPaintEvent *e)override{
        QComboBox::paintEvent(e);
        QPainter p(this);
        p.drawPixmap(width()-26,(height()-16)/2,glyph("down",Colors::current().sub,16,devicePixelRatioF()));
    }
public:
    using QComboBox::QComboBox;
};

class Dialog:public QDialog {
protected:
    QLabel *reason=nullptr;
private:
    std::unique_ptr<Veil> veil;
    void theme(){
        const auto c=Colors::current();
        const auto css=QStringLiteral(
            "QDialog{background:transparent;}"
            "QWidget{font:13px 'Microsoft YaHei UI';color:%1;}"
            "QLabel{background:transparent;border:none;}QLabel[heading=true]{font-size:16px;font-weight:600;}"
            "QLabel[warning=true],QPushButton[warning=true]{color:%2;}"
            "QLineEdit,QPushButton,QComboBox,QTreeWidget,QComboBox QAbstractItemView{"
            "background:%3;border:1px solid %4;border-radius:6px;padding:0 10px;color:%1;}"
            "QLineEdit{font-size:14px;selection-background-color:%5;selection-color:%1;}"
            "QLineEdit:focus,QComboBox:focus,QTreeWidget:focus{border-color:%6;}"
            "QPushButton{padding:0 14px;}QPushButton[chip=true]{padding:0;}"
            "QPushButton:hover,QPushButton:pressed,QTreeWidget::item:hover{background:%5;}"
            "QPushButton:checked{background:%7;border-color:%1;}"
            "QPushButton:focus{border:1px dashed %1;}"
            "QPushButton[primary=true]{background:%1;color:%8;border-color:%1;}"
            "QPushButton[primary=true]:hover{background:%9;}"
            "QPushButton[primary=true]:focus{border:1px dashed %8;}"
            "QComboBox::drop-down{border:0;width:28px;}QComboBox::down-arrow{image:none;}"
            "QTreeWidget,QComboBox QAbstractItemView{padding:4px;outline:none;selection-background-color:%5;selection-color:%1;}"
            "QTreeWidget::item,QComboBox QAbstractItemView::item{height:36px;border-radius:4px;}"
            "QTreeWidget{show-decoration-selected:0;}QTreeWidget::item:selected{color:%1;background:transparent;}"
            "QComboBox:disabled,QPushButton:disabled,QTreeWidget::item:disabled{color:%9;background:%7;border-color:%4;}")
            .arg(c.text.name(),c.warn.name(),c.card.name(),c.line.name(),c.hover.name(),c.accent.name(),
                 c.bg.name(),c.primaryText.name(),c.sub.name());
        if(css!=styleSheet()){
            setStyleSheet(css);
            if(auto *tree=findChild<QTreeWidget*>("PenDotMove.tree");tree&&tree->topLevelItemCount())
                tree->topLevelItem(0)->setIcon(0,Shelf::icon("all",c.sub,16,devicePixelRatioF()));
        }
    }
    void changeEvent(QEvent *e)override{
        QDialog::changeEvent(e);
        if(e->type()==QEvent::ApplicationPaletteChange||e->type()==QEvent::PaletteChange)theme();
    }
    void showEvent(QShowEvent *e)override{
        QDialog::showEvent(e);
        if(!e->spontaneous())appear(this,150,6);
    }
    void paintEvent(QPaintEvent *)override{
        const auto c=Colors::current();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(c.card);p.setPen(c.frame);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),10,10);
    }
public:
    QVBoxLayout *body=new QVBoxLayout(this);
    QLineEdit *name=nullptr;
    Dialog(QWidget *parent,QString id,QString title):QDialog(parent,Qt::Dialog|Qt::FramelessWindowHint){
        setObjectName(id);setWindowTitle(title);setAccessibleName(title);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedWidth(448);body->setContentsMargins(24,22,24,22);body->setSpacing(10);
        connect(QGuiApplication::styleHints(),&QStyleHints::colorSchemeChanged,this,&Dialog::theme);
        if(parent&&!parent->isWindow())veil.reset(new Veil(parent));
        theme();
        label(title)->setProperty("heading",true);
        body->addSpacing(4);
    }
    QLabel *label(QString text){
        auto *l=new QLabel(text,this);l->setTextFormat(Qt::PlainText);l->setWordWrap(true);
        body->addWidget(l);return l;
    }
    QHBoxLayout *row(){
        auto *r=new QHBoxLayout;r->setSpacing(8);body->addLayout(r);return r;
    }
    void input(QString initial,QString placeholder){
        name=new QLineEdit(initial,this);
        name->setObjectName(objectName()+".name");name->setAccessibleName("名字");
        name->setPlaceholderText(placeholder);name->setFixedHeight(36);
        body->addWidget(name);
        name->setFocus();name->selectAll();
        reason=label({});reason->setProperty("warning",true);reason->hide();
        connect(name,&QLineEdit::textChanged,reason,&QWidget::hide);
    }
    template<class Button=QPushButton> Button *button(QString suffix,QString text){
        auto *b=new Button(text,this);
        b->setObjectName(objectName()+'.'+suffix);b->setAccessibleName(text);
        b->setFixedHeight(36);b->setAutoDefault(false);
        return b;
    }
    QButtonGroup *chips(QString title){
        label(title);auto *r=row();auto *group=new QButtonGroup(this);
        for(int i=0;i<colours.size();++i){
            auto *b=button("colour."+QString::number(i),colours[i]);
            b->setCheckable(true);b->setProperty("chip",true);
            if(i){
                b->setText({});b->setToolTip(colours[i]);
                b->setIcon(icon("swatch",ink(i-1),22,devicePixelRatioF()));b->setIconSize({22,22});
            }
            b->setFixedWidth(i?36:48);r->addWidget(b);group->addButton(b,i);
        }
        group->button(0)->setChecked(true);
        return group;
    }
    QPushButton *buttons(QString title,bool warning=false,QPushButton *extra=nullptr,QString suffix="ok"){
        body->addSpacing(8);auto *r=row();
        auto *cancel=button("cancel","取消"),*ok=button(suffix,title);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        if(extra)r->addWidget(extra);
        r->addStretch();r->addWidget(cancel);r->addWidget(ok);
        ok->setProperty(warning?"warning":"primary",true);
        (warning?cancel:ok)->setDefault(true);
        if(warning)cancel->setFocus();
        return ok;
    }
    Outcome submit(QPushButton *ok,std::function<Outcome(QString)> apply){
        Outcome result;
        connect(ok,&QPushButton::clicked,this,[&]{
            const auto value=name->text().trimmed();
            if(!value.isEmpty()&&!LibraryFiles::valid(value)){
                reason->setText(LibraryFiles::reserved(value)?"这是系统保留名，请换一个名字。":
                    value.startsWith('.')||value.endsWith('.')?"名称不能以点开头或结尾。":"名称中有不能使用的字符。");
            }else{
                ok->setEnabled(false);result=apply(value);ok->setEnabled(true);
                if(result.ok){accept();return;}
                reason->setText(result.error);
            }
            reason->show();adjustSize();name->setFocus();name->selectAll();
        });
        return exec()==Accepted?result:Outcome{};
    }
};
} // namespace DialogDetail

inline void colourMenu(QMenu *menu,int current,std::function<void(int)> apply){
    for(int i=-1;i<8;++i){
        auto *action=menu->addAction(DialogDetail::colours.at(i+1));
        if(i>=0)action->setIcon(icon("swatch",ink(i),16,menu->devicePixelRatioF()));
        action->setCheckable(true);action->setChecked(i==current);
        QObject::connect(action,&QAction::triggered,menu,[=]{apply(i);});
    }
}

inline bool ask(QWidget *parent,QString message,QString action){
    DialogDetail::Dialog d(parent,"PenDotAsk",action);
    d.label(message);
    QObject::connect(d.buttons(action,true),&QPushButton::clicked,&d,&QDialog::accept);
    return d.exec()==QDialog::Accepted;
}

inline Outcome nameDialog(QWidget *parent,QString initial,bool newFolder,std::function<Outcome(QString,int)> apply){
    DialogDetail::Dialog d(parent,"PenDotName",newFolder?"新建文件夹":"重命名");
    d.input(initial,newFolder?"文件夹名称":"名字");
    auto *group=newFolder?d.chips("颜色"):nullptr;
    return d.submit(d.buttons(newFolder?"新建":"确定"),[&](QString name){
        if(name.isEmpty())return LibraryFiles::error("请输入名字。");
        if(newFolder&&LibraryFiles::bundle(name))return LibraryFiles::error("文件夹名称不能以 .snb 结尾。");
        return apply(name,group?group->checkedId()-1:-1);
    });
}

inline Outcome newNoteDialog(QWidget *parent,std::function<Outcome(QString,Paper,QSizeF,int,PaperLook)> create){
    DialogDetail::Dialog d(parent,"PenDotNewNote","新建笔记");
    QSettings prefs(preferencesPath(),QSettings::IniFormat);
    d.input({},"未命名");
    d.label("纸张");
    auto *samples=d.row();
    auto *group=new QButtonGroup(&d);
    const QStringList ids{"lines","grid","blank","canvas"},labels{"横线","方格","空白","画布"};
    const Paper kinds[]{Paper::Lines,Paper::Grid,Paper::Blank,Paper::Canvas};
    for(int i=0;i<4;++i){
        auto *b=new DialogDetail::Sample(&d,kinds[i],labels[i]);
        b->setObjectName("PenDotNewNote."+ids[i]);group->addButton(b,i);samples->addWidget(b,1);
    }
    auto *row=d.row();
    auto *size=new DialogDetail::SizeChoice(&d);
    size->setObjectName("PenDotNewNote.size");size->setAccessibleName("大小");size->setFixedHeight(36);
    size->setView(new QListView(size));size->addItems({"A4","A5","B5","Letter"});
    size->setCurrentText(prefs.value("shelf/size","A4").toString());
    auto *wide=d.button("landscape","横向");wide->setCheckable(true);
    wide->setChecked(prefs.value("shelf/landscape",false).toBool());
    row->addWidget(size,1);row->addWidget(wide);
    QObject::connect(group->button(3),&QAbstractButton::toggled,size,&QWidget::setDisabled);
    QObject::connect(group->button(3),&QAbstractButton::toggled,wide,&QWidget::setDisabled);
    group->button(qMax(0,ids.indexOf(prefs.value("shelf/paper","lines").toString())))->setChecked(true);
    auto *spine=d.chips("书脊颜色");
    return d.submit(d.buttons("创建并打开",false,nullptr,"create"),[&](QString name){
        const QSizeF sizes[]{{794,1123},{559,794},{665,945},{816,1056}};
        auto dimensions=sizes[size->currentIndex()];
        if(wide->isChecked())dimensions.transpose();
        const auto out=create(name.isEmpty()?QString("未命名"):name,kinds[group->checkedId()],dimensions,
                              spine->checkedId()-1,DialogDetail::paperLook());
        if(out.ok){
            prefs.setValue("shelf/paper",ids[group->checkedId()]);
            prefs.setValue("shelf/size",size->currentText());prefs.setValue("shelf/landscape",wide->isChecked());
        }
        return out;
    });
}

inline std::optional<QString> moveDialog(QWidget *parent,QString root,QList<Folder> folders,QString initial,
        std::function<bool(QString)> allowed,std::function<Outcome(QString,QString,int)> createFolder){
    DialogDetail::Dialog d(parent,"PenDotMove","移动到");
    auto *tree=new FolderTree(&d);
    tree->plain=true;
    tree->setObjectName("PenDotMove.tree");tree->setAccessibleName("目标文件夹");
    tree->setHeaderHidden(true);tree->setUniformRowHeights(true);tree->setFixedHeight(296);
    tree->setEditTriggers(QAbstractItemView::NoEditTriggers);tree->setIndentation(20);
    d.body->addWidget(tree);
    auto *add=d.button("newFolder","新建文件夹"),*ok=d.buttons("移动",false,add);
    auto select=[&](const QString &path){
        auto items=fillTree(tree,folders,allowed);
        auto *item=items.value(path,items.value({}));
        if(item->isDisabled())item=items.value({});
        tree->expandAll();tree->setCurrentItem(item);tree->scrollToItem(item);tree->setFocus();
    };
    auto destination=[&]{return tree->currentIndex().data(Qt::UserRole).toString();};
    QObject::connect(tree,&QTreeWidget::currentItemChanged,&d,[add,ok](QTreeWidgetItem *v){
        const bool enabled=v&&!v->isDisabled();
        add->setEnabled(enabled);ok->setEnabled(enabled);
    });
    QObject::connect(ok,&QPushButton::clicked,&d,&QDialog::accept);
    QObject::connect(add,&QPushButton::clicked,&d,[&]{
        const auto up=destination();
        int colour=-1;
        const auto out=nameDialog(&d,{},true,[&](QString name,int c){
            colour=c;return createFolder(up,name,c);
        });
        if(out.ok){
            const auto path=QDir(root).relativeFilePath(out.paths.value(0));
            folders<<Folder{path,LibraryFiles::leaf(path),colour};
            select(path);
        }
    });
    select(initial);
    if(d.exec()!=QDialog::Accepted||!allowed(destination()))return {};
    return destination();
}
} // namespace Shelf
