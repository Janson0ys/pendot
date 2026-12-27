#pragma once
#include "icon.h"
#include <QBuffer>
#include <QImageReader>
#include <QSplitter>
#include <QStyleOptionButton>
#include <QTabBar>

static QList<QTabBar*> tabBars(QWidget *);
static QSplitter *paperSplitter(QWidget *);
static void mergeWindowsHere(QWidget *);

// Colours only. SpeedyNote tints its top bar and tabs with the Windows accent colour; here they
// turn grey and one blue is left for what is active. See DESIGN.md.
struct Look {
    QColor bar,hover,quiet,text,line,accent;
    static Look of(QWidget *w){
        bool dark=false;
        if(auto *bar=part(w->window(),"NavigationBar"))   // the title is white in SpeedyNote's own dark mode
            for(auto *b:bar->findChildren<QPushButton*>())if(b->styleSheet().contains("#ffffff"))dark=true;
        return dark?Look{0x141517,0x26282c,0xb4b8be,0xececec,0x4d4d4d,0x8ab4f8}
                   :Look{0xd9dce1,0xe6e8eb,0x43484f,0x1b1b1b,0xc9ccd1,0x1a73e8};
    }
    bool dark()const{return bar.lightness()<128;}
};

static QPixmap tintedSvg(QByteArray svg,const QColor &color,QSize size,qreal dpr){
    svg.replace("#000000",color.name().toLatin1());
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer,"svg");
    reader.setScaledSize(size*dpr);
    auto image=reader.read();
    image.setDevicePixelRatio(dpr);
    return QPixmap::fromImage(image);
}

class PenButton:public QPushButton {
    bool penDown=false;
    QElapsedTimer penUp;
protected:
    bool event(QEvent *e)override{
        const auto t=e->type();
        if(t==QEvent::TabletPress || t==QEvent::TabletMove || t==QEvent::TabletRelease){
            auto *pen=static_cast<QTabletEvent*>(e);
            if(t==QEvent::TabletPress)penDown=pen->button()==Qt::LeftButton;
            if(penDown){
                const bool inside=rect().contains(pen->position().toPoint());
                penDown=t!=QEvent::TabletRelease;
                setDown(penDown && inside);
                if(!penDown){penUp.start();if(inside)click();}
            }
            e->accept();return true;
        }
        if(t==QEvent::MouseButtonPress || t==QEvent::MouseButtonDblClick || t==QEvent::MouseButtonRelease){
            if(penDown || (penUp.isValid() && penUp.elapsed()<600 &&
                            static_cast<QMouseEvent*>(e)->source()!=Qt::MouseEventNotSynthesized)){
                e->accept();return true;
            }
        }
        if(penDown && (t==QEvent::Hide || t==QEvent::WindowDeactivate)){penDown=false;setDown(false);}
        return QPushButton::event(e);
    }
public:
    using QPushButton::QPushButton;
};

class MergeButton final:public PenButton {
    QPointer<QPushButton> sample;
    void paintEvent(QPaintEvent *e)override{
        if(!sample){QPushButton::paintEvent(e);return;}
        // Match the host's ActionButton stylesheet, with our own icon and input state.
        QStyleOptionButton opt;
        initStyleOption(&opt);
        QPainter p(this);
        sample->style()->drawControl(QStyle::CE_PushButton,&opt,&p,sample);
    }
public:
    explicit MergeButton(QPushButton *like):PenButton(like->parentWidget()),sample(like){
        setObjectName("PenDotMerge");
        setToolTip(QStringLiteral("合成一个窗口"));
        setAccessibleName(toolTip());
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setCursor(like->cursor());
        setFixedSize(like->size());
        setIconSize(like->iconSize());
        connect(this,&QAbstractButton::clicked,this,[this]{
            if(isVisible())mergeWindowsHere(window());
        },Qt::QueuedConnection);
    }
    static void refresh(QPushButton *button,bool dark){
        // Embedded from design/antigravity/toolbar/merge.svg, as in toolicons.h.
        QByteArray svg=R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
  <path d="M9 4H4a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h5" />
  <path d="M15 4h5a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-5" />
  <line x1="5.5" y1="12" x2="10" y2="12" />
  <path d="M7.5 9.5L10 12L7.5 14.5" />
  <line x1="18.5" y1="12" x2="14" y2="12" />
  <path d="M16.5 9.5L14 12L16.5 14.5" />
</svg>)svg";
        auto image=tintedSvg(svg,dark?Qt::white:Qt::black,button->iconSize(),button->devicePixelRatioF());
        button->setIcon(QIcon(image));
        button->setText(image.isNull()?QStringLiteral("合"):QString());
    }
};

