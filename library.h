#pragma once
#include "pdfpages.h"
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QSharedPointer>
#include <QUuid>
#include <qt_windows.h>
#include <algorithm>
#include <functional>

namespace Shelf {
struct Note {
    QString path,id,name,folder,pdf;
    QDateTime modified,opened;
    int pages=0,page=0;
    QSizeF size;
    bool canvas=false,starred=false,broken=false;
    int spine=-1;
};
struct Folder {QString path,name;int colour=-1;};
struct Trashed {QString id;int item;QString name,from;QDateTime when;int notes=0;bool folder=false;};
struct Shelved {QList<Note> notes;QList<Folder> folders;QString error;};
struct Outcome {bool ok=false;QString error,undo;QStringList paths;};
enum class Paper {Blank, Grid, Lines, Canvas};
struct PaperLook {QColor paper,line;int grid=32,lines=32;};

namespace LibraryFiles {
inline Outcome error(const QString &s){return {false,s,{},{}};}
inline Outcome done(const QStringList &paths={},const QString &undo={}){return {true,{},undo,paths};}
inline QString uuid(){return QUuid::createUuid().toString(QUuid::WithoutBraces);}
inline QString stamp(QDateTime t=QDateTime::currentDateTimeUtc()){return t.toUTC().toString(Qt::ISODateWithMs);}
inline QDateTime date(QJsonValue v){return QDateTime::fromString(v.toString(),Qt::ISODate);}
inline bool same(const QString &a,const QString &b){return a.compare(b,Qt::CaseInsensitive)==0;}
inline bool within(const QString &p,const QString &dir){
    return same(p,dir)||p.startsWith(dir.endsWith('/')?dir:dir+'/',Qt::CaseInsensitive);
}
inline bool bundle(const QString &p){return p.endsWith(".snb",Qt::CaseInsensitive);}
inline QString leaf(const QString &p){return p.section('/',-1);}
inline QString title(const QString &p){return bundle(p)?leaf(p).chopped(4):leaf(p);}
inline QString parent(const QString &p){return QFileInfo(p).absolutePath();}
inline QString join(const QString &a,const QString &b){return a.isEmpty()?b:a+(a.endsWith('/')?"":"/")+b;}
inline QString absolute(const QString &p){return QFileInfo(QDir::fromNativeSeparators(p)).absoluteFilePath();}
inline QString doc(const QString &p){return p+"/document.json";}
inline std::wstring native(const QString &p){
    QString s=QDir::toNativeSeparators(p);
    return (s.startsWith("\\\\")?"\\\\?\\UNC\\"+s.mid(2):"\\\\?\\"+s).toStdWString();
}
inline DWORD attrs(const QString &p){return GetFileAttributesW(native(p).c_str());}
inline bool missing(const QString &p){
    if(attrs(p)!=INVALID_FILE_ATTRIBUTES)return false;
    const auto e=GetLastError();
    return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;
}
inline bool link(const WIN32_FIND_DATAW &d){
    return (d.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&IsReparseTagNameSurrogate(d.dwReserved0);
}
inline bool plain(const QString &p,bool dir){
    const auto a=attrs(p);
    if(a==INVALID_FILE_ATTRIBUTES||bool(a&FILE_ATTRIBUTE_DIRECTORY)!=dir)return false;
    if(!(a&FILE_ATTRIBUTE_REPARSE_POINT))return true;
    WIN32_FIND_DATAW d;
    HANDLE h=FindFirstFileW(native(p).c_str(),&d);
    if(h==INVALID_HANDLE_VALUE)return false;
    FindClose(h);
    return !link(d)&&bool(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==dir;
}
inline bool realPath(QString p,bool allowMissing=false,const QString &root={}){
    if(p.isEmpty()||!QDir::isAbsolutePath(p)||p.contains(QChar::Null))return false;
    if(!root.isEmpty()&&!within(p,root))return false;
    for(;;){
        if(!plain(p,true)&&!(allowMissing&&missing(p)))return false;
        if(same(p,root))return true; // The library may itself live below a junction.
        QString up=parent(p);
        if(same(up,p))return root.isEmpty();
        p=up;
    }
}
// A coloured folder may have no notebooks from which to infer an Explorer move.
inline QString folderId(const QString &path){
    if(!plain(path,true))return {};
    HANDLE h=CreateFileW(native(path).c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(h==INVALID_HANDLE_VALUE)return {};
    BY_HANDLE_FILE_INFORMATION info;
    bool ok=GetFileInformationByHandle(h,&info);
    CloseHandle(h);
    if(!ok||(!info.nFileIndexHigh&&!info.nFileIndexLow))return {};
    return QString::number(info.dwVolumeSerialNumber,16)+'-'+QString::number(info.nFileIndexHigh,16)+'-'+
           QString::number(info.nFileIndexLow,16);
}
inline bool reserved(const QString &s){
    static const QRegularExpression re(R"(^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[1-9¹²³]|LPT[1-9¹²³])$)",
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(s.section('.',0,0).trimmed()).hasMatch();
}
inline bool bad(QChar c){return c.unicode()<32||QStringView(u"<>:\"/\\|?*").contains(c);}
inline bool valid(const QString &s,bool folder=false){
    return !s.isEmpty()&&s==s.trimmed()&&!s.startsWith('.')&&!s.endsWith('.')&&!reserved(s)
        &&!(folder&&bundle(s))&&std::none_of(s.cbegin(),s.cend(),bad);
}
inline QString sanitise(QString s){
    s=s.trimmed();
    for(auto &c:s)if(bad(c))c='_';
    if(s.startsWith('.'))s[0]='_';
    if(s.endsWith('.'))s[s.size()-1]='_';
    if(reserved(s))s.prepend('_');
    return s.isEmpty()?QString("PDF"):s;
}
inline bool validRelative(const QString &s){
    if(s.isEmpty())return false;
    const QStringList parts=s.split('/');
    for(int i=0;i<parts.size();++i)if(!valid(parts[i],i+1<parts.size()))return false;
    return true;
}
inline QString lengthError(const QString &s){
    return s.size()+(bundle(s)?90:0)>259?QString("路径太长，请缩短名称或减少文件夹层级。"):QString();
}
inline QString conflict(const QString &p){return "已存在同名的「"+title(p)+"」。";}
inline QString unique(const QString &p,const QSet<QString> &taken={}){
    const QString prefix=join(parent(p),title(p)),suffix=bundle(p)?".snb":"";
    QString dest=p;
    for(int i=2;i<=10000;++i){
        if(!lengthError(dest).isEmpty()||(!taken.contains(dest.toCaseFolded())&&missing(dest)))break;
        dest=prefix+" ("+QString::number(i)+")"+suffix;
    }
    return dest;
}
// Qt's rename may fall back to copy and remove. Moves within a volume must be indivisible.
inline bool relocate(const QString &a,const QString &b){
    return MoveFileExW(native(a).c_str(),native(b).c_str(),MOVEFILE_WRITE_THROUGH);
}
inline bool entries(const QString &p,auto visit){
    WIN32_FIND_DATAW data;
    HANDLE h=FindFirstFileW(native(join(p,"*")).c_str(),&data);
    if(h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    bool ok=true;
    do{
        const QString name=QString::fromWCharArray(data.cFileName);
        if(name!="."&&name!=".."&&!visit(name,data)){ok=false;break;}
    }while(FindNextFileW(h,&data));
    ok=ok&&GetLastError()==ERROR_NO_MORE_FILES;
    FindClose(h);
    return ok;
}
inline QByteArray read(const QString &file){
    // Check the tag before opening normally so Windows can hydrate cloud files.
    if(!plain(file,false))return {};
    HANDLE h=CreateFileW(native(file).c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return {};
    BY_HANDLE_FILE_INFORMATION info;
    QByteArray bytes;
    if(GetFileInformationByHandle(h,&info)&&!info.nFileSizeHigh&&info.nFileSizeLow<=128*1024*1024){
        bytes=QByteArray(info.nFileSizeLow,Qt::Uninitialized);
        DWORD got=0;
        if(!ReadFile(h,bytes.data(),info.nFileSizeLow,&got,nullptr)||got!=info.nFileSizeLow)bytes={};
    }
    CloseHandle(h);
    return bytes;
}
inline QJsonObject object(const QByteArray &bytes){return QJsonDocument::fromJson(bytes).object();}
inline QByteArray json(const QJsonObject &o){return QJsonDocument(o).toJson(QJsonDocument::Compact);}
inline bool save(const QString &path,const QByteArray &bytes){
    if(!missing(path)&&!plain(path,false))return false;
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size()&&f.commit();
}
inline bool setTime(const QString &file,FILETIME time){
    if(!plain(file,false))return false;
    HANDLE h=CreateFileW(native(file).c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    bool ok=SetFileTime(h,nullptr,nullptr,&time);
    CloseHandle(h);
    return ok;
}
inline bool readable(const QJsonObject &o){
    return o["notebook_id"].isString()||o["page_order"].isArray()||o["mode"]=="edgeless"||o["page_count"].isDouble();
}
inline Note inspect(const QString &path,const QString &folder){
    Note n;
    n.path=path;n.folder=folder;
    const auto file=doc(path);
    const auto o=object(read(file));
    n.broken=!readable(o);
    n.id=o["notebook_id"].toString();
    n.name=o["name"].toString();
    if(n.name.trimmed().isEmpty())n.name=title(path);
    n.modified=date(o["last_modified"]);
    if(!n.modified.isValid())n.modified=QFileInfo(plain(file,false)?file:path).lastModified();
    n.canvas=o["mode"]=="edgeless";
    n.page=o["last_accessed_page"].toInt();
    const auto order=o["page_order"].toArray();
    n.pages=o["page_count"].toInt(int(order.size()));
    if(!order.isEmpty()){
        const auto first=o["page_metadata"].toObject().value(order.first().toString()).toObject();
        n.size=QSizeF(first["width"].toDouble(),first["height"].toDouble());
    }
    QString pdf=o["pdf_path"].toString();
    if(pdf.isEmpty())pdf=o["pdf_relative_path"].toString();
    if(pdf.isEmpty())for(const auto &v:o["pdf_sources"].toArray()){
        const auto src=v.toObject();
        pdf=src["path"].toString();
        if(pdf.isEmpty())pdf=src["relative_path"].toString();
        if(!pdf.isEmpty())break;
    }
    n.pdf=leaf(QDir::fromNativeSeparators(pdf));
    return n;
}
inline void scanDir(Shelved &s,const QString &p,const QString &folder,const std::function<bool()> &cancelled){
    if(!entries(p,[&](const QString &name,const auto &d){
        if(cancelled&&cancelled())return false;
        if(name.startsWith('.')||!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||link(d))return true;
        const QString child=join(p,name);
        if(bundle(name))s.notes<<inspect(child,folder);
        else{
            QString rel=join(folder,name);
            s.folders<<Folder{rel,name};
            scanDir(s,child,rel,cancelled);
        }
        return true;
    }))s.error="部分文件夹无法读取，请检查权限。";
}

// A work directory only ever contains new files or verified copies.
inline bool tree(const QString &p,QStringList &files,QStringList &dirs){
    if(!plain(p,true))return false;
    dirs<<p;
    return entries(p,[&](const QString &name,const auto &d){
        if(link(d))return false;
        QString child=join(p,name);
        if(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)return tree(child,files,dirs);
        files<<child;
        return true;
    });
}
// For deletion inspect the pinned entry itself, even if it changed since enumeration.
inline HANDLE pin(const QString &path,bool dir,bool erase){
    const DWORD access=FILE_READ_ATTRIBUTES|(dir?FILE_LIST_DIRECTORY:0)|(erase?DELETE:0);
    const DWORD share=dir?FILE_SHARE_READ|FILE_SHARE_WRITE:0;
    HANDLE h=CreateFileW(native(path).c_str(),access,share,nullptr,
                         OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(h==INVALID_HANDLE_VALUE)return h;
    FILE_ATTRIBUTE_TAG_INFO info;
    if(GetFileInformationByHandleEx(h,FileAttributeTagInfo,&info,sizeof info)
       &&bool(info.FileAttributes&FILE_ATTRIBUTE_DIRECTORY)==dir
       &&(!(info.FileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||!IsReparseTagNameSurrogate(info.ReparseTag)))return h;
    CloseHandle(h);
    return INVALID_HANDLE_VALUE;
}
inline bool deleteOnClose(HANDLE h){
    FILE_DISPOSITION_INFO disposition{TRUE};
    if(SetFileInformationByHandle(h,FileDispositionInfo,&disposition,sizeof disposition))return true;
    // Don't change attributes on disk, even temporarily, if a later file prevents deletion.
    FILE_DISPOSITION_INFO_EX force{FILE_DISPOSITION_FLAG_DELETE|FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE};
    return SetFileInformationByHandle(h,FileDispositionInfoEx,&force,sizeof force);
}
inline bool discardFile(const QString &p){
    HANDLE h=pin(p,false,true);
    if(h==INVALID_HANDLE_VALUE)return false;
    const bool ok=deleteOnClose(h);
    CloseHandle(h);
    return ok;
}
inline bool discard(const QString &p){
    QStringList files,dirs;
    if(!tree(p,files,dirs))return false;
    for(const auto &f:files)if(!discardFile(f))return false;
    for(auto i=dirs.crbegin();i!=dirs.crend();++i)if(!QDir().rmdir(*i))return false;
    return true;
}
using Snapshot=QHash<QString,std::pair<qint64,QDateTime>>;
inline Snapshot snapshot(const QStringList &files){
    Snapshot state;
    for(const auto &p:files){
        const QFileInfo f(p);
        state.insert(p,{f.size(),f.lastModified()});
    }
    return state;
}
inline bool unchanged(const QString &p,const Snapshot &state){
    QStringList files,dirs;
    return tree(p,files,dirs)&&snapshot(files)==state;
}
inline bool writableCopy(const QString &p){
    const DWORD flags=attrs(p);
    if(flags==INVALID_FILE_ATTRIBUTES)return false;
    if(!(flags&FILE_ATTRIBUTE_READONLY))return true;
    const DWORD rest=flags&~FILE_ATTRIBUTE_READONLY;
    return plain(p,false)&&SetFileAttributesW(native(p).c_str(),rest?rest:FILE_ATTRIBUTE_NORMAL);
}
inline bool copyTree(const QString &a,const QString &b,Snapshot *source=nullptr){
    QStringList files,dirs;
    if(!tree(a,files,dirs))return false;
    const auto state=snapshot(files);
    for(const auto &d:dirs)if(d!=a&&!QDir().mkdir(b+d.mid(a.size())))return false;
    for(const auto &f:files){
        const QString out=b+f.mid(a.size());
        if(!QFile::copy(f,out)||(out.endsWith(".pdf",Qt::CaseInsensitive)&&!writableCopy(out)))return false;
    }
    QStringList copies,subdirs;
    if(!tree(b,copies,subdirs)||copies.size()!=files.size()||subdirs.size()!=dirs.size()||!unchanged(a,state))return false;
    for(const auto &f:files){
        const QString out=b+f.mid(a.size());
        if(!plain(out,false)||state.value(f).first!=QFileInfo(out).size())return false;
    }
    if(source)*source=state;
    return true;
}
struct Transaction {
    QList<std::function<bool()>> undo;
    bool mkdir(const QString &p){
        if(!QDir().mkdir(p))return false;
        undo<<[p]{return QDir().rmdir(p);};
        return true;
    }
    bool stage(const QString &p){
        if(!QDir().mkdir(p))return false;
        undo<<[p,id=folderId(p)]{return !id.isEmpty()&&folderId(p)==id&&discard(p);};
        return true;
    }
    bool move(const QString &a,const QString &b){
        if(a==b)return true;
        if(!relocate(a,b))return false;
        undo<<[a,b]{return relocate(b,a);};
        return true;
    }
    bool rollback(){
        bool ok=true;
        for(auto it=undo.crbegin();it!=undo.crend();++it)if(!(*it)())ok=false;
        return ok;
    }
    Outcome fail(QString message){
        if(!rollback())message+=" 部分文件无法回退，请检查原位置和目标位置。";
        return error(message);
    }
};
struct Edit {
    QString file;
    QByteArray before,after;
    FILETIME time={};
    bool apply(Transaction &tx)const{
        if(read(file)!=before||!save(file,after))return false;
        tx.undo<<[e=*this]{return read(e.file)==e.after&&save(e.file,e.before)&&setTime(e.file,e.time);};
        return setTime(file,time);
    }
};
struct Shift {QString from,to;};
inline QString remap(const QString &path,const QList<Shift> &changes){
    for(const auto &m:changes)if(within(path,m.from))return m.to+path.mid(m.from.size());
    return path;
}
inline bool primary(const QJsonObject &o,int i){
    const auto sources=o["pdf_sources"].toArray();
    const auto src=sources.at(i).toObject();
    if(o.contains("pdf_primary_id")){
        const QString id=o["pdf_primary_id"].toString();
        return !id.isEmpty()&&src["id"]==id;
    }
    if(src.contains("primary"))return src["primary"].toBool();
    if(i!=0)return false;
    for(const auto &v:sources)if(v.toObject()["primary"].toBool())return false;
    return true;
}
inline QString resolvePdf(const QString &dir,const QString &absolute,const QString &relative,bool main){
    const auto a=QDir::fromNativeSeparators(absolute),r=QDir::fromNativeSeparators(relative);
    const QString local=dir+"/source.pdf";
    if(main&&(same(leaf(a),"source.pdf")||same(leaf(r),"source.pdf"))&&plain(local,false))return local;
    if(QDir::isAbsolutePath(a)&&plain(a,false))return QDir::cleanPath(a);
    if(!r.isEmpty()){
        const QString path=QDir::cleanPath(QDir(dir).absoluteFilePath(r));
        if(plain(path,false))return path;
    }
    return {};
}

// Resolve relative paths while the old directory still exists, including PDFs beside a moved folder.
struct Changes {
    QList<Shift> moves,copies;
    QList<Edit> edits;
    QString problem;
    bool adopting=false,duplicating=false;
    void fix(QJsonObject &o,const QString &src,const QString &dest,bool main,bool top,const QString &fallback={}){
        const QString a=top?"pdf_path":"path",r=top?"pdf_relative_path":"relative_path";
        const QString abs=o.value(a).toString(),rel=o.value(r).toString().isEmpty()?fallback:o.value(r).toString();
        if(abs.isEmpty()&&rel.isEmpty())return;
        QString found=resolvePdf(src,abs,rel,main);
        if(found.isEmpty())found=resolvePdf(dest,abs,rel,main);
        if(found.isEmpty())return;
        QString file=remap(found,moves);
        if(duplicating&&!(main&&same(found,src+"/source.pdf")))file=found;
        if(adopting&&!within(found,src)){
            QString local=main?"source.pdf":"source-"+uuid()+".pdf";
            for(const auto &c:copies)if(same(c.from,found)&&same(parent(c.to),dest)){
                local=leaf(c.to);break;
            }
            file=dest+'/'+local;
            if(!missing(src+'/'+local)){problem="笔记内已有同名的 PDF。";return;}
            for(const auto &c:copies)if(same(c.to,file)){
                if(!same(c.from,found))problem="笔记内的 PDF 名称冲突。";
                o[a]=file;o[r]=local;return;
            }
            copies<<Shift{found,file};
        }
        o[a]=file;o[r]=QDir(dest).relativeFilePath(file);
    }
    void prepare(const QString &src,const QString &dest,const QString &name={},const QString &id={},bool required=false){
        const QString file=doc(src);
        const QByteArray bytes=read(file);
        QJsonObject o=object(bytes);
        if(!readable(o)){
            if(required||(!missing(file)&&bytes.isNull()))problem="无法读取「"+title(src)+"」的笔记信息。";
            return;
        }
        const auto old=o;
        if(!name.isEmpty())o["name"]=name;
        if(!id.isEmpty())o["notebook_id"]=id;
        fix(o,src,dest,true,true);
        auto sources=o.value("pdf_sources").toArray();
        for(int i=0;i<sources.size();++i){
            if(!sources.at(i).isObject())continue;
            auto s=sources.at(i).toObject();
            const bool main=primary(o,i);
            fix(s,src,dest,main,false,main?old["pdf_relative_path"].toString():QString());
            sources[i]=s;
        }
        if(!sources.isEmpty())o["pdf_sources"]=sources;
        if(old==o)return;
        WIN32_FILE_ATTRIBUTE_DATA data;
        if(!GetFileAttributesExW(native(file).c_str(),GetFileExInfoStandard,&data)){
            problem="无法读取笔记的修改时间。";return;
        }
        edits<<Edit{doc(dest),bytes,json(o),data.ftLastWriteTime};
    }
    int plan(const Shift &m,bool trash=false,const QString &name={},bool renaming=false){
        int count=0;
        auto note=[&](const QString &p){
            ++count;
            const QString dest=m.to+p.mid(m.from.size());
            if(!trash)problem=lengthError(dest);
            if(problem.isEmpty())prepare(p,dest,p==m.from?name:QString(),{},adopting||renaming);
        };
        if(bundle(m.from))note(m.from);
        else{
            QStringList files,dirs;
            if(!tree(m.from,files,dirs)){problem="文件夹中有链接或无法读取的文件。";return 0;}
            for(const auto &p:dirs){
                if(p==m.from||!bundle(p))continue;
                if(!validRelative(p.mid(m.from.size()+1)))continue;
                note(p);
                if(!problem.isEmpty())break;
            }
        }
        return count;
    }
    bool apply(Transaction &tx){
        for(const auto &m:moves)if(!tx.move(m.from,m.to)){
            problem="无法移动「"+title(m.from)+"」，请检查文件是否被占用。";return false;
        }
        for(const auto &c:copies){
            if(!QFile::copy(c.from,c.to)){problem="无法复制笔记的 PDF。";return false;}
            tx.undo<<[p=c.to]{return discardFile(p);};
            if(!writableCopy(c.to)){problem="无法设置 PDF 的文件属性。";return false;}
        }
        for(const auto &e:edits)if(!e.apply(tx)){problem="无法保存笔记信息。";return false;}
        return true;
    }
};
struct Catalog {
    QList<QJsonObject> notes,folders;
    bool writable=true;
    QByteArray encoded()const{
        QJsonArray ns,fs;
        for(const auto &n:notes)ns<<n;
        for(const auto &f:folders)fs<<f;
        return json({{"version",1},{"notes",ns},{"folders",fs}});
    }
    bool load(const QJsonObject &o){
        if(o["version"].toDouble()>1)writable=false;
        if(o["version"].toInt()<1||!o["notes"].isArray()||!o["folders"].isArray())return false;
        for(const auto &item:o["notes"].toArray()){
            const auto n=item.toObject();
            if(n["path"].toString().isEmpty()||!n["id"].isString())return false;
            notes<<n;
        }
        for(const auto &item:o["folders"].toArray()){
            const auto f=item.toObject();
            if(f["path"].toString().isEmpty())return false;
            folders<<f;
        }
        return true;
    }
    QJsonObject &note(const QString &p,const QString &id){
        for(auto &r:notes)if(same(r["path"].toString(),p)&&r["id"]==id)return r;
        notes<<QJsonObject{{"path",p},{"id",id},{"starred",false},{"opened",""},{"spine",-1}};
        return notes.last();
    }
    void colour(const QString &p,const QString &absolute,int value){
        folders.removeIf([&](const auto &r){return same(r["path"].toString(),p);});
        QJsonObject row{{"path",p},{"colour",value}};
        const auto id=value>=0?folderId(absolute):QString();
        if(!id.isEmpty())row["fileId"]=id;
        folders<<row;
    }
    void shift(const QList<Shift> &paths){
        for(auto rows:{&notes,&folders})for(auto &row:*rows){
            const auto p=row["path"].toString();
            row["path"]=remap(p,paths);
        }
    }
    void forget(const QString &p){
        for(auto rows:{&notes,&folders})rows->removeIf([&](const auto &r){return within(r["path"].toString(),p);});
    }
    void merge(Shelved &s,const QString &root){
        QHash<QString,int> live,known;
        QSet<QString> paths;
        for(const auto &n:std::as_const(s.notes)){
            ++live[n.id];paths.insert(join(n.folder,leaf(n.path)).toCaseFolded());
        }
        for(const auto &r:std::as_const(notes))if(!r["path"].toString().startsWith('.'))++known[r["id"].toString()];
        QList<QJsonObject> old=std::move(notes);
        notes.clear();
        for(auto &n:s.notes){
            n.starred=false;n.spine=-1;n.opened={};
            const auto p=join(n.folder,leaf(n.path));
            QJsonObject row;
            for(int i=0;i<old.size();++i){
                const auto &r=old.at(i);
                const auto prev=r["path"].toString();
                if(r["id"]!=n.id||prev.startsWith('.'))continue;
                if(same(prev,p)||(s.error.isEmpty()&&!n.id.isEmpty()&&live[n.id]==1&&known[n.id]==1&&!paths.contains(prev.toCaseFolded()))){
                    row=old.takeAt(i);break;
                }
            }
            if(row.isEmpty()){
                if(!n.broken)note(p,n.id);
                continue;
            }
            row.remove("missingSince");row["path"]=p;
            n.starred=row["starred"].toBool();
            n.spine=row["spine"].toInt(-1);
            n.opened=date(row["opened"]);notes<<row;
        }
        const auto now=QDateTime::currentDateTimeUtc();
        for(auto &r:old){
            if(!r["path"].toString().startsWith('.')&&s.error.isEmpty()){
                auto since=date(r.value("missingSince"));
                if(!since.isValid())r["missingSince"]=stamp(now);
                else if(since.addDays(30)<=now)continue;
            }
            notes<<r;
        }
        QHash<QString,int> byPath,byId;
        for(int i=0;i<folders.size();++i){
            const auto &row=folders.at(i);
            const auto path=row["path"].toString(),id=row["fileId"].toString();
            if(path.startsWith('.'))continue;
            byPath[path.toCaseFolded()]=i;
            if(!id.isEmpty())byId[id]=i;
        }
        for(auto &f:s.folders){
            f.colour=-1;
            int i=byPath.value(f.path.toCaseFolded(),-1);
            const auto id=byId.isEmpty()?QString():folderId(join(root,f.path));
            if(byId.contains(id))i=byId[id];
            else if(i>=0&&!id.isEmpty()&&folders.at(i).contains("fileId"))i=-1;
            if(i<0)continue;
            auto &row=folders[i];
            row["path"]=f.path;
            f.colour=row["colour"].toInt(-1);
            if(f.colour>=0&&!row.contains("fileId")){
                const auto key=folderId(join(root,f.path));
                if(!key.isEmpty())row["fileId"]=key;
            }
        }
    }
};
struct Session {
    QMutex lock;
    QString message;
    bool backed=false;
};
} // namespace LibraryFiles

class Library {
    using Catalog=LibraryFiles::Catalog;
    using Transaction=LibraryFiles::Transaction;
    using Changes=LibraryFiles::Changes;
    using Shift=LibraryFiles::Shift;
    QString root,meta,work,bin,index,backup;
    bool requireRoot;
    // Worker copies share only the session notice and first-write flag, never a live catalog.
    QSharedPointer<LibraryFiles::Session> session=QSharedPointer<LibraryFiles::Session>::create();
    void warn(const QString &text)const{
        QMutexLocker lock(&session->lock);
        session->message=text;
    }
    QString rel(const QString &path)const{return path.mid(root.size()+(root.endsWith('/')?0:1));}
    bool safeDir(const QString &path,bool allowMissing=false)const{
        return !root.isEmpty()&&LibraryFiles::realPath(path,allowMissing,root);
    }
    QString checked(QString p,bool folder=false,bool allowMissing=false)const{
        using namespace LibraryFiles;
        if(root.isEmpty())return {};
        p=QDir::fromNativeSeparators(p);
        if(p.isEmpty()||same(p,root))return folder&&safeDir(root,allowMissing)?root:QString();
        if(!QDir::isAbsolutePath(p))p=join(root,p);
        const QString relative=rel(p);
        if(!within(p,root)||!validRelative(relative)||(folder&&bundle(p)))return {};
        QString dir=root;
        if(!safeDir(dir,allowMissing))return {};
        for(const auto &part:relative.split('/')){
            dir=join(dir,part);
            if(allowMissing&&missing(dir))continue;
            WIN32_FIND_DATAW d;
            HANDLE h=FindFirstFileW(native(dir).c_str(),&d);
            if(h==INVALID_HANDLE_VALUE)return {};
            FindClose(h);
            // Reject short names that could bypass .pendot or .snb checks.
            if(!same(part,QString::fromWCharArray(d.cFileName))||!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)
               ||link(d))return {};
        }
        return dir;
    }
    bool setup()const{
        using namespace LibraryFiles;
        if(!safeDir(meta,true))return false;
        // Never recreate a configured library if its volume disappeared.
        if(!plain(meta,true)&&!(requireRoot?QDir(root).mkdir(".pendot"):QDir().mkpath(meta)))return false;
        if(!plain(meta,true))return false;
        if(!SetFileAttributesW(native(meta).c_str(),attrs(meta)|FILE_ATTRIBUTE_HIDDEN))return false;
        for(const auto &p:{work,bin})if(!plain(p,true)&&!(missing(p)&&QDir().mkdir(p)))return false;
        return true;
    }
    Catalog load()const{
        using namespace LibraryFiles;
        Catalog c;
        if(!safeDir(meta)){
            if(!missing(meta)){c.writable=false;warn("目录表不可用，仍可打开笔记。");}
            return c;
        }
        if(!missing(index)){
            const auto bytes=read(index);
            if(c.load(object(bytes))||!c.writable){
                if(!c.writable)warn("目录表版本较新，已只读打开。");
                return c;
            }
            c={};
            const QString damaged=meta+"/catalog.damaged-"+QString::number(QDateTime::currentMSecsSinceEpoch())+".json";
            if(!plain(index,false)||bytes.isNull()||!relocate(index,damaged)){
                c.writable=false;warn("目录表无法读取，仍可打开笔记。");return c;
            }
            warn("目录表已损坏，原文件已保留。");
        }
        if(!missing(backup)){
            if(!c.load(object(read(backup)))){
                const bool writable=c.writable;
                c={};c.writable=writable;
                warn("目录表备份不可用，仍可打开笔记。");
            }else if(c.writable&&save(index,c.encoded()))warn("目录表已从备份恢复，笔记文件不受影响。");
        }
        return c;
    }
    bool store(const Catalog &c,const QByteArray &before)const{
        using namespace LibraryFiles;
        if(!c.writable)return false;
        const auto bytes=c.encoded();
        if(before==bytes)return true;
        QMutexLocker lock(&session->lock);
        bool ok=setup();
        const auto current=ok?read(index):QByteArray();
        if(ok&&!missing(index)){
            Catalog existing;
            ok=existing.load(object(current))&&existing.writable&&existing.encoded()==before;
        }
        if(ok&&!session->backed){
            ok=missing(index)?(missing(backup)?save(backup,before):true)
                             :save(backup,current);
            if(ok)session->backed=true;
        }
        if(ok&&save(index,bytes))return true;
        session->message="目录表无法保存，仍可打开笔记。";
        return false;
    }
    bool update(auto change)const{
        Catalog c=load();
        const auto before=c.encoded();
        change(c);
        return store(c,before);
    }
    bool follow(const QList<Shift> &moves)const{
        QList<Shift> paths;
        for(const auto &m:moves)paths<<Shift{rel(m.from),rel(m.to)};
        return update([&](Catalog &c){c.shift(paths);});
    }
    QStringList selection(const QStringList &paths)const{
        using namespace LibraryFiles;
        QStringList all,top;
        for(const auto &p:paths){
            const QString file=checked(p);
            if(file.isEmpty())return {};
            if(!all.contains(file,Qt::CaseInsensitive))all<<file;
        }
        for(const auto &file:std::as_const(all)){
            bool nested=false;
            for(const auto &other:std::as_const(all))if(other!=file&&within(file,other)){nested=true;break;}
            if(!nested)top<<file;
        }
        return top;
    }
    Outcome create(const QString &folder,QString name,Paper paper,QSizeF size,int spine,PaperLook look,const QString &pdf)const{
        using namespace LibraryFiles;
        name=name.trimmed();
        if(!valid(name)||spine< -1||spine>7)return error("笔记名称或书脊颜色无效。");
        const QString dir=checked(folder,true,folder.isEmpty());
        if(dir.isEmpty())return error("找不到目标文件夹。");
        const QString dest=unique(join(dir,name+".snb"));
        if(!lengthError(dest).isEmpty())return error(lengthError(dest));
        const auto canvas=paper==Paper::Canvas;
        QList<QSizeF> sizes;
        QFileInfo original(pdf);
        if(!pdf.isEmpty()){
            original.stat();
            sizes=pdfSizes(pdf);
            if(sizes.isEmpty())return error("无法打开 PDF，请检查文件是否损坏或需要密码。");
            size=sizes.first().toSize();
        }else if(!canvas){
            if(!qIsFinite(size.width())||!qIsFinite(size.height())||size.isEmpty())return error("纸张大小无效。");
            sizes<<size;
        }
        if(!setup())return error("无法写入书库。");
        const QString tmp=work+'/'+uuid(),id=uuid(),now=stamp();
        Transaction tx;
        if(!tx.stage(tmp)||!QDir().mkdir(tmp+(canvas?"/tiles":"/pages"))||
           !QDir().mkpath(tmp+"/assets/images")||!save(tmp+"/.snb_marker",{}))return tx.fail("无法新建笔记。");
        if(!pdf.isEmpty()&&(!QFile::copy(pdf,tmp+"/source.pdf")||!writableCopy(tmp+"/source.pdf")
           ||original.size()!=QFileInfo(tmp+"/source.pdf").size()
           ||original.lastModified()!=QFileInfo(pdf).lastModified()))return tx.fail("PDF 已更改或无法复制。");
        const QString colour=(look.paper.isValid()?look.paper:QColor(Qt::white)).name(QColor::HexArgb);
        const QString line=(look.line.isValid()?look.line:QColor(200,200,200)).name();
        const int type=paper==Paper::Grid?3:paper==Paper::Lines?4:0;
        QJsonObject bg{{"type",type==3?"grid":type==4?"lines":"none"},{"color",colour},{"grid_color",line},
                       {"grid_spacing",qMax(1,look.grid)},{"line_spacing",qMax(1,look.lines)}};
        if(!canvas){bg["page_width"]=size.width();bg["page_height"]=size.height();}
        QJsonObject manifest{{"bundle_format_version",3},{"notebook_id",id},{"name",title(dest)},{"author",""},
                             {"created",now},{"last_modified",now},{"mode",canvas?"edgeless":"paged"},
                             {"default_background",bg},{"page_count",int(sizes.size())},{"last_accessed_page",0},
                             {"pdf_path",pdf.isEmpty()?QString():dest+"/source.pdf"}};
        QJsonObject layer{{"id",uuid()},{"name","Layer 1"},{"visible",true},{"opacity",1},{"locked",false}};
        if(canvas){
            manifest["tile_size"]=1024;manifest["tile_index"]=QJsonArray();
            manifest["layers"]=QJsonArray{layer};manifest["active_layer_index"]=0;
            manifest["last_position"]=QJsonObject{{"x",0},{"y",0}};
            manifest["position_history"]=QJsonArray();
        }else{
            QJsonArray order;
            QJsonObject metadata;
            for(int i=0;i<sizes.size();++i){
                const QString key=uuid();
                order<<key;
                const QSizeF pageSize=pdf.isEmpty()?size:QSizeF(sizes[i].toSize());
                QJsonObject m{{"width",pageSize.width()},{"height",pageSize.height()}};
                if(!pdf.isEmpty())m["pdf_page"]=i;
                metadata[key]=m;
            }
            manifest["page_order"]=order;manifest["page_metadata"]=metadata;
            if(!pdf.isEmpty())manifest["pdf_relative_path"]="source.pdf";
            else{
                const QString key=order.first().toString();
                layer["strokes"]=QJsonArray();
                QJsonObject page{{"uuid",key},{"pageIndex",0},{"width",size.width()},{"height",size.height()},
                                 {"backgroundType",type},{"pdfPageNumber",-1},{"backgroundColor",colour},
                                 {"gridColor",line},{"gridSpacing",bg["grid_spacing"]},{"lineSpacing",bg["line_spacing"]},
                                 {"activeLayerIndex",0},{"layers",QJsonArray{layer}},{"objects",QJsonArray()}};
                if(!save(tmp+"/pages/"+key+".json",json(page)))return tx.fail("无法写入空白页。");
            }
        }
        if(!save(doc(tmp),json(manifest))||!tx.move(tmp,dest))return tx.fail("无法保存新笔记。");
        if(!update([&](Catalog &c){c.note(rel(dest),id)["spine"]=spine;}))return tx.fail("无法保存目录表。");
        return done({dest});
    }
public:
    explicit Library(const QString &path,bool existingOnly=false):
        root(path.isEmpty()?QString():LibraryFiles::absolute(path)),meta(LibraryFiles::join(root,".pendot")),
        work(meta+"/work"),bin(meta+"/trash"),index(meta+"/catalog.json"),backup(meta+"/catalog.backup.json"),requireRoot(existingOnly){
        using namespace LibraryFiles;
        if(!safeDir(meta))return;
        load();
        if(!plain(work,true))return;
        const auto limit=QDateTime::currentDateTimeUtc().addSecs(-3600);
        entries(work,[&](const QString &name,const auto &d){
            const QString p=work+'/'+name;
            if(!link(d)&&QFileInfo(p).lastModified()<limit){
                if(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)discard(p);
                else discardFile(p);
            }
            return true;
        });
    }
    QString notice()const{
        QMutexLocker lock(&session->lock);
        return session->message;
    }
    static Shelved scan(const QString &path,const std::function<bool()> &cancelled={}){
        using namespace LibraryFiles;
        Shelved s;
        const QString p=absolute(path);
        if(path.isEmpty()||missing(p))return s;
        if(!realPath(p,false,p))s.error="书库目录不可用。";
        else scanDir(s,p,{},cancelled);
        if(cancelled&&cancelled())return {{},{},"已停止扫描。"};
        return s;
    }
    Shelved merge(Shelved s)const{
        Catalog c=load();
        const auto before=c.encoded();
        c.merge(s,root);
        if(LibraryFiles::plain(index,false))store(c,before);
        return s;
    }
    Outcome createFolder(const QString &parent,const QString &name,int colour=-1)const{
        using namespace LibraryFiles;
        const QString label=name.trimmed(),dir=checked(parent,true,parent.isEmpty());
        if(dir.isEmpty()||!valid(label,true)||colour< -1||colour>7)return error("文件夹名称、位置或颜色无效。");
        const QString dest=unique(join(dir,label));
        if(!lengthError(dest).isEmpty())return error(lengthError(dest));
        Transaction tx;
        if(!setup()||!tx.mkdir(dest))return error("无法新建文件夹。");
        if(!update([&](Catalog &c){c.colour(rel(dest),dest,colour);}))return tx.fail("无法保存目录表。");
        return done({dest});
    }
    Outcome createNote(const QString &folder,const QString &name,Paper paper,QSizeF size,int spine=-1,PaperLook look={})const{
        return create(folder,name,paper,size,spine,look,{});
    }
    Outcome importPdf(const QString &folder,const QString &file,int spine=-1)const{
        using namespace LibraryFiles;
        if(file.isEmpty()||!plain(absolute(file),false))return error("找不到 PDF 文件。");
        return create(folder,sanitise(QFileInfo(file).completeBaseName()),Paper::Blank,{},spine,{},absolute(file));
    }
    Outcome duplicate(const QString &path)const{
        using namespace LibraryFiles;
        const QString p=checked(path);
        if(!bundle(p))return error("找不到要复制的笔记。");
        auto name=object(read(doc(p)))["name"].toString().trimmed();
        if(!valid(name))name=title(p);
        const QString dest=unique(join(parent(p),name+" 副本.snb")),id=uuid();
        if(!lengthError(dest).isEmpty())return error(lengthError(dest));
        Changes change;
        change.duplicating=true;change.moves<<Shift{p,dest};
        change.prepare(p,dest,title(dest),id,true);
        if(!change.problem.isEmpty())return error(change.problem);
        Transaction tx;
        const QString tmp=work+'/'+uuid();
        if(!setup()||!tx.stage(tmp)||!copyTree(p,tmp))return tx.fail("无法复制笔记。");
        for(auto &edit:change.edits){
            edit.file=doc(tmp);
            if(!edit.apply(tx))return tx.fail("无法保存副本信息。");
        }
        if(!tx.move(tmp,dest))return tx.fail("无法保存副本。");
        if(!update([&](Catalog &c){c.note(rel(dest),id);}))return tx.fail("无法保存目录表。");
        return done({dest});
    }

private:
    Outcome transfer(const QStringList &paths,const QString &folder,const QString &name,bool renaming)const{
        using namespace LibraryFiles;
        const auto top=selection(paths);
        const auto dir=renaming?QString():checked(folder,true);
        if(top.isEmpty()||(!renaming&&dir.isEmpty()))return error("找不到笔记或文件夹。");
        Changes change;
        QSet<QString> reservedPaths;
        for(const auto &p:top){
            if(renaming&&!valid(name,!bundle(p)))return error("名称无效，请避开特殊字符和保留名。");
            const QString dest=renaming?join(parent(p),name+(bundle(p)?".snb":"")):join(dir,leaf(p));
            if(!renaming&&within(dir,p))return error("不能将文件夹移入自身。");
            if(!lengthError(dest).isEmpty())return error(lengthError(dest));
            if((!missing(dest)&&!(renaming&&same(p,dest)))||reservedPaths.contains(dest.toCaseFolded()))
                return error(conflict(dest));
            reservedPaths.insert(dest.toCaseFolded());
            change.moves<<Shift{p,dest};
        }
        for(const auto &m:std::as_const(change.moves)){
            change.plan(m,false,renaming&&bundle(m.from)?name:QString(),renaming&&bundle(m.from));
            if(!change.problem.isEmpty())return error(change.problem);
        }
        Transaction tx;
        if(!change.apply(tx))return tx.fail(change.problem);
        if(!follow(change.moves))return tx.fail("无法保存目录表。");
        QStringList out;
        for(const auto &path:paths)out<<remap(QDir::isAbsolutePath(path)?absolute(path):join(root,QDir::fromNativeSeparators(path)),change.moves);
        return done(out);
    }
    Outcome mark(const QStringList &paths,auto edit)const{
        using namespace LibraryFiles;
        if(paths.isEmpty())return error("请选择笔记。");
        QStringList out,ids;
        for(const auto &path:paths){
            const QString p=checked(path);
            if(!bundle(p))return error("找不到笔记。");
            const auto o=object(read(doc(p)));
            if(!readable(o))return error("无法读取笔记信息。");
            out<<p;ids<<o["notebook_id"].toString();
        }
        bool ok=update([&](Catalog &c){
            for(int i=0;i<out.size();++i)edit(c.note(rel(out[i]),ids[i]));
        });
        return ok?done(out):error("无法保存目录表。");
    }
public:
    Outcome rename(const QString &path,const QString &name)const{return transfer({path},{},name.trimmed(),true);}
    Outcome move(const QStringList &paths,const QString &folder)const{return transfer(paths,folder,{},false);}
    Outcome star(const QStringList &paths,bool on)const{
        return mark(paths,[on](QJsonObject &r){r["starred"]=on;});
    }
    Outcome setSpine(const QString &path,int spine)const{
        if(spine< -1||spine>7)return LibraryFiles::error("书脊颜色无效。");
        return mark({path},[spine](QJsonObject &r){r["spine"]=spine;});
    }
    Outcome setColour(const QString &folder,int colour)const{
        using namespace LibraryFiles;
        const auto dir=checked(folder,true);
        if(dir.isEmpty()||same(dir,root)||colour< -1||colour>7)return error("文件夹或颜色无效。");
        bool ok=update([&](Catalog &c){c.colour(rel(dir),dir,colour);});
        return ok?done({dir}):error("无法保存目录表。");
    }
    Outcome opened(const QString &path,QDateTime when)const{
        using namespace LibraryFiles;
        if(!when.isValid())return error("打开时间无效。");
        return mark({path},[when](QJsonObject &r){if(date(r.value("opened"))<when)r["opened"]=stamp(when);});
    }
    Outcome prepareOpen(const QString &path,const QHash<QString,QString> &open={},const QList<Note> *scanned=nullptr)const{
        using namespace LibraryFiles;
        const QString p=QDir::isAbsolutePath(path)?absolute(path):checked(path);
        if(!bundle(p)||(within(p,root)?checked(p).isEmpty():!realPath(p,false,p)))return error("找不到笔记。");
        for(auto it=open.cbegin();it!=open.cend();++it)if(!it.key().isEmpty()&&same(absolute(it.key()),p))return done({p});
        const auto id=object(read(doc(p)))["notebook_id"].toString();
        bool collision=false;
        if(!id.isEmpty()){
            for(auto it=open.cbegin();it!=open.cend();++it)
                if(it.value()==id&&(it.key().isEmpty()||!same(absolute(it.key()),p)))collision=true;
            if(!collision){
                // The shelf already scanned on a worker. Keep the last open-tab
                // check, any identity change and the host open in one UI turn.
                const auto notes=scanned?*scanned:scan(root).notes;
                for(const auto &n:notes)if(n.id==id&&!same(n.path,p)){collision=true;break;}
            }
        }
        const auto fresh=collision?uuid():QString();
        Changes change;
        change.prepare(p,p,{},fresh,true);
        if(!change.problem.isEmpty())return error(change.problem);
        Transaction tx;
        if(!change.apply(tx))return tx.fail(change.problem);
        if(collision&&within(p,root))update([&](Catalog &c){c.note(rel(p),id)["id"]=fresh;});
        return done({p});
    }
    Outcome adopt(const QStringList &paths,const QString &folder)const{
        return transferBundles(paths,folder,false);
    }
    Outcome returnAdopted(const QStringList &paths,const QString &originalDir)const{
        return transferBundles(paths,originalDir,true);
    }
private:
    Outcome transferBundles(const QStringList &paths,const QString &folder,bool returning)const{
        using namespace LibraryFiles;
        const QString dir=returning?absolute(folder):checked(folder,true,folder.isEmpty());
        if(returning&&(!QDir::isAbsolutePath(folder)||within(dir,root)||!realPath(dir,false,dir)))
            return error("找不到原来的文件夹。");
        if(dir.isEmpty()||paths.isEmpty())return error("请选择笔记和目标文件夹。");
        struct Import {
            Shift path;
            Changes change;
            Transaction tx;
            Snapshot source;
            QString tmp,recycled;
            bool trashed=false;
        };
        QList<Import> jobs;
        QStringList out;
        for(const auto &path:paths){
            const QString p=absolute(path),dest=join(dir,leaf(p));
            if(!bundle(p)||!valid(title(p))||!realPath(p,false,p))return error("找不到笔记。");
            if(returning){
                if(checked(p).isEmpty()||within(dir,p))return error("无法移回原来的文件夹。");
            }else if(within(p,root)||within(root,p))return error("请选择书库外的笔记。");
            if(!lengthError(dest).isEmpty())return error(lengthError(dest));
            if(!missing(dest)||out.contains(dest,Qt::CaseInsensitive))return error(conflict(dest));
            for(const auto &job:std::as_const(jobs))
                if(within(p,job.path.from)||within(job.path.from,p))return error("不能同时移入嵌套的笔记。");
            auto &job=jobs.emplaceBack();
            job.path={p,dest};out<<dest;
            job.change.adopting=!returning;
            job.change.moves<<job.path;
            job.change.plan(job.path);
            if(!job.change.problem.isEmpty())return error(job.change.problem);
            if(QDir::isAbsolutePath(QDir(dir).relativeFilePath(p)))
                job.tmp=returning?join(dir,".pendot-"+uuid()):work+'/'+uuid();
        }
        if(!setup())return error("无法写入书库。");
        auto recover=[](const Import &job){
            const auto &m=job.path;
            if(!missing(m.from))return false;
            if(!job.recycled.isEmpty()&&relocate(job.recycled,m.from))return true;
            // Windows may not report a path in the Recycle Bin. Rebuild the original before undoing the copy.
            const QString tmp=join(parent(m.from),".pendot-"+uuid());
            if(!QDir().mkdir(tmp))return false;
            bool ok=copyTree(m.to,tmp);
            for(const auto &c:job.change.copies)if(ok)ok=QFile::remove(tmp+'/'+leaf(c.to));
            for(const auto &e:job.change.edits)if(ok)ok=save(doc(tmp),e.before)&&setTime(doc(tmp),e.time);
            if(ok&&relocate(tmp,m.from))return true;
            discard(tmp);
            return false;
        };
        auto fail=[&](QString message){
            for(auto it=jobs.rbegin();it!=jobs.rend();++it){
                if(it->trashed&&!recover(*it))message+=" 完整副本保留在 "+it->path.to;
                else if(!it->tx.rollback())message+=" 请检查 "+it->path.from+" 和 "+it->path.to;
            }
            return error(message);
        };
        for(auto &job:jobs)if(!job.tmp.isEmpty()){
            if(!job.tx.stage(job.tmp)||!copyTree(job.path.from,job.tmp,&job.source))return fail("复制笔记或核对文件大小失败。");
            job.change.moves.clear();
            for(auto &c:job.change.copies)c.to=job.tmp+'/'+leaf(c.to);
            for(auto &e:job.change.edits)e.file=doc(job.tmp);
        }
        for(auto &job:jobs){
            if(!job.change.apply(job.tx))return fail(job.change.problem);
            if(!job.tmp.isEmpty()&&!job.tx.move(job.tmp,job.path.to))return fail("无法保存移入的笔记。");
        }
        // Never put an original in the system bin before every destination is complete.
        for(auto &job:jobs)if(!job.tmp.isEmpty()){
            if(!unchanged(job.path.from,job.source))return fail("原笔记已更改，请重新移入。");
            if(!QFile::moveToTrash(job.path.from,&job.recycled)){
                job.trashed=missing(job.path.from);
                return fail("无法将原笔记移入系统回收站。");
            }
            job.trashed=true;
        }
        if(returning)update([&](Catalog &c){for(const auto &job:jobs)c.forget(rel(job.path.from));});
        return done(out);
    }
    static bool batchId(const QString &id){
        const QUuid key(id);
        return !key.isNull()&&key.toString(QUuid::WithoutBraces)==id;
    }
    QString payload(const QString &id,int item,bool folder)const{
        return bin+'/'+id+'/'+QString::number(item)+(folder?"":".snb");
    }
    struct Record {Trashed label;QString original,file;};
    bool records(const QString &id,int item,QList<Record> &result)const{
        using namespace LibraryFiles;
        if(!batchId(id)||item< -1)return false;
        const auto dir=bin+'/'+id;
        if(!safeDir(dir))return false;
        const auto o=object(read(dir+"/items.json"));
        const auto when=date(o["when"]);
        const auto list=o["items"].toArray();
        if(!when.isValid()||list.isEmpty()||item>=list.size())return false;
        for(int i=0;i<list.size();++i){
            if(item!=-1&&i!=item)continue;
            const auto entry=list[i].toObject();
            const auto relative=entry["path"].toString();
            if(!validRelative(relative))return false;
            const bool folder=!bundle(relative);
            const auto file=payload(id,i,folder);
            if(missing(file))continue;
            if(!plain(file,true))return false;
            const auto from=relative.section('/',0,-2);
            result<<Record{{id,i,title(relative),from,when,entry["notes"].toInt(),folder},join(root,relative),file};
        }
        return true;
    }
    void finishBatch(const QString &id)const{
        using namespace LibraryFiles;
        const QString dir=bin+'/'+id;
        if(safeDir(dir)&&entries(dir,[](const QString &name,const auto &){return name=="items.json";})){
            discardFile(dir+"/items.json");
            QDir().rmdir(dir);
        }
    }
public:
    Outcome remove(const QStringList &paths)const{
        using namespace LibraryFiles;
        const auto top=selection(paths);
        if(top.isEmpty())return error("找不到要删除的笔记或文件夹。");
        const QString id=uuid(),dir=bin+'/'+id;
        QJsonArray items;
        Changes change;
        for(int i=0;i<top.size();++i){
            const QString file=payload(id,i,!bundle(top[i]));
            change.moves<<Shift{top[i],file};
        }
        for(const auto &m:std::as_const(change.moves)){
            const int count=change.plan(m,true);
            if(!change.problem.isEmpty())return error(change.problem);
            items<<QJsonObject{{"path",rel(m.from)},{"notes",count}};
        }
        Transaction tx;
        if(!setup()||!tx.mkdir(dir))return error("无法创建回收站。");
        const QString list=dir+"/items.json";
        if(!save(list,json({{"when",stamp()},{"items",items}})))return tx.fail("无法保存回收站清单。");
        tx.undo<<[list,dir]{
            return entries(dir,[](const QString &n,const auto &){return n=="items.json";})&&QFile::remove(list);
        };
        if(!change.apply(tx))return tx.fail(change.problem);
        if(!follow(change.moves))return tx.fail("无法保存目录表。");
        QStringList out;
        for(const auto &p:paths)out<<remap(QDir::isAbsolutePath(p)?absolute(p):join(root,QDir::fromNativeSeparators(p)),change.moves);
        return done(out,id);
    }
    QList<Trashed> trash(const std::function<bool()> &cancelled={})const{
        using namespace LibraryFiles;
        QList<Trashed> result;
        if(!safeDir(bin))return result;
        entries(bin,[&](const QString &id,const auto &){
            if(cancelled&&cancelled())return false;
            QList<Record> items;
            if(records(id,-1,items))for(const auto &r:items)result<<r.label;
            return true;
        });
        std::stable_sort(result.begin(),result.end(),[](const Trashed &a,const Trashed &b){return a.when>b.when;});
        return result;
    }
    Outcome restore(const QString &id,int item=-1)const{
        using namespace LibraryFiles;
        QList<Record> items;
        if(!records(id,item,items)||items.isEmpty())return error("找不到要还原的项目。");
        Changes change;
        QSet<QString> taken;
        QStringList out,parents;
        for(const auto &r:items){
            QString dir=parent(r.original);
            if(checked(dir,true,true).isEmpty())return error("原文件夹已被占用或包含链接。");
            while(!same(dir,root)&&missing(dir)){
                if(!parents.contains(dir,Qt::CaseInsensitive))parents.prepend(dir);
                dir=parent(dir);
            }
            const QString dest=unique(r.original,taken);
            if(!lengthError(dest).isEmpty())return error(lengthError(dest));
            taken.insert(dest.toCaseFolded());out<<dest;
            change.moves<<Shift{r.file,dest};
        }
        for(int i=0;i<items.size();++i){
            const auto &r=items[i];
            change.plan(change.moves[i],false,!r.label.folder&&r.original!=out[i]?title(out[i]):QString());
            if(!change.problem.isEmpty())return error(change.problem);
        }
        std::sort(parents.begin(),parents.end(),[](const auto &a,const auto &b){return a.size()<b.size();});
        Transaction tx;
        for(const auto &dir:parents)if(!tx.mkdir(dir))return tx.fail("无法重建原文件夹。");
        if(!change.apply(tx))return tx.fail(change.problem);
        if(!follow(change.moves))return tx.fail("无法保存目录表。");
        finishBatch(id);
        return done(out);
    }

private:
    Outcome erase(const QList<Record> &items)const{
        using namespace LibraryFiles;
        QStringList files,dirs;
        QHash<QString,QSet<QString>> batches;
        for(const auto &r:items){
            if(!safeDir(parent(r.file))||!tree(r.file,files,dirs))return error("回收站中有链接或无法读取的文件。");
            batches[r.label.id].insert(leaf(r.file));
        }
        // Pin every parent first. A junction swapped into the tree must never redirect deletion.
        QList<HANDLE> handles;
        const auto close=qScopeGuard([&]{for(auto h:handles)CloseHandle(h);});
        auto reserve=[&](const QString &path,bool isDir,bool erase){
            HANDLE h=pin(path,isDir,erase);
            if(h==INVALID_HANDLE_VALUE)return false;
            handles<<h;
            return true;
        };
        const auto refused=error("回收站中有链接、被占用或无法访问的文件。");
        for(const auto &p:{root,meta,bin})if(!reserve(p,true,false))return refused;
        for(auto it=batches.cbegin();it!=batches.cend();++it){
            const auto dir=bin+'/'+it.key();
            bool complete=true;
            if(!entries(dir,[&](const QString &name,const auto &){
                if(!same(name,"items.json")&&!it->contains(name.toLower()))complete=false;
                return true;
            }))return refused;
            // The last item also removes the manifest. Reserve it before marking anything for deletion.
            if(complete){
                dirs.prepend(dir);
                files<<dir+"/items.json";
            }else if(!reserve(dir,true,false))return refused;
        }
        const int firstDir=handles.size();
        for(const auto &dir:dirs)if(!reserve(dir,true,true))return refused;
        const int firstFile=handles.size();
        for(const auto &file:files)if(!reserve(file,false,true))return refused;
        for(int i=firstFile;i<handles.size();++i){
            if(deleteOnClose(handles[i]))continue;
            FILE_DISPOSITION_INFO disposition{FALSE};
            while(i>firstFile)SetFileInformationByHandle(handles[--i],FileDispositionInfo,&disposition,sizeof disposition);
            return error("无法彻底删除文件。");
        }
        while(handles.size()>firstFile)CloseHandle(handles.takeLast());
        while(handles.size()>firstDir){
            if(!deleteOnClose(handles.last()))
                return error("部分空文件夹无法移除。");
            CloseHandle(handles.takeLast());
        }
        while(handles.size()>3)CloseHandle(handles.takeLast());
        update([&](Catalog &c){for(const auto &r:items)c.forget(rel(r.file));});
        return done();
    }
public:
    Outcome purge(const QString &id,int item=-1)const{
        QList<Record> items;
        if(!records(id,item,items)||items.isEmpty())return LibraryFiles::error("回收站项目无效。");
        return erase(items);
    }
    Outcome emptyTrash()const{
        using namespace LibraryFiles;
        QList<Record> items;
        if(missing(bin))return done();
        if(!safeDir(bin)||!entries(bin,[&](const QString &id,const auto &){return records(id,-1,items);}))
            return error("无法安全读取回收站。");
        return items.isEmpty()?done():erase(items);
    }
};
} // namespace Shelf
