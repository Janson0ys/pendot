#pragma once
#include "icon.h"
#include <QSplitter>
#include <QTabBar>

static QList<QTabBar*> tabBars(QWidget *);
static QSplitter *paperSplitter(QWidget *);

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
    static void refresh(QWidget *w){apply(w);}
    static QString menu(const Look &c){
        return QStringLiteral("QMenu{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:4px;}"
            "QMenu::item{padding:8px 26px 8px 16px;border-radius:4px;}QMenu::item:selected{background:%4;}"
            "QMenu::item:disabled{color:%5;}QMenu::separator{height:1px;background:%3;margin:4px 8px;}")
            .arg(c.dark()?"#2b2c2f":"#ffffff",c.text.name(),c.line.name(),c.dark()?"#3f4349":"#e8eaed",c.dark()?"#7d8188":"#9a9ea5");
    }
    static void watch(QObject *o,QEvent *e){
        const auto t=e->type();
        if(t!=QEvent::Show && t!=QEvent::StyleChange && t!=QEvent::PaletteChange && t!=QEvent::Polish)return;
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
