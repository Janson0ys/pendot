#include "../library.h"
#include "../covers.h"
#include "../pdfpages.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTimer>
#include <QtCore/qt_windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <source_location>

using namespace Shelf;
namespace {
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#test);std::exit(1);} } while(false)
const PaperLook look{QColor("#fff8ec"),QColor("#2020a0"),24,32};
const QSizeF size(320,400);
const QString doc="/document.json";
QString absolute(const QString &path){return QFileInfo(path).absoluteFilePath();}
QByteArray readFile(const QString &path){
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    return file.readAll();
}
void writeFile(const QString &path,const QByteArray &data){
    CHECK(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly)&&file.write(data)==data.size()&&file.flush());
}
void writeJson(const QString &path,const QJsonObject &obj){
    writeFile(path,QJsonDocument(obj).toJson(QJsonDocument::Compact));
}
QJsonObject json(const QString &path){
    const auto got=QJsonDocument::fromJson(readFile(path));
    CHECK(got.isObject());
    return got.object();
}
QString pagePath(const QString &bundle,int index=0){
    const QString key=json(bundle+doc)["page_order"].toArray().at(index).toString();
    CHECK(!key.isEmpty());
    return bundle+"/pages/"+key+".json";
}
QString success(const Outcome &out,std::source_location line=std::source_location::current()){
    if(!out.ok){
        std::fprintf(stderr,"line %u: %s\n",line.line(),qUtf8Printable(out.error));
        std::exit(1);
    }
    return out.paths.value(0);
}
void rejected(const Outcome &out,std::source_location line=std::source_location::current()){
    if(out.ok||out.error.isEmpty()){
        std::fprintf(stderr,"line %u: expected an error\n",line.line());
        std::exit(1);
    }
}
Note findNote(const Shelved &s,const QString &path){
    for(const auto &note:s.notes)if(note.path==path)return note;
    std::fprintf(stderr,"missing note: %s\n",qUtf8Printable(path));
    std::exit(1);
}
int colour(const Shelved &s,const QString &path){
    for(const auto &f:s.folders)if(f.path==path)return f.colour;
    return -2;
}
QString make(Library &lib,const QString &name,const QString &folder={},Paper paper=Paper::Blank){
    const auto out=lib.createNote(folder,name,paper,size,4,look);
    const QString path=success(out);
    CHECK(QDir::isAbsolutePath(path)&&QFileInfo(path+doc).isFile());
    CHECK(QFileInfo(path+"/.snb_marker").isFile()&&QDir(path+"/assets/images").exists());
    return path;
}
HANDLE hold(const QString &path,DWORD share=FILE_SHARE_READ){
    HANDLE h=CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ,share,
                         nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    CHECK(h!=INVALID_HANDLE_VALUE);
    return h;
}
void setTime(const QString &file,const QDateTime &time){
    QFile f(file);
    CHECK(f.open(QIODevice::ReadWrite)&&f.setFileTime(time,QFileDevice::FileModificationTime));
}
void linkedParent(){
    const QString root=absolute("scan-link/books");
    Library lib(root);
    const auto book=make(lib,"linked");
    CHECK(QFile::exists("outside/books/linked.snb"+doc));
    CHECK(!findNote(Library::scan(root),book).broken);
    const auto removed=lib.remove({book});
    success(removed);
    CHECK(lib.trash().size()==1);
    success(lib.purge(removed.undo));
    CHECK(!QFile::exists(removed.paths.first())&&lib.trash().isEmpty());
    // A notebook outside the library may also be reached through a junction.
    Library home(absolute("L"));
    const auto outside=make(lib,"visitor");
    success(home.prepareOpen(outside));
    success(home.adopt({outside},{}));
    CHECK(!QFile::exists(outside)&&QFile::exists(absolute("L/visitor.snb")+doc));
}
void scan(){
    const QString root=absolute("S");
    Library lib(root);
    CHECK(lib.merge(Library::scan(root)).notes.isEmpty()&&!QFile::exists(root));
    writeFile(root+"/一/二/损坏.snb"+doc,"{");
    CHECK(QDir().mkpath(root+"/空.snb"));
    const QJsonObject obj{{"page_count",1},{"mode","paged"},{"notebook_id","uuid"},
        {"page_order",QJsonArray{"p"}},{"page_metadata",QJsonObject{{"p",QJsonObject{{"width",320},{"height",400}}}}},
        {"last_modified","2025-01-01T00:00:00Z"}};
    writeJson("outside/秘密.snb"+doc,obj);
    CHECK(QDir().rename("scan-link",root+"/link"));
    for(const auto &p:{"/.hidden/跳过.snb","/.跳过.snb","/一/二/笔记.snb"})writeJson(root+p+doc,obj);
    const auto s=Library::scan(root);
    CHECK(s.error.isEmpty()&&s.notes.size()==3&&s.folders.size()==2);
    CHECK(findNote(s,root+"/一/二/损坏.snb").broken&&findNote(s,root+"/空.snb").broken);
    const auto n=findNote(s,root+"/一/二/笔记.snb");
    CHECK(!n.broken&&n.name=="笔记"&&n.folder=="一/二"&&n.size==size&&n.pages==1);
    CHECK(n.modified==QDateTime::fromString(obj["last_modified"].toString(),Qt::ISODate));
    CHECK(!QFile::exists(root+"/.pendot"));
    const QString many=absolute("M");
    for(int i=0;i<300;++i){
        auto book=obj;
        book["notebook_id"]=QString::number(i);
        writeJson(many+"/"+QString::number(i)+".snb"+doc,book);
    }
    CHECK(Library::scan(many).notes.size()==300);
    qint64 times[3];
    for(auto &time:times){
        QElapsedTimer timer;
        timer.start();
        const auto result=Library::scan(many);
        time=timer.nsecsElapsed();
        CHECK(result.notes.size()==300);
    }
    std::sort(std::begin(times),std::end(times));
    std::printf("300 notes, warm median: %.1f ms\n",times[1]/1e6);
    CHECK(times[1]<100000000);
}
void files(){
    const QString root=absolute("F");
    Library lib(root);
    const QString folder=success(lib.createFolder({}," A ",5));
    CHECK(folder==root+"/A"&&QFileInfo(root+"/.pendot").isHidden());
    CHECK(success(lib.createFolder({},"A",2))==root+"/A (2)");
    for(const auto &bad:{""," .a","..","NUL","Lpt9.txt","coM1","x:","x?","c/..","a\\b","a*","x. ","c|d","a<b","a\"b"}){
        rejected(lib.createFolder({},bad,1));
        rejected(lib.createNote({},bad,Paper::Blank,size,1,look));
    }
    rejected(lib.createFolder({},"abc.SnB",1));
    rejected(lib.createNote({},QString(170,'x'),Paper::Blank,size,1,look));
    const QString a=make(lib," One "),b=make(lib,"Two");
    CHECK(a==root+"/One.snb"&&make(lib,"One")==root+"/One (2).snb");
    rejected(lib.rename(a,"Two"));
    CHECK(json(a+doc)["name"]=="One"&&json(b+doc)["name"]=="Two");
    const QString lower=success(lib.rename(a,"one"));
    CHECK(lower==root+"/one.snb"&&QDir(root).entryList().contains("one.snb",Qt::CaseSensitive));
    CHECK(json(lower+doc)["name"]=="one");
    success(lib.createFolder("A","Child",3));
    const QString inside=make(lib,"Inside","A/Child");
    rejected(lib.move({folder},"A/Child"));
    success(lib.createFolder({},"B",0));
    const QString conflict=make(lib,"Two","B");
    const auto occupied=lib.move({lower,b},"B");
    rejected(occupied);
    CHECK(occupied.error.contains("Two")&&QFile::exists(lower)&&QFile::exists(b)&&QFile::exists(conflict));
    const auto before=readFile(lower+doc);
    HANDLE lock=hold(b);
    const auto failed=lib.move({lower,b},"A");
    CloseHandle(lock);
    rejected(failed);
    CHECK(readFile(lower+doc)==before&&QFile::exists(b)&&!QFile::exists(folder+"/one.snb"));
    success(lib.star({inside,lower},true));
    success(lib.setSpine(inside,7));
    success(lib.setColour("A/Child",6));
    const QDateTime then=QDateTime::fromString("2025-01-02T03:04:05Z",Qt::ISODate);
    success(lib.opened(inside,then));
    success(lib.opened(inside,then.addDays(-1)));
    const auto moved=lib.move({lower,inside,folder},"B");
    success(moved);
    const QStringList expected{root+"/B/one.snb",root+"/B/A/Child/Inside.snb",root+"/B/A"};
    CHECK(moved.paths==expected&&!QFile::exists(folder));
    CHECK(QFile::exists(root+"/B/A/Child/Inside.snb")&&!QFile::exists(root+"/B/Inside.snb"));
    success(lib.rename(root+"/B/A","C"));
    const auto s=lib.merge(Library::scan(root));
    const auto n=findNote(s,root+"/B/C/Child/Inside.snb");
    CHECK(n.starred&&n.spine==7&&n.opened==then&&colour(s,"B/C/Child")==6&&colour(s,"B/C")==5);
    CHECK(findNote(s,root+"/B/one.snb").starred);
    const QString copy=success(lib.duplicate(n.path));
    CHECK(copy==root+"/B/C/Child/Inside 副本.snb"&&readFile(pagePath(copy))==readFile(pagePath(n.path)));
    const QString other=json(copy+doc)["notebook_id"].toString();
    CHECK(!other.isEmpty()&&other!=n.id);
    CHECK(success(lib.duplicate(n.path))==root+"/B/C/Child/Inside 副本 (2).snb");
    success(lib.prepareOpen(copy,{{copy,other}}));
    CHECK(json(copy+doc)["notebook_id"]==other);
    success(lib.prepareOpen(copy,{{absolute("outside/open.snb"),other}}));
    CHECK(json(copy+doc)["notebook_id"]!=other);
}
void catalog(){
    const QString root=absolute("C"),state=root+"/.pendot",catalog=state+"/catalog.json";
    const QString a=root+"/a.snb",b=root+"/b.snb",c=root+"/c.snb";
    {
        const auto partial=state+"/work/unfinished/partial";
        CHECK(QFile::exists(partial));
        CHECK(SetFileAttributesW(LibraryFiles::native(partial).c_str(),FILE_ATTRIBUTE_READONLY));
        Library lib(root);
        CHECK(!QFile::exists(state+"/work/unfinished"));
        const auto empty=success(lib.createFolder({},"empty",5));
        CHECK(QDir().rename(empty,root+"/external"));
        CHECK(colour(lib.merge(Library::scan(root)),"external")==5);
        make(lib,"a");
        success(lib.star({a},true));
        success(lib.setSpine(a,6));
        CHECK(QDir().rename(a,absolute("away.snb")));
        CHECK(lib.merge(Library::scan(root)).notes.isEmpty());
        CHECK(QDir().rename(absolute("away.snb"),b));
        auto n=findNote(lib.merge(Library::scan(root)),b);
        CHECK(n.starred&&n.spine==6);
        make(lib,"c");
        writeFile(c+doc,readFile(b+doc));
        auto s=lib.merge(Library::scan(root));
        CHECK(findNote(s,b).starred&&!findNote(s,c).starred);
        const auto original=readFile(b+doc);
        success(lib.prepareOpen(b,{{b,n.id}}));
        CHECK(readFile(b+doc)==original);
        success(lib.prepareOpen(c));
        CHECK(readFile(b+doc)==original&&json(c+doc)["notebook_id"]!=n.id);
        const auto unique=readFile(c+doc);
        success(lib.prepareOpen(c));
        CHECK(readFile(c+doc)==unique);
        const auto saved=readFile(catalog);
        HANDLE lock=hold(catalog);
        success(lib.prepareOpen(b));
        CHECK(readFile(b+doc)==original);
        const auto failed=lib.rename(b,"blocked");
        CloseHandle(lock);
        rejected(failed);
        CHECK(readFile(b+doc)==original);
        CHECK(!QFile::exists(root+"/blocked.snb"));
        CHECK(readFile(catalog)==saved);
    }
    const auto previous=readFile(catalog);
    const auto work=state+"/work/";
    writeFile(work+"stale","old");
    writeFile(work+"fresh","new");
    setTime(work+"stale",QDateTime::currentDateTimeUtc().addSecs(-7200));
    {
        Library lib(root);
        CHECK(!QFile::exists(work+"stale")&&QFile::exists(work+"fresh"));
        success(lib.star({b},false));
        CHECK(readFile(state+"/catalog.backup.json")==previous);
    }
    writeFile(catalog,"broken");
    {
        Library lib(root);
        CHECK(findNote(lib.merge(Library::scan(root)),b).starred&&!lib.notice().isEmpty());
        CHECK(QDir(state).entryList({"catalog.damaged-*.json"},QDir::Files).size()==1);
        auto old=json(catalog);
        auto rows=old["notes"].toArray();
        rows<<QJsonObject{{"id","missing"},{"path","gone.snb"},{"missingSince","2000-01-01T00:00:00Z"}};
        old["notes"]=rows;
        writeJson(catalog,old);
        lib.merge(Library::scan(root));
        CHECK(json(catalog)["notes"].toArray().size()==rows.size()-1);
    }
    const QByteArray future=R"({"version":42,"new":1})";
    writeFile(catalog,future);
    {
        Library lib(root);
        CHECK(lib.merge(Library::scan(root)).notes.size()==2);
        lib.star({b},false);
        success(lib.prepareOpen(b));
        CHECK(readFile(catalog)==future);
    }
}
void trash(){
    const QString root=absolute("T"),bin=root+"/.pendot/trash/";
    Library lib(root);
    const QString folder=success(lib.createFolder({},"old",3));
    const QString a=make(lib,"a","old"),b=make(lib,"b","old");
    success(lib.star({a},true));
    auto out=lib.remove({a,b});
    success(out);
    CHECK(!out.undo.isEmpty()&&lib.trash().size()==2&&!QFile::exists(a)&&!QFile::exists(b));
    success(lib.restore(out.undo,-1));
    CHECK(lib.trash().isEmpty()&&QFile::exists(a)&&QFile::exists(b));
    out=lib.remove({a,b});
    success(out);
    CHECK(QDir().rename(folder,root+"/away"));
    auto items=lib.trash();
    CHECK(items.size()==2);
    const int index=items[0].name=="a"?0:1;
    const auto &one=items[index];
    CHECK(one.name=="a"&&one.id==out.undo&&!one.folder&&one.when.isValid());
    CHECK(success(lib.restore(one.id,one.item))==a&&lib.trash().size()==1);
    make(lib,"b","old");
    CHECK(success(lib.restore(out.undo,-1))==root+"/old/b (2).snb");
    CHECK(findNote(lib.merge(Library::scan(root)),a).starred);
    out=lib.remove({a,folder});
    success(out);
    CHECK(lib.trash().size()==1&&lib.trash().first().folder&&lib.trash().first().notes==3);
    success(lib.restore(out.undo,-1));
    CHECK(QFile::exists(a)&&QFile::exists(b));
    out=lib.remove({a,b});
    success(out);
    items=lib.trash();
    CHECK(items.size()==2);
    CHECK(out.paths.size()==2);
    const auto first=readFile(out.paths[0]+doc),second=readFile(out.paths[1]+doc);
    HANDLE lock=hold(out.paths[1]+doc);
    const auto failed=lib.purge(out.undo,-1);
    CloseHandle(lock);
    rejected(failed);
    CHECK(lib.trash().size()==2&&readFile(out.paths[0]+doc)==first&&readFile(out.paths[1]+doc)==second);
    success(lib.purge(out.undo,items.first().item));
    CHECK(lib.trash().size()==1);
    success(lib.emptyTrash());
    CHECK(lib.trash().isEmpty());
    const auto parent=success(lib.createFolder({},"A",1));
    for(const auto &name:{"B","C"})success(lib.createFolder("A",name,2));
    const QStringList siblings{make(lib,"x","A/B"),make(lib,"y","A/C")};
    out=lib.remove(siblings);
    success(out);
    CHECK(QDir().rename(parent,root+"/moved"));
    const auto restored=lib.restore(out.undo,-1);
    success(restored);
    CHECK(restored.paths==siblings&&QFile::exists(siblings[0])&&QFile::exists(siblings[1]));
    const QString bad=root+"/bad.snb";
    writeFile(bad+doc,"{broken");
    out=lib.remove({bad});
    success(out);
    make(lib,"bad");
    CHECK(success(lib.restore(out.undo,-1))==root+"/bad (2).snb");
    CHECK(readFile(root+"/bad (2).snb"+doc)=="{broken"&&!json(bad+doc).isEmpty());
    const auto outside=absolute("outside"),sentinel=outside+"/秘密.snb"+doc;
    const auto content=readFile(sentinel);
    rejected(lib.purge("../../../outside",-1));
    rejected(lib.purge(outside,-1));
    CHECK(readFile(sentinel)==content);
    out=lib.remove({make(lib,"guard")});
    success(out);
    const auto batch=bin+out.undo;
    const auto entries=QDir(batch).entryList({"*.snb"},QDir::Dirs);
    CHECK(entries.size()==1);
    CHECK(QDir().rename("trash-link",batch+"/"+entries.first()+"/escape"));
    rejected(lib.purge(out.undo,-1));
    CHECK(readFile(sentinel)==content&&QFile::exists(batch));
}
QJsonObject stroke(int y,const QString &color,double thickness=12){
    return {{"color",color},{"thickness",thickness},{"points",QJsonArray{
        QJsonObject{{"x",20},{"y",y},{"p",.2}},QJsonObject{{"x",280},{"y",y},{"p",1}}}}};
}
void paint(){
    const QString root=absolute("P");
    Library lib(root);
    for(auto paper:{Paper::Blank,Paper::Grid,Paper::Lines,Paper::Canvas}){
        const QString bundle=make(lib,QString::number(int(paper)),{},paper);
        const auto manifest=json(bundle+doc);
        const auto n=findNote(Library::scan(root),bundle);
        CHECK(!n.id.isEmpty()&&!n.broken&&n.canvas==(paper==Paper::Canvas));
        const QImage image=page(bundle,-1,320);
        CHECK(!image.isNull()&&image.pixelColor(10,10)==look.paper);
        if(n.canvas){
            CHECK(manifest["mode"]=="edgeless"&&QDir(bundle+"/pages").entryList(QDir::Files).isEmpty());
            CHECK(std::abs(3*image.height()-4*image.width())<=2);
            auto canvas=manifest;
            canvas["last_position"]=QJsonObject{{"x",2560},{"y",1536}};
            canvas["tile_index"]=QJsonArray{"2,1"};
            canvas["layers"]=QJsonArray{QJsonObject{{"id","ink"},{"visible",true}}};
            writeJson(bundle+doc,canvas);
            QJsonObject tile{{"layers",QJsonArray{}},{"objects",QJsonArray{QJsonObject{
                {"type","textbox"},{"x",450},{"y",450},{"width",124},{"height",124},
                {"text",""},{"backgroundColor","#ff00ff00"}}}}};
            const auto file=bundle+"/tiles/2,1.json",cache=absolute("tile-cache");
            writeJson(file,tile);
            const auto painted=page(bundle,-1,300);
            CHECK(painted.pixelColor(150,200)==QColor(Qt::green));
            CHECK(CoverDetail::cached(bundle,-1,300,cache)==painted);
            HANDLE lock=hold(file,0);
            CHECK(CoverDetail::cached(bundle,-1,300,cache)==painted);
            CloseHandle(lock);
            continue;
        }
        CHECK(manifest["mode"]=="paged"&&manifest["page_count"]==1&&n.pages==1&&n.size==size);
        const auto order=manifest["page_order"].toArray();
        const auto meta=manifest["page_metadata"].toObject();
        CHECK(order.size()==1&&meta.size()==1&&meta.contains(order[0].toString()));
        const auto content=json(pagePath(bundle));
        CHECK(content["uuid"]==order[0]&&content["width"]==320&&content["height"]==400);
        CHECK(content["backgroundType"]==(paper==Paper::Grid?3:paper==Paper::Lines?4:0));
        CHECK(image.size()==size.toSize());
        CHECK((image.pixelColor(24,12).red()<240)==(paper==Paper::Grid));
        CHECK((image.pixelColor(12,32).red()<240)==(paper==Paper::Lines));
        CHECK((image.pixelColor(12,24).red()<240)==(paper==Paper::Grid));
    }
    QString bundle=make(lib,"art");
    const QString images=bundle+"/assets/images";
    CHECK(QDir().mkpath(images));
    QImage square(32,32,QImage::Format_RGB32);
    square.fill(Qt::green);
    CHECK(square.save(images+"/green.png"));
    auto art=json(pagePath(bundle));
    art["objects"]=QJsonArray{
        QJsonObject{{"type","image"},{"imagePath","green.png"},{"x",20},{"y",20},{"width",50},{"height",50}},
        QJsonObject{{"type","textbox"},{"text","A"},{"backgroundColor","#ff0000ff"},{"fontColor","#ffffffff"},
                    {"x",120},{"y",20},{"width",100},{"height",60},{"fontSize",28}},
        QJsonObject{{"type","unknown"}}};
    art["layers"]=QJsonArray{
        QJsonObject{{"visible",true},{"strokes",QJsonArray{
            stroke(120,"#ffff0000"),stroke(160,"#800000ff"),stroke(220,"#ff000000",.25)}}},
        QJsonObject{{"visible",false},{"strokes",QJsonArray{stroke(190,"#ff000000")}}}};
    writeJson(pagePath(bundle),art);
    const auto image=page(bundle,0,320);
    CHECK(image.pixelColor(40,40)==QColor(Qt::green)&&image.pixelColor(200,70)==QColor(Qt::blue));
    CHECK(image.pixelColor(200,120)==QColor(Qt::red)&&image.pixelColor(240,123)==QColor(Qt::red));
    CHECK(image.pixelColor(25,123)==look.paper&&image.pixelColor(160,190)==look.paper);
    CHECK(std::abs(image.pixelColor(160,160).red()-127)<=2);
    CHECK(image.pixelColor(240,220).red()>170&&image.pixelColor(240,220).red()<255);
    const QString cache=absolute("cache");
    CHECK(CoverDetail::cached(bundle,0,320,cache)==image);
    CHECK(!QDir(cache).entryList(QDir::Files).isEmpty());
    const auto checkHit=[&]{
        HANDLE lock=hold(pagePath(bundle),0);
        CHECK(page(bundle,0,320).isNull());
        CHECK(CoverDetail::cached(bundle,0,320,cache)==image);
        CloseHandle(lock);
    };
    checkHit();
    const auto oldest=cache+"/"+QString(64,'a')+".png";
    QFile stale(oldest);
    CHECK(stale.open(QIODevice::NewOnly|QIODevice::WriteOnly)&&stale.resize(200*1024*1024));
    stale.close();
    setTime(oldest,QDateTime::currentDateTimeUtc().addDays(-1));
    square.fill(Qt::yellow);
    CHECK(square.save(images+"/green.png"));
    setTime(images+"/green.png",QDateTime::currentDateTimeUtc().addSecs(-60));
    CHECK(CoverDetail::cached(bundle,0,320,cache)==image);
    success(lib.createFolder({},"gallery"));
    bundle=success(lib.move({bundle},"gallery"));
    checkHit();
    bundle=success(lib.rename(bundle,"painting"));
    checkHit();
    const auto file=pagePath(bundle);
    setTime(file,QDateTime::currentDateTimeUtc().addSecs(-60));
    CHECK(CoverDetail::cached(bundle,0,320,cache).pixelColor(40,40)==QColor(Qt::yellow));
    CHECK(!QFileInfo::exists(oldest)&&QDir(cache).entryList(QDir::Files).size()==2);
    writeFile(file,"{");
    CHECK(page(bundle,0,320).isNull());
    // Keep it valid JSON, so only the size guard rejects it.
    writeFile(file,QJsonDocument(art).toJson()+QByteArray(40*1024*1024,' '));
    CHECK(page(bundle,0,320).isNull());
}
void pdfs(){
    const QString source=absolute("原稿.pdf"),root=absolute("D");
    const QList<QSizeF> expected{{320,400},{400,320},{200,300}};
    const Library background(absolute("worker"));
    auto *worker=QThread::create([&,background]{
        CHECK(pdfSizes(source)==expected);
        CHECK(pdfPage(source,1,400).size()==QSize(400,320));
        CHECK(pdfPage(source,2,200).size()==QSize(200,300));
        QElapsedTimer timer;
        timer.start();
        const auto sizes=pdfSizes(absolute("long.pdf"));
        const auto elapsed=timer.elapsed();
        CHECK(sizes.size()==349);
        for(int i=0;i<349;++i)CHECK(sizes[i]==expected[i%3]);
        std::printf("349 PDF page sizes: %lld ms\n",static_cast<long long>(elapsed));
        CHECK(elapsed<1000);
        const auto note=success(background.importPdf({},source,1));
        const auto duplicate=success(background.duplicate(note));
        CHECK(page(duplicate,0,320).size()==QSize(320,400));
    });
    worker->start();
    CHECK(worker->wait(20000));
    delete worker;
    for(int i=0;i<4;++i){
        auto *reader=QThread::create([&]{
            CHECK(pdfSizes(source)==expected);
            CHECK(pdfPage(source,1,200).size()==QSize(200,160));
        });
        reader->start();
        CHECK(reader->wait(5000));
        delete reader;
        CHECK(pdfSizes(source)==expected);
        CHECK(pdfPage(source,2,100).size()==QSize(100,150));
    }
    CHECK(background.merge(Library::scan(absolute("worker"))).notes.size()==2);
    Library lib(root);
    success(lib.createFolder({},"folder",4));
    success(lib.createFolder({},"target",1));
    writeFile("bad.pdf","bad");
    rejected(lib.importPdf({},absolute("bad.pdf"),0));
    CHECK(Library::scan(root).notes.isEmpty());
    CHECK(QFile::copy(source,".草稿.pdf"));
    const auto cleaned=success(lib.importPdf({},absolute(".草稿.pdf"),0));
    CHECK(!QFileInfo(cleaned).fileName().startsWith('.'));
    const QString bundle=success(lib.importPdf("folder",source,2));
    CHECK(bundle==root+"/folder/原稿.snb"&&readFile(bundle+"/source.pdf")==readFile(source));
    CHECK(QFileInfo(bundle+"/.snb_marker").isFile()&&QDir(bundle+"/assets/images").exists());
    CHECK(success(lib.importPdf("folder",source,3))==root+"/folder/原稿 (2).snb");
    auto manifest=json(bundle+doc);
    const auto order=manifest["page_order"].toArray();
    const auto meta=manifest["page_metadata"].toObject();
    CHECK(order.size()==3&&meta.size()==3&&manifest["page_count"]==3);
    CHECK(manifest["pdf_path"]==bundle+"/source.pdf"&&manifest["pdf_relative_path"]=="source.pdf");
    for(int i=0;i<3;++i){
        const auto m=meta[order[i].toString()].toObject();
        CHECK(m["pdf_page"].toInt(-1)==i&&m["width"]==expected[i].width()&&m["height"]==expected[i].height());
        CHECK(!QFile::exists(pagePath(bundle,i)));
    }
    const auto note=findNote(Library::scan(root),bundle);
    CHECK(note.pages==3&&note.size==size&&note.pdf=="source.pdf");
    const auto blue=page(bundle,1,400);
    CHECK(blue.size()==QSize(400,320)&&blue.pixelColor(200,160).red()<10&&blue.pixelColor(200,160).blue()>245);
    writeJson(pagePath(bundle),{{"width",320},{"height",400},{"backgroundType",1},{"pdfPageNumber",0},
        {"layers",QJsonArray{QJsonObject{{"strokes",QJsonArray{stroke(120,"#ffff0000")}}}}}});
    const auto overlay=page(bundle,0,320);
    CHECK(overlay.pixelColor(200,120)==QColor(Qt::red)&&overlay.pixelColor(100,200).red()<10);
    manifest["last_accessed_page"]=2;
    manifest["extra"]=QJsonArray{"kept",42};
    manifest["pdf_primary_id"]="main";
    manifest["pdf_sources"]=QJsonArray{
        QJsonObject{{"id","other"},{"path",source},{"relative_path","old.pdf"}},
        QJsonObject{{"id","main"},{"path",bundle+"/source.pdf"},{"relative_path","source.pdf"}}};
    writeJson(bundle+doc,manifest);
    CHECK(page(bundle,-1,200).size()==QSize(200,300));
    const auto stamp=QDateTime::fromString("2024-02-03T04:05:06Z",Qt::ISODate);
    setTime(bundle+doc,stamp);
    const auto cache=absolute("pdf-cache");
    CHECK(CoverDetail::cached(bundle,0,320,cache)==overlay);
    success(lib.move({root+"/folder"},"target"));
    const QString path=root+"/target/folder/原稿.snb";
    HANDLE held=hold(pagePath(path),0);
    CHECK(CoverDetail::cached(path,0,320,cache)==overlay);
    CloseHandle(held);
    const auto after=json(path+doc);
    CHECK(after["pdf_path"]==path+"/source.pdf"&&after["pdf_relative_path"]=="source.pdf");
    CHECK(after["extra"]==manifest["extra"]&&QFileInfo(path+doc).lastModified()==stamp);
    const auto sources=after["pdf_sources"].toArray();
    CHECK(sources[1].toObject()["path"]==path+"/source.pdf"&&sources[1].toObject()["relative_path"]=="source.pdf");
    CHECK(sources[0].toObject()["path"]==source&&sources[0].toObject()["relative_path"]==QDir(path).relativeFilePath(source));
    const auto copy=success(lib.duplicate(path));
    CHECK(json(copy+doc)["pdf_path"]==copy+"/source.pdf");
    const auto removed=lib.remove({copy});
    success(removed);
    success(lib.duplicate(path));
    const auto restored=success(lib.restore(removed.undo,-1));
    CHECK(restored!=copy&&json(restored+doc)["pdf_path"]==restored+"/source.pdf");
    auto stale=after;
    stale["pdf_path"]=copy+"/source.pdf";
    writeJson(path+doc,stale);
    success(lib.prepareOpen(path));
    CHECK(json(path+doc)["pdf_path"]==path+"/source.pdf");
    // A correct manifest must remain openable even when replacement is denied.
    HANDLE lock=hold(path+doc);
    success(lib.prepareOpen(path));
    CloseHandle(lock);
    const QString external=absolute("outside/外部.snb");
    auto ext=manifest;
    ext.remove("pdf_sources");
    ext.remove("pdf_primary_id");
    ext["name"]="外部";
    ext["notebook_id"]="external";
    ext["pdf_path"]=absolute("not-there.pdf");
    ext["pdf_relative_path"]=QDir(external).relativeFilePath(source);
    writeJson(external+doc,ext);
    const auto adopted=success(lib.adopt({external},"target"));
    CHECK(!QFile::exists(external)&&QFile::exists(source)&&readFile(adopted+"/source.pdf")==readFile(source));
    CHECK(json(adopted+doc)["pdf_path"]==adopted+"/source.pdf"&&json(adopted+doc)["pdf_relative_path"]=="source.pdf");
    // A PDF put into an open note goes with each copy of the note.
    CHECK(QFile::copy(source,path+"/source-inner.pdf"));
    auto more=json(path+doc);
    auto list=more["pdf_sources"].toArray();
    list<<QJsonObject{{"id","inner"},{"path",path+"/source-inner.pdf"},{"relative_path","source-inner.pdf"}};
    more["pdf_sources"]=list;
    writeJson(path+doc,more);
    const auto twin=success(lib.duplicate(path));
    const auto inner=json(twin+doc)["pdf_sources"].toArray().last().toObject();
    CHECK(QFile::exists(twin+"/source-inner.pdf")&&inner["path"]==twin+"/source-inner.pdf"&&inner["relative_path"]=="source-inner.pdf");
}
void readOnlyPdf(){
    const auto source=absolute("原稿.pdf");
    const auto original=LibraryFiles::attrs(source);
    CHECK(SetFileAttributesW(LibraryFiles::native(source).c_str(),original|FILE_ATTRIBUTE_READONLY));
    Library lib(absolute("R"));
    const auto book=success(lib.importPdf({},source)),copy=book+"/source.pdf";
    CHECK(readFile(copy)==readFile(source)&&!(LibraryFiles::attrs(copy)&FILE_ATTRIBUTE_READONLY));
    // Simulate a notebook imported before the read-only fix.
    CHECK(SetFileAttributesW(LibraryFiles::native(copy).c_str(),FILE_ATTRIBUTE_READONLY));
    const auto duplicate=success(lib.duplicate(book));
    CHECK(!(LibraryFiles::attrs(duplicate+"/source.pdf")&FILE_ATTRIBUTE_READONLY));
    const auto removed=lib.remove({book,duplicate});
    success(removed);
    CHECK(!QFile::exists(book)&&lib.trash().size()==2);
    const auto pdf=removed.paths[0]+"/source.pdf",other=removed.paths[1]+doc;
    const auto first=readFile(removed.paths[0]+doc),second=readFile(other);
    HANDLE lock=hold(other);
    const auto failed=lib.purge(removed.undo);
    CloseHandle(lock);
    rejected(failed);
    CHECK(lib.trash().size()==2&&readFile(removed.paths[0]+doc)==first&&readFile(other)==second);
    CHECK(readFile(pdf)==readFile(source)&&(LibraryFiles::attrs(pdf)&FILE_ATTRIBUTE_READONLY));
    const auto list=QFileInfo(removed.paths[0]).absolutePath()+"/items.json";
    lock=hold(list);
    const auto blocked=lib.emptyTrash();
    CloseHandle(lock);
    rejected(blocked);
    CHECK(lib.trash().size()==2&&readFile(pdf)==readFile(source)&&readFile(other)==second);
    success(lib.purge(removed.undo));
    CHECK(lib.trash().isEmpty()&&!QFile::exists(removed.paths[0])&&!QFile::exists(removed.paths[1]));
    CHECK(QFile::exists(source)&&(LibraryFiles::attrs(source)&FILE_ATTRIBUTE_READONLY));
    CHECK(SetFileAttributesW(LibraryFiles::native(source).c_str(),original));
}
} // namespace

int main(int argc,char **argv){
    QGuiApplication app(argc,argv);
    CHECK(QFileInfo("原稿.pdf").isFile()&&QFileInfo("scan-link").isJunction());
    linkedParent();
    scan();
    files();
    catalog();
    trash();
    paint();
    pdfs();
    readOnlyPdf();
    QTimer::singleShot(0,&QCoreApplication::quit);
    CHECK(app.exec()==0);
    const auto source=absolute("原稿.pdf");
    CHECK(pdfSizes(source).isEmpty()&&pdfPage(source,0,320).isNull());
    std::puts("library tests passed");
}