class Theme {
    static void style(QWidget *w,const QString &sheet){if(w->styleSheet()!=sheet)w->setStyleSheet(sheet);}
    static void panes(QWidget *top,const Look &c){
        auto *split=paperSplitter(top);
        const auto bars=tabBars(top);
        const auto mark=QStringLiteral("/* PenDot */");
        for(int i=0;i<bars.size();++i){
            bool secondary=false;
            if(split && split->count()>=2 && bars.size()==2){
                auto *stack=split->widget(i?split->count()-1:0);
                QString s=stack->styleSheet();
                // Both panes need the same inset. The transparent line also identifies the inactive pane.
                secondary=s.contains("solid transparent");
                static const QRegularExpression line("border-top: [23]px solid (#[0-9a-fA-F]{6}|palette\\(highlight\\)|transparent)");
                style(stack,s.replace(line,"border-top: 3px solid "+(secondary?QStringLiteral("transparent"):c.accent.name())));
            }
            auto *w=bars[i];
            const QString native=w->styleSheet().section(mark,0,0);
            if(native.isEmpty())continue;
            const QColor bg=secondary?(c.dark()?QColor(0x222326):c.hover):QGuiApplication::palette().color(QPalette::Window);
            style(w,native+mark+QStringLiteral(
                "QTabBar,QTabBar QToolButton{background-color:%1;}"
                "QTabBar::tab{background-color:%1;color:%2;}"
                "QTabBar::tab:selected{background-color:%3;color:%4;}"
                "QTabBar::tab:hover:!selected,QTabBar QToolButton:hover{background-color:%5;}")
                .arg(c.bar.name(),c.quiet.name(),bg.name(),(secondary?c.quiet:c.text).name(),c.hover.name()));
        }
    }
    static void apply(QWidget *w){
        const auto top=w->window();
        if(w->inherits("Launcher")){
            const QString own=" #LauncherNavSeparator{border:none;}";
            if(!w->styleSheet().endsWith(own))w->setStyleSheet(w->styleSheet()+own);
            return;
        }
        if(!top->inherits("MainWindow"))return;
        const Look c=Look::of(w);
        if(w->inherits("NavigationBar")){
            auto p=w->palette();
            if(p.color(QPalette::Window)!=c.bar){p.setColor(QPalette::Window,c.bar);w->setPalette(p);}
            if(auto *b=w->findChild<QPushButton*>("PenDotMerge"))MergeButton::refresh(b,c.dark());
        }else if(w->inherits("TabBar") || (w->inherits("QStackedWidget") && qobject_cast<QSplitter*>(w->parentWidget()))){
            panes(top,c);
        }else if(w->inherits("Toolbar")){
            const auto hover=c.dark()?"#3a3c40":"#e6e8eb",selected=c.dark()?"#000000":"#ffffff";
            for(const char *name:{"PenDotInclude","PenDotDash"})
                if(auto *b=w->findChild<QCheckBox*>(name))style(b,QStringLiteral(
                    "QCheckBox{font:13px 'Microsoft YaHei UI';spacing:0px;padding:0px 10px;background:transparent;color:%1;border:1px solid %2;border-radius:6px;}"
                    "QCheckBox:checked{background:%3;color:%4;border-color:%5;}QCheckBox:hover:!checked{background:%6;}"
                    "QCheckBox::indicator{width:0px;height:0px;border:none;image:none;background:transparent;}")
                    .arg(c.quiet.name(),c.line.name(),selected,c.text.name(),c.accent.name(),hover));
            if(auto *b=w->findChild<QAbstractButton*>("PenDotShape"))style(b,QStringLiteral(
                "#PenDotShape{font:13px 'Microsoft YaHei UI';padding:0px;background:transparent;color:%1;border:1px solid transparent;border-radius:6px;}"
                "#PenDotShape:hover{background:%2;}#PenDotShape:pressed{background:%3;}"
                "#PenDotShape:checked{background:%4;border-color:%5;}#PenDotShape:checked:hover{background:%6;}")
                .arg(c.text.name(),hover,c.dark()?"#222427":"#d9dce1",selected,c.accent.name(),c.dark()?"#14171c":"#f7f9fc"));
        }
    }
public:
    static void mergeButtons(const QList<QWidget*> &windows){
        for(auto *win:windows){
            auto *nav=part(win,"NavigationBar");
            if(!nav)continue;
            if(auto *b=nav->findChild<QPushButton*>("PenDotMerge")){
                b->setVisible(windows.size()>1);
                continue;
            }
            auto *row=qobject_cast<QHBoxLayout*>(nav->layout());
            if(windows.size()<2 || !row)continue;
            // The right group starts with the fullscreen toggle after a stretch,
            // followed by the export action. No dependence on translated tooltips.
            for(int i=1;i+1<row->count();++i){
                auto *full=row->itemAt(i)->widget();
                if(!full || !full->inherits("ToggleButton") || !row->itemAt(i-1)->spacerItem())continue;
                auto *like=qobject_cast<QPushButton*>(row->itemAt(i+1)->widget());
                if(!like)break;
                auto *b=new MergeButton(like);
                row->insertWidget(i,b);
                MergeButton::refresh(b,Look::of(nav).dark());
                b->show();
                break;
            }
        }
    }
    static void refresh(QWidget *w){apply(w);}
    static QString menu(const Look &c){
        return QStringLiteral("QMenu{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:4px;}"
            "QMenu::item{padding:8px 26px 8px 16px;border-radius:4px;}QMenu::item:selected{background:%4;}"
            "QMenu::item:disabled{color:%5;}QMenu::separator{height:1px;background:%3;margin:4px 8px;}")
            .arg(c.dark()?"#2b2c2f":"#ffffff",c.text.name(),c.line.name(),c.dark()?"#3f4349":"#e8eaed",c.dark()?"#7d8188":"#9a9ea5");
    }
    static void watch(QObject *o,QEvent *e){
        const auto t=e->type();
        if(t!=QEvent::Show && t!=QEvent::StyleChange && t!=QEvent::PaletteChange && t!=QEvent::Polish &&
           !(t==QEvent::DevicePixelRatioChange && o->inherits("NavigationBar")))return;
        if(!o->isWidgetType())return;
        auto *w=static_cast<QWidget*>(o);
        if(t==QEvent::Polish){
            if(w->inherits("QMenu") && w->styleSheet().isEmpty() && w->parentWidget() && w->parentWidget()->window()->inherits("MainWindow")){
                w->setAttribute(Qt::WA_TranslucentBackground);
                w->setStyleSheet(menu(Look::of(w->parentWidget())));
            }
            return;
        }
        if(t==QEvent::Show && w->isWindow() && (w->inherits("MainWindow")||w->inherits("Launcher")))w->setWindowIcon(appIcon());
        if(!w->inherits("NavigationBar") && !w->inherits("TabBar") && !w->inherits("Toolbar") && !w->inherits("Launcher") && !w->inherits("QStackedWidget"))return;
        if(t==QEvent::Show)apply(w);
        else QMetaObject::invokeMethod(w,[w]{apply(w);},Qt::QueuedConnection);   // SpeedyNote is still at work on it; this is still ahead of the next paint
    }
};
