#pragma once
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QVariantAnimation>
#include <functional>

// Motion only confirms what was done. Windows' own switch for animation effects turns all of it off.
static int motion(int ms){
    BOOL on=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&on,0);
    return on?ms:0;
}
// One running animation per owner and name: a new one takes over, starting where the caller says.
static void animate(QObject *owner,const char *name,qreal from,qreal to,int ms,std::function<void(qreal)> step,
                    std::function<void()> done={},QEasingCurve::Type curve=QEasingCurve::OutCubic){
    delete owner->findChild<QVariantAnimation*>(name,Qt::FindDirectChildrenOnly);
    ms=motion(ms);
    if(!ms){step(to);if(done)done();return;}
    auto *a=new QVariantAnimation(owner);
    a->setObjectName(name);a->setStartValue(from);a->setEndValue(to);a->setDuration(ms);a->setEasingCurve(curve);
    QObject::connect(a,&QVariantAnimation::valueChanged,owner,[step](const QVariant &v){step(v.toReal());});
    QObject::connect(a,&QVariantAnimation::finished,owner,[a,done]{a->deleteLater();if(done)done();});
    step(from);a->start();
}
// A menu or dialog window that has just been shown: it fades in while it moves up to its place.
static void appear(QWidget *window,int ms,int rise){
    const QPoint end=window->pos();
    animate(window,"PenDotAppear",0,1,ms,[window,end,rise](qreal t){
        window->setWindowOpacity(t);
        window->move(end+QPoint(0,qRound(rise*(1-t))));
    });
}
