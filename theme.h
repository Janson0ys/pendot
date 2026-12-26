#pragma once
#include "icon.h"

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
        }else if(w->inherits("TabBar")){
            const auto mark=QStringLiteral("/* PenDot */");
            const QString native=w->styleSheet().section(mark,0,0);
            if(native.isEmpty())return;
            style(w,native+mark+QStringLiteral(
                "QTabBar,QTabBar QToolButton{background-color:%1;}"
                "QTabBar::tab{background-color:%1;color:%2;}"
                "QTabBar::tab:selected{background-color:%3;color:%4;}"
                "QTabBar::tab:hover:!selected,QTabBar QToolButton:hover{background-color:%5;}")
                .arg(c.bar.name(),c.quiet.name(),QGuiApplication::palette().color(QPalette::Window).name(),c.text.name(),c.hover.name()));
        }else if(w->inherits("Toolbar")){
            for(const char *name:{"PenDotInclude","PenDotDash"})
                if(auto *b=w->findChild<QCheckBox*>(name))style(b,QStringLiteral(
                    "QCheckBox{font:14px 'Microsoft YaHei UI';spacing:0px;padding:4px 8px;color:%1;border:1px solid %2;border-radius:6px;}"
                    "QCheckBox:checked{background:%3;}QCheckBox:hover:!checked{background:%4;}"
                    "QCheckBox::indicator{width:0px;height:0px;border:none;image:none;background:transparent;}")
                    .arg(c.text.name(),c.line.name(),c.dark()?"#000000":"#ffffff",c.dark()?"#33363b":"#e6e7ea"));
        }else if(w->inherits("QStackedWidget")){   // the line above the active half
            static const QRegularExpression solid("(border-top: 2px solid )(#[0-9a-f]{6}|palette\\(highlight\\))");
            QString s=w->styleSheet();
            if(s.contains(solid))style(w,s.replace(solid,"\\1"+c.accent.name()));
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
