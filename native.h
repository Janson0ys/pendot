#pragma once
#include <QJsonObject>
#include <memory>
#include <new>

// SpeedyNote's own functions, called where this one build has them. The launcher checks the program's hash before it
// loads us; ready() is the same check for a copy started any other way.
class Document;
class Page;

namespace Native {
inline bool ready(){
    static const bool same=[]{
        const auto *base=reinterpret_cast<const char*>(GetModuleHandleW(nullptr));
        const auto *nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        return nt->FileHeader.TimeDateStamp==0x6b2cc21e && nt->OptionalHeader.SizeOfImage==0x641000;
    }();
    return same;
}
template<class F> F *at(quintptr offset){
    return reinterpret_cast<F*>(reinterpret_cast<char*>(GetModuleHandleW(nullptr))+offset);
}

// ---- the note behind a sheet of paper
inline Document *document(const QWidget *paper){return at<Document*(const QWidget*)>(0x144d0)(paper);}
inline Page *page(Document *d,int i){return at<Page*(Document*,int)>(0xe0d00)(d,i);}   // reads it from disk when needed
inline bool isPageLoaded(const Document *d,int i){return at<bool(const Document*,int)>(0xe3b00)(d,i);}
inline QString pageId(const Document *d,int i){return at<QString(const Document*,int)>(0xe3cf0)(d,i);}
inline int pageIndex(const Document *d,const QString &id){return at<int(const Document*,const QString&)>(0xe1790)(d,id);}
inline QJsonObject pageJson(const Page *p){return at<QJsonObject(const Page*)>(0xc2cc0)(p);}

// A favourite. SpeedyNote keeps it with the page but leaves the page out of the next save unless it is marked.
inline bool hasBookmark(const Document *d,int i){return at<bool(const Document*,int)>(0xf20e0)(d,i);}
inline void setBookmark(Document *d,int i,bool on){
    if(on)at<void(Document*,int,const QString&)>(0xf1ec0)(d,i,{});
    else at<void(Document*,int)>(0xf2040)(d,i);
    at<void(Document*,int)>(0xe9250)(d,i);
}

// ---- pages from one note into another, or into itself. One step of undo.
inline bool importPages(QWidget *paper,Document *from,const QStringList &ids,int at_){
    return at<bool(QWidget*,Document*,const QStringList&,int)>(0x138530)(paper,from,ids,at_);
}
inline void refreshAfterImport(QWidget *win,QWidget *paper,int at_){at<void(QWidget*,QWidget*,int)>(0x51820)(win,paper,at_);}

struct Close {void operator()(Document *d)const{at<void(Document*)>(0xd8430)(d);::operator delete(d);}};
using Closed=std::unique_ptr<Document,Close>;
inline Closed load(const QString &bundle){   // a note that is not open; null when it cannot be read
    struct Raw{Document *d;~Raw(){}};   // returned the way the host returns its unique_ptr
    return Closed(at<Raw(const QString&)>(0x10af90)(bundle).d);
}

// ---- PDF
struct ExportOptions {
    QString path,pages;   // pages: "1-3, 7", empty for all
    int dpi=300;
    bool metadata=true,outline=true,annotationsOnly=false,dark=false,darkenStrokes=false,skipImageMasking=false;
};
struct ExportResult {bool ok=false;QString error;int pages=0;qint64 bytes=0;};
inline ExportResult exportPdf(Document *d,const ExportOptions &o){
    alignas(16) char exporter[4096]={};   // larger than the host's class
    at<void(void*,QObject*)>(0x35e4d0)(exporter,nullptr);
    at<void(void*,Document*)>(0x35e7c0)(exporter,d);
    auto result=at<ExportResult(void*,const ExportOptions&)>(0x35e7d0)(exporter,o);
    at<void(void*)>(0x35e560)(exporter);
    return result;
}

// ---- toolbar
inline void setExpanded(QWidget *button,bool on){at<void(QWidget*,bool)>(0x2bc3b0)(button,on);}
}
