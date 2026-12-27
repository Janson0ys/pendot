#pragma once
#include "native.h"
#include "pdfwrite.h"
#include <QJsonArray>
#include <cmath>

namespace Pages {
static QString folder(QWidget *view){
    auto *index=NotebookIndex::of(view->window());
    return index?index->folder(view):QString();
}
static QString newPdf(const QString &dir){
    return QDir(dir.isEmpty()?QDir::tempPath():dir).filePath("source-"+Shelf::LibraryFiles::uuid()+".pdf");
}
static QString bundledFile(const Native::PdfSource *s,const QString &dir){
    if(!s || dir.isEmpty() || s->bundledFile.isEmpty())return {};
    const auto file=QDir(dir).filePath(s->bundledFile);
    return QFileInfo(file).isFile()?file:QString();
}
static bool bundled(const Native::PdfSource *s,int number){
    return s && s->bundled && s->bundledPages.value(number,-1)>=0;
}
static void bundleSources(QWidget *view){
    auto *d=Native::document(view);
    // The host can drop a mapping when two notebook pages refer to the same original page.
    QHash<Native::PdfSource*,QHash<int,int>> saved;
    for(const auto &id:view->property("pdRepeatedSources").toStringList()){
        auto *s=const_cast<Native::PdfSource*>(Native::pdfSource(d,id));
        if(s && s->bundled && !QFileInfo(s->path).isFile())saved.insert(s,s->bundledPages);
    }
    Native::bundleSources(d);
    for(auto [s,map]:saved.asKeyValueRange())if(s->bundled)
        for(auto [n,index]:map.asKeyValueRange())if(!bundled(s,n))s->bundledPages.insert(n,index);
}

static void editArray(QJsonObject &parent,const char *key,auto edit){
    auto items=parent.value(key).toArray();
    if(items.isEmpty())return;
    for(auto item:items){
        auto obj=item.toObject();
        edit(obj);
        item=obj;
    }
    parent[key]=items;
}
static QJsonObject clockwise(QJsonObject page){
    const double h=page.value("height").toDouble();
    page["height"]=page.value("width");page["width"]=h;
    editArray(page,"layers",[&](QJsonObject &layer){
        editArray(layer,"strokes",[&](QJsonObject &stroke){
            editArray(stroke,"points",[&](QJsonObject &p){
                const double x=p.value("x").toDouble();
                p["x"]=h-p.value("y").toDouble();p["y"]=x;
            });
        });
    });
    editArray(page,"objects",[&](QJsonObject &o){
        const double x=o.value("x").toDouble(),y=o.value("y").toDouble();
        const double dx=o.value("width").toDouble()/2,dy=o.value("height").toDouble()/2;
        const double left=h-(y+dy)-dx,top=x+dx-dy;
        o["x"]=left;o["y"]=top;
        if(o.value("type")!="link")o["rotation"]=std::remainder(o.value("rotation").toDouble()+90,360.);
        else if(o.contains("region")){
            // The host stores highlight rectangles relative to the link's position.
            auto region=o.value("region").toObject();
            editArray(region,"rects",[&](QJsonObject &r){
                const double rx=r.value("x").toDouble(),rh=r.value("h").toDouble();
                r["x"]=h-(y+r.value("y").toDouble()+rh)-left;r["y"]=x+rx-top;
                r["h"]=r.value("w");r["w"]=rh;
            });
            o["region"]=region;
        }
    });
    return page;
}

struct Change {int row;QJsonObject before,after;};
static bool replacePages(QWidget *view,const QList<Change> &changes){
    auto *d=Native::document(view);
    Native::forgetObjects(view);
    // The host refuses to remove the last page.
    const bool single=Native::pageId(d,1).isEmpty();
    if(single && !Native::restorePage(d,1,{{"uuid",Shelf::LibraryFiles::uuid()}}))return false;
    auto replace=[&](int i,const QJsonObject &from,const QJsonObject &to){
        if(!Native::removePage(d,i))return false;
        if(Native::restorePage(d,i,to))return true;
        Native::restorePage(d,i,from);
        return false;
    };
    int done=0;
    for(const auto &c:changes){
        if(!replace(c.row,c.before,c.after))break;
        ++done;
    }
    if(done==changes.size() && (!single || Native::removePage(d,1)))return true;
    while(done){
        const auto &c=changes[--done];
        replace(c.row,c.after,c.before);
    }
    if(single)Native::removePage(d,1);
    return false;
}
static void refreshTurn(QWidget *view,int current){
    Native::refreshAfterImport(view->window(),view,current);
    QMetaObject::invokeMethod(view,"documentModified",Qt::DirectConnection);
}

class TurnHistory final:public QObject {
    Q_OBJECT
    struct Step {QString focus;QList<Change> pages;bool turned=true;};
    QMap<int,Step> steps;
    QWidget *view;
private slots:
    void changed(){
        auto *d=Native::document(view);
        if(!d)return;
        for(bool undo:{true,false}){
            auto it=steps.find(Native::topStep(view,undo));
            if(it==steps.end() || it->turned!=undo)continue;
            QList<Change> changes;
            for(const auto &c:std::as_const(it->pages)){
                const int i=Native::pageIndex(d,c.before.value("uuid").toString());
                if(i<0)continue;
                auto *p=Native::page(d,i);
                if(!p){toast(view->window(),"没能旋转");return;}
                const auto now=Native::pageJson(p);
                auto next=undo?c.before:c.after;
                for(auto key:{"isBookmarked","bookmarkLabel"})next.insert(key,now.value(key));
                changes.append({i,now,next});
            }
            if(!changes.isEmpty() && !replacePages(view,changes)){toast(view->window(),"没能旋转");return;}
            it->turned=!undo;
            const int current=qMax(0,Native::pageIndex(d,it->focus));
            refreshTurn(view,current);
            // After a tab switch the host reconnects last and scrolls empty insertions to page zero.
            if(current)QTimer::singleShot(0,this,[this,undo,n=it.key(),current]{
                auto *win=view->window();
                if(activePaper(win)==view && Native::topStep(view,undo)==n && PageState(win).current==0)
                    PdfRange::scroll(view,current);
            });
            return;
        }
    }
public:
    explicit TurnHistory(QWidget *v):QObject(v),view(v){
        connect(v,SIGNAL(pageStructureChangedByUndo(int)),this,SLOT(changed()),Qt::DirectConnection);
    }
    void record(int current,const QList<Change> &changes){
        static int number=0;
        // A new edit discards redo. The host retains at most 100 undo actions.
        steps.removeIf([](auto it){return !it->turned;});
        if(steps.size()>=100)steps.erase(steps.begin());
        steps.insert(++number,{Native::pageId(Native::document(view),current),changes});
        Native::pushStep(view,number);
    }
};

static void turnPages(QWidget *view,const QList<int> &rows){
    if(rows.isEmpty())return;
    auto *win=view->window();
    auto *d=Native::document(view);
    const int current=PageState(win).current;
    const auto dir=folder(view);
    auto fail=[&]{toast(win,"没能旋转");};
    QList<Change> changes;
    QList<PdfWrite::Page> pdf;
    QSet<QString> keep;
    for(int i:rows){
        auto *p=Native::page(d,i);
        if(!p)return fail();
        const auto before=Native::pageJson(p);
        auto after=clockwise(before);
        if(before.value("backgroundType").toInt()==1){
            const auto id=before.value("pdfSourceId").toString();
            auto *s=Native::pdfSource(d,id);
            int n=before.value("pdfPageNumber").toInt(-1);
            QString path=s?s->path:QString();
            if(!QFileInfo(path).isFile()){
                path=bundledFile(s,dir);
                n=s?s->bundledPages.value(n,-1):-1;
            }
            if(path.isEmpty() || n<0){toast(win,"有一页的 PDF 底图找不到，没有旋转");return;}
            keep.insert(id);
            after["pdfPageNumber"]=pdf.size();
            pdf.append({path,n});
        }
        changes.append({i,before,after});
    }
    QString file,id;
    if(!pdf.isEmpty()){
        file=newPdf(dir);
        if(!PdfWrite::write(file,pdf,true))return fail();
        auto src=Native::fromPdf(QFileInfo(file).baseName(),file);
        auto *s=src?Native::pdfSource(src.get(),{}):nullptr;
        if(s && s->pages==pdf.size())id=Native::adoptSource(d,src.get(),{});
        src.reset();
        if(id.isEmpty()){QFile::remove(file);return fail();}
        keep.insert(id);
        for(auto &c:changes)if(c.after.value("backgroundType").toInt()==1)c.after["pdfSourceId"]=id;
    }
    if(!replacePages(view,changes)){
        if(!file.isEmpty())QFile::remove(file);
        return fail();
    }
    for(const auto &source:keep)Native::keepSource(d,source);
    if(!pdf.isEmpty()){
        bundleSources(view);
        auto *s=Native::pdfSource(d,id);
        bool ready=true;
        for(int i=0;i<pdf.size();++i)if(!bundled(s,i))ready=false;
        if(ready)QFile::remove(file);
    }
    auto *history=view->findChild<TurnHistory*>(Qt::FindDirectChildrenOnly);
    if(!history)history=new TurnHistory(view);
    history->record(current,changes);
    refreshTurn(view,current);
    toast(win,QString("已旋转 %1 页 · 按第 2 键撤销").arg(rows.size()),2300);
}
} // namespace Pages
#include "turnpages.moc"
