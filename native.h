#pragma once
#include <QHash>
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

// ---- what the sheet shows, in the note's own units
inline int currentPage(const QWidget *paper){return at<int(const QWidget*)>(0x1352c0)(paper);}
inline QRectF visibleRect(const QWidget *paper){return at<QRectF(const QWidget*)>(0x12fbe0)(paper);}
inline QList<int> visiblePages(const QWidget *paper){return at<QList<int>(const QWidget*)>(0x12fbf0)(paper);}
inline QRectF pageRect(const QWidget *paper,int i){return at<QRectF(const QWidget*,int)>(0x12f230)(paper,i);}
template<class Tool> Tool currentTool(const QWidget *paper){return at<Tool(const QWidget*)>(0x144e0)(paper);}
inline bool typing(const QWidget *paper){return at<bool(const QWidget*)>(0x1353a0)(paper);}   // in a text box, even when its format bar has the focus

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

// ---- turning pages: the page is taken out and put back, changed, under the same id
struct PdfSource {   // the host's own layout
    QString id,path,relativePath,hash;
    qint64 size;
    int pages;
    bool bundled;
    QString bundledFile;       // a smaller copy in the note's folder that holds only the pages in use
    QHash<int,int> bundledPages;
    bool primary;
};
inline const PdfSource *pdfSource(const Document *d,const QString &id){return at<const PdfSource*(const Document*,const QString&)>(0xd99b0)(d,id);}
inline Closed fromPdf(const QString &name,const QString &path){
    struct Raw{Document *d;~Raw(){}};
    return Closed(at<Raw(const QString&,const QString&)>(0xd9300)(name,path).d);
}
inline QString adoptSource(Document *to,Document *from,const QString &id){return at<QString(Document*,Document*,const QString&)>(0xecca0)(to,from,id);}
// SpeedyNote copies the PDF pages in use into the note only when the note is closed. Until then they are read from
// wherever they came from, which may be another note that is deleted meanwhile.
inline int bundleSources(Document *d){return at<int(Document*,QString*)>(0xdfc80)(d,nullptr);}
inline void keepSource(Document *d,const QString &id){at<void(Document*,const QString&)>(0xde800)(d,id);}   // for a step of undo
inline bool removePage(Document *d,int i){return at<bool(Document*,int)>(0xea8f0)(d,i);}   // refuses the last one
inline bool restorePage(Document *d,int i,const QJsonObject &json){return at<bool(Document*,int,const QJsonObject&)>(0xeabb0)(d,i,json);}
inline void forgetObjects(QWidget *paper){at<void(QWidget*)>(0x138500)(paper);}   // before a page it may point into goes

// A step of the host's undo history that does nothing but announce itself (pageStructureChangedByUndo) when it is
// undone or redone. "Insert no pages", with our number in a field that kind of step does not use.
constexpr int stepSize=0x3d8,insertPages=16;
inline void pushStep(QWidget *paper,int number){
    alignas(16) char step[stepSize]={};
    at<void(void*)>(0x1487a0)(step);
    auto *fields=reinterpret_cast<int*>(step);
    fields[0]=insertPages;fields[1]=number;
    at<void(QWidget*,const void*)>(0x135b60)(paper,step);
    at<void(void*)>(0x148c10)(step);
}
inline int topStep(const QWidget *paper,bool redo){   // the number of the newest step, 0 when it is not one of ours
    const auto *stack=reinterpret_cast<const char*>(paper)+(redo?0x2e8:0x2d0);
    const char *steps=*reinterpret_cast<const char*const*>(stack+8);
    const auto count=*reinterpret_cast<const qsizetype*>(stack+16);
    if(!count)return 0;
    const auto *fields=reinterpret_cast<const int*>(steps+(count-1)*stepSize);
    return fields[0]==insertPages?fields[1]:0;
}

// ---- toolbar
inline void setExpanded(QWidget *button,bool on){at<void(QWidget*,bool)>(0x2bc3b0)(button,on);}
}
