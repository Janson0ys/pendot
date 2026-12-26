#include <QApplication>
#include <QCursor>
#include <QFile>
#include <QMainWindow>
#include <QMenu>
#include <QEvent>
#include <QToolButton>
#include <QWindow>
#include <QTabletEvent>
#include <windows.h>

enum class ToolType { Pen, Marker, Eraser, Highlighter, Lasso, ObjectSelect, Pan };

class DocumentViewport : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
    void choose(ToolType t) {
        setCursor(t==ToolType::Pan?Qt::OpenHandCursor:Qt::ArrowCursor);
        emit toolChanged(t);
        qApp->processEvents();
    }
signals:
    void toolChanged(ToolType t);
};
static int failures=0;
static void check(bool pass,const char *msg) {
    printf("%s %s\n",pass?"OK":"FAIL",msg);
    if (!pass) failures++;
}
static void moveInto(QWidget &v,QPointF p) {
    QEnterEvent e(p,p,p); QApplication::sendEvent(&v,&e);
}
int main(int argc,char **argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    QApplication app(argc,argv);
    QMainWindow win;
    win.setAttribute(Qt::WA_ShowWithoutActivating);
    win.setGeometry(-25000,-25000,800,540);
    QWidget center(&win);
    win.setCentralWidget(&center);
    DocumentViewport sheet(&center);
    sheet.setGeometry(0,60,660,380);
    sheet.setCursor(Qt::ArrowCursor);
    QToolButton menu(&center);menu.move(15,10);
    QToolButton child(&sheet); child.setGeometry(50,150,40,20);
    win.show();
    app.processEvents();
    const QPointF spot(180,135);
    moveInto(sheet,spot);
    if (argc>1) {
        check(sheet.cursor().shape()==Qt::ArrowCursor,"stock app or non-target host retains original cursor");
        return failures;
    }
    auto dot=[&] {return sheet.cursor().shape()==Qt::BitmapCursor;};
    check(dot(),"pen dot on canvas");
    auto cursor=sheet.cursor();
    if (dot()) {
        check(cursor.hotSpot()==QPoint(8,8),"cursor hotspot at center");
        auto px=cursor.pixmap();
        auto im=px.toImage();
        const int c=im.width()/2;
        printf("DPI %.2f, bitmap %i x %i\n",px.devicePixelRatio(),im.width(),im.height());
        check(im.pixelColor(c,c).alpha()>245 && im.pixelColor(c,c).red()<45 && im.pixelColor(0,0).alpha()==0,
              "dark center and transparent surround");
        check(im.pixelColor(c+qRound(2.5*px.devicePixelRatio()-.5),c).red()>95,"contrasting rim");
    }
    check(menu.cursor().shape()==Qt::ArrowCursor,"menu arrow");
    moveInto(child,QPointF(5,5));
    check(child.cursor().shape()==Qt::ArrowCursor,"floating panel arrow");
    moveInto(sheet,spot);
    check(dot(),"dot after floating panel");
    sheet.choose(ToolType::Eraser);check(!dot(),"eraser stays native");
    sheet.choose(ToolType::Pen);check(dot(),"eraser to pen");
    sheet.choose(ToolType::Lasso);check(!dot(),"lasso stays native");
    sheet.choose(ToolType::Pen);check(dot(),"lasso to pen");
    sheet.setCursor(Qt::ClosedHandCursor);app.processEvents();
    check(sheet.cursor().shape()==Qt::ClosedHandCursor,"drag hand preserved");
    sheet.setCursor(Qt::ArrowCursor);app.processEvents();check(dot(),"dot after drag");
    QEvent exit(QEvent::Leave); QApplication::sendEvent(&sheet,&exit);
    check(sheet.cursor().shape()==Qt::ArrowCursor,"restore arrow after leaving canvas");
    const QPointingDevice stylus("QA Stylus",785258,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
        QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,2);
    QTabletEvent hover(QEvent::TabletMove,&stylus,spot,spot,0,0,0,0,0,0,Qt::NoModifier,Qt::NoButton,Qt::NoButton);
    QApplication::sendEvent(&sheet,&hover);check(dot(),"pen hover without mouse events");
    QTabletEvent down(QEvent::TabletPress,&stylus,spot,spot,.62,0,0,0,0,0,Qt::NoModifier,Qt::LeftButton,Qt::LeftButton);
    QApplication::sendEvent(&sheet,&down);check(dot() && qFuzzyCompare(down.pressure(),.62),"press keeps dot and pressure");
    int count=0;
    for (int t=2;t<=6;t++){
        UINT32 n=4; BOOL b=TRUE;
        if (GetWindowFeedbackSetting(reinterpret_cast<HWND>(win.winId()),FEEDBACK_TYPE(t),0,&n,&b) && !b) ++count;
    }
    check(count==5,"five pen feedback settings disabled on this window");
    check(!QApplication::overrideCursor(),"no application-wide override");
    return failures;
}
#include "trial.moc"

