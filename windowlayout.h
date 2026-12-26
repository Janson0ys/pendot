#pragma once
#include <dwmapi.h>

// Qt reports the outer resize border in frameGeometry(). Windows paints only
// the DWM frame inside that border. Align the painted edges in *physical*
// pixels, even when a third of the monitor isn't an integral number of DIPs.
class WorkArea {
    QRect pixels;
    static QRect rectangle(const RECT &r){return {int(r.left),int(r.top),int(r.right-r.left),int(r.bottom-r.top)};}
    static QRect project(const QRect &r,const QRect &from,const QRect &to){
        auto x=[&](int i){return to.x()+qRound(double(i-from.x())*to.width()/from.width());};
        auto y=[&](int i){return to.y()+qRound(double(i-from.y())*to.height()/from.height());};
        return {x(r.x()),y(r.y()),x(r.right()+1)-x(r.x()),y(r.bottom()+1)-y(r.y())};
    }
    static QRect frame(HWND h){
        static const auto dll=LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        static const auto query=dll?reinterpret_cast<decltype(&DwmGetWindowAttribute)>(
            GetProcAddress(dll,"DwmGetWindowAttribute")):nullptr;
        RECT r;
        if(query && SUCCEEDED(query(h,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r))))return rectangle(r);
        return GetWindowRect(h,&r)?rectangle(r):QRect{};
    }
public:
    QRect work;
    static QWidget *windowAt(QScreen *screen,QPoint p){
        // Use the pen event, not the mouse cursor. Only the offset from the
        // monitor origin is scaled on a mixed-DPI Windows desktop.
        const QPoint origin=screen->geometry().topLeft();
        const QPoint px=origin+(p-origin)*screen->devicePixelRatio();
        // What a click here would reach: skips the input-transparent drag layer
        // and cloaked system windows. Another program's window stops the search.
        const HWND hit=GetAncestor(WindowFromPoint({px.x(),px.y()}),GA_ROOTOWNER);
        return QWidget::find(reinterpret_cast<WId>(hit));
    }
    explicit WorkArea(QScreen *s):work(s->availableGeometry()){
        // Windows keeps monitor origins in desktop pixels at every Qt scale.
        const QPoint origin=s->geometry().topLeft();
        MONITORINFO info{};
        info.cbSize=sizeof(info);
        if(GetMonitorInfoW(MonitorFromPoint({origin.x(),origin.y()},MONITOR_DEFAULTTONEAREST),&info))
            pixels=rectangle(info.rcWork);
        else pixels=QRect(origin+(work.topLeft()-origin)*s->devicePixelRatio(),work.size()*s->devicePixelRatio());
    }
    QRect bounds(QWidget *w)const{
        return project(frame(reinterpret_cast<HWND>(w->winId())),pixels,work);
    }
    void place(QWidget *w,const QRect &area)const{
        if(w->isFullScreen() || w->isMaximized() || w->isMinimized())w->showNormal();
        const auto h=reinterpret_cast<HWND>(w->winId());
        const auto want=project(area,work,pixels);
        // WM_DPICHANGED can replace the first size when crossing monitors.
        for(int pass=0;pass<2;++pass){
            RECT raw;
            if(!GetWindowRect(h,&raw))break;
            const auto outer=rectangle(raw);
            auto visible=frame(h);
            if(visible==want || !visible.isValid())break;
            // Ignore an old compositor frame during a restore animation.
            if(!outer.contains(visible) || outer.width()-visible.width()>128 || outer.height()-visible.height()>128){
                if(pass)break;
                visible=outer;
            }
            const auto target=want.adjusted(outer.left()-visible.left(),outer.top()-visible.top(),
                                            outer.right()-visible.right(),outer.bottom()-visible.bottom());
            if(!SetWindowPos(h,nullptr,target.x(),target.y(),target.width(),target.height(),
                             SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER))break;
        }
    }
    bool fullHeight(const QRect &r)const{return r.top()<=work.top()+8 && r.bottom()>=work.bottom()-8;}
    bool tiled(QRect a,QRect b)const{
        if(a.left()>b.left())qSwap(a,b);
        return fullHeight(a) && fullHeight(b) && qAbs(a.left()-work.left())<=8 &&
               qAbs(b.right()-work.right())<=8 && qAbs(a.right()+1-b.left())<=8;
    }
    int divider(const QRect &own,bool left)const{
        if(fullHeight(own)){
            if(left && qAbs(own.right()-work.right())<=8 && own.left()>work.left()+8)return own.left();
            if(!left && qAbs(own.left()-work.left())<=8 && own.right()<work.right()-8)return own.right()+1;
        }
        return work.left()+qRound(work.width()*.5);
    }
};
