#pragma once
#include "library.h"
#include "pdfpages.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <algorithm>
#include <cmath>

namespace Shelf {
namespace CoverDetail {
constexpr qint64 pageLimit=40*1024*1024,cacheLimit=200*1024*1024;

inline QPointF point(const QJsonObject &o){return {o["x"].toDouble(),o["y"].toDouble()};}
inline QColor colour(const QJsonValue &v,QColor fallback){
    const QColor c(v.toString());
    return c.isValid()?c:fallback;
}

struct Sample { QPointF pos; double pressure; };
inline void stroke(QPainter &p,const QJsonObject &line){
    const QColor colour(line["color"].toString());
    const double radius=line["thickness"].toDouble(5)/2;
    const auto raw=line["points"].toArray();
    if(!colour.isValid()||radius<=0||radius>1e6||raw.isEmpty())return;
    QList<Sample> pts;
    pts.reserve(raw.size());
    for(const auto &v:raw){
        const auto o=v.toObject();
        if(!o["x"].isDouble()||!o["y"].isDouble())continue;
        pts.append({point(o),std::clamp(o["p"].toDouble(1),0.,1.)});
    }
    if(pts.isEmpty())return;
    // Interpolate both the centre and the pressure, as in VectorLayer.
    const int n=pts.size(),steps=n>2?4:1,count=(n-1)*steps+1;
    auto sample=[&](int k){
        if(k%steps==0)return pts.at(k/steps);
        const int i=k/steps;
        const auto &a=pts.at(std::max(0,i-1)),&b=pts.at(i),&c=pts.at(i+1),&d=pts.at(std::min(n-1,i+2));
        const double t=double(k%steps)/steps;
        auto curve=[t](auto w,auto x,auto y,auto z){
            return x+((y-w)+((2*w-5*x+4*y-z)+(3*(x-y)+z-w)*t)*t)*(.5*t);
        };
        return Sample{curve(a.pos,b.pos,c.pos,d.pos),
                      std::clamp(curve(a.pressure,b.pressure,c.pressure,d.pressure),.1,1.)};
    };
    // Fill the ribbon and caps once so the highlighter never darkens at overlaps.
    QPainterPath shape;
    shape.setFillRule(Qt::WindingFill);
    if(n>1){
        QPolygonF outline(2*count);
        Sample prev=pts.first(),cur=prev;
        for(int i=0;i<count;++i){
            const auto next=i+1<count?sample(i+1):cur;
            const QPointF t=next.pos-prev.pos;
            const double length=std::hypot(t.x(),t.y());
            const QPointF normal=length<.0001?QPointF(0,1):QPointF(-t.y(),t.x())/length;
            const QPointF offset=normal*(radius*cur.pressure);
            outline[i]=cur.pos-offset;
            outline[2*count-i-1]=cur.pos+offset;
            prev=cur;cur=next;
        }
        shape.addPolygon(outline);
        shape.closeSubpath();
    }
    auto cap=[&](const Sample &s){shape.addEllipse(s.pos,radius*s.pressure,radius*s.pressure);};
    cap(pts.first());
    if(n>1)cap(pts.last());
    p.fillPath(shape,colour);
}

// Markdown in a notebook must not load arbitrary external resources.
class TextDocument:public QTextDocument {
    QVariant loadResource(int,const QUrl &)override{return {};}
};
inline void textBox(QPainter &p,const QJsonObject &o,QRectF box){
    const auto bg=colour(o["backgroundColor"],QColor(255,255,255,160));
    p.fillRect(box,bg);
    if(o["showBorder"].toBool(true)){
        const int c=bg.lightness()<100?100:180;
        p.setPen(QPen(QColor(c,c,c,120),1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(box);
    }
    QString text=o["text"].toString();
    if(text.isEmpty()||!qobject_cast<QGuiApplication*>(QCoreApplication::instance()))return;
    const auto align=o["alignment"].toString();
    const auto alignment=align=="center"?Qt::AlignHCenter:align=="right"?Qt::AlignRight:Qt::AlignLeft;
    const auto ink=colour(o["fontColor"],QColor(60,60,60));
    const bool current=o["textLayoutVersion"].toInt()==1;
    const double pad=current?6:2,px=o["fontSize"].toDouble();
    const auto rect=box.adjusted(pad,pad,-pad,-pad);
    if(rect.isEmpty())return;
    QFont font;
    if(const auto family=o["fontFamily"].toString();!family.isEmpty())font.setFamily(family);
    font.setPixelSize(qRound(std::clamp(px>0?px:16.,1.,4096.)));
    p.setClipRect(rect,Qt::IntersectClip);
    if(!current&&!text.contains('#')&&!text.contains('*')&&!text.contains('>')&&
       !text.contains('[')&&!text.contains("- ")&&!text.contains(QChar(96))){
        if(px<=0){
            font.setPixelSize(int(std::clamp(box.height()*.75,1.,4096.)));
            const double w=QFontMetricsF(font).horizontalAdvance(text);
            if(w>rect.width())font.setPixelSize(std::max(1,int(font.pixelSize()*rect.width()/w)));
        }
        p.setPen(ink);
        p.setFont(font);
        p.drawText(rect,int(alignment)|(px>0?int(Qt::AlignTop)|Qt::TextWordWrap:int(Qt::AlignVCenter)),text);
        return;
    }
    TextDocument doc;
    doc.setDefaultFont(font);
    doc.setDocumentMargin(0);
    if(current)text.replace("\r\n","\n").replace("\n","  \n");
    doc.setMarkdown(text,{QTextDocument::MarkdownDialectGitHub,QTextDocument::MarkdownNoHTML});
    QTextCursor cursor(&doc);
    cursor.select(QTextCursor::Document);
    QTextCharFormat format;
    format.setForeground(ink);
    cursor.mergeCharFormat(format);
    QTextBlockFormat block;
    block.setAlignment(alignment);
    cursor.mergeBlockFormat(block);
    if(current){
        for(auto b=doc.begin();b.isValid();b=b.next()){
            const int level=b.blockFormat().headingLevel();
            if(level<1||level>6)continue;
            cursor.setPosition(b.position());
            cursor.select(QTextCursor::BlockUnderCursor);
            QTextCharFormat heading;
            heading.setProperty(QTextFormat::FontPixelSize,qRound(font.pixelSize()*(1.7-.1*level)));
            heading.setProperty(QTextFormat::FontSizeAdjustment,0);
            heading.setFontWeight(QFont::Bold);
            cursor.mergeCharFormat(heading);
        }
    }
    doc.setTextWidth(rect.width());
    p.translate(rect.topLeft());
    if(!current&&px<=0&&doc.size().height()>rect.height()){
        const double scale=rect.height()/doc.size().height();
        p.scale(scale,scale);
    }
    doc.drawContents(&p);
}

struct Object {
    QJsonObject data;
    QPointF offset;
    QString image;
    void paint(QPainter &p)const{
        QRectF box(point(data)+offset,QSizeF(data["width"].toDouble(),data["height"].toDouble()));
        QImage asset;
        if(data["type"]=="image"){
            if(!image.isEmpty())asset.load(image);
            if(asset.isNull())asset.loadFromData(QByteArray::fromBase64(data["embeddedImageData"].toString().toLatin1()));
            if(asset.isNull())return;
            if(box.isEmpty())box.setSize(asset.size());
        }
        if(box.isEmpty())return;
        p.save();
        p.translate(box.center());
        p.rotate(data["rotation"].toDouble());
        p.translate(-box.center());
        if(asset.isNull())textBox(p,data,box);
        else p.drawImage(box,asset);
        p.restore();
    }
};
struct Tile {QPointF offset; QJsonArray strokes;};
struct Layer {
    bool visible=true;
    double opacity=1;
    QList<Tile> tiles;
    QList<Object> objects;
    void drawInk(QPainter &p)const{
        for(const auto &tile:tiles){
            p.save();
            p.translate(tile.offset);
            for(const auto &v:tile.strokes)stroke(p,v.toObject());
            p.restore();
        }
    }
    void paint(QPainter &p){
        if(!visible)return;
        std::stable_sort(objects.begin(),objects.end(),[](const auto &a,const auto &b){
            return a.data["zOrder"].toInt()<b.data["zOrder"].toInt();
        });
        for(const auto &obj:std::as_const(objects))obj.paint(p);
        if(opacity<=0||tiles.isEmpty())return;
        if(opacity>=1){drawInk(p);return;}
        // Layer opacity applies to the composited ink, including intersections.
        QImage buffer(p.device()->width(),p.device()->height(),QImage::Format_ARGB32_Premultiplied);
        if(buffer.isNull())return;
        buffer.fill(Qt::transparent);
        QPainter ink(&buffer);
        ink.setRenderHints(p.renderHints());
        ink.setWorldTransform(p.worldTransform());
        drawInk(ink);
        ink.end();
        p.save();
        p.resetTransform();
        p.setOpacity(opacity);
        p.drawImage(0,0,buffer);
        p.restore();
    }
};

struct Scene {
    QString bundle,pdf,pageId;
    QJsonObject doc,meta;
    QFileInfo manifest;
    struct Part {QFileInfo file; QPointF offset;};
    QList<Part> parts;
    int width=0,pdfIndex=-1,type=0,spacing=0;
    QColor paper,line;
    QRectF view;
    QList<Layer> layers;
    QHash<QString,int> byId;
    qint64 remaining=pageLimit;

    static QJsonObject read(const QFileInfo &info){
        QFile file(info.filePath());
        if(!file.open(QIODevice::ReadOnly))return {};
        const auto bytes=file.read(info.size()+1);
        if(bytes.size()!=info.size()||file.error()!=QFile::NoError)return {};
        return QJsonDocument::fromJson(bytes).object();
    }
    bool part(const QFileInfo &file,QPointF offset={}){
        if(!LibraryFiles::plain(file.absolutePath(),true)||!LibraryFiles::plain(file.filePath(),false)
           ||file.size()<=0||file.size()>remaining)return false;
        remaining-=file.size();
        parts.append({file,offset});
        return true;
    }
    void defineLayers(const QJsonArray &defs){
        // An object with affinity K is painted immediately before layer K+1.
        layers.resize(std::max(1,int(defs.size()))+1);
        for(int i=0;i<defs.size();++i){
            const auto def=defs[i].toObject();
            layers[i].visible=def["visible"].toBool(true);
            layers[i].opacity=def["opacity"].toDouble(1);
            if(const auto id=def["id"].toString();!id.isEmpty())byId.insert(id,i);
        }
    }
    void add(const QJsonObject &data,QPointF offset={}){
        const auto saved=data["layers"].toArray();
        if(layers.isEmpty())defineLayers(saved);
        for(int i=0;i<saved.size();++i){
            const auto layer=saved[i].toObject();
            const auto id=layer["id"].toString();
            const int index=byId.isEmpty()||id.isEmpty()?i:byId.value(id,-1);
            if(index<0||index>=layers.size()-1)continue;
            const auto strokes=layer["strokes"].toArray();
            if(!strokes.isEmpty())layers[index].tiles.append({offset,strokes});
        }
        const auto objects=data["objects"].toArray();
        for(const auto &v:objects){
            const auto data=v.toObject();
            const int affinity=data["layerAffinity"].toInt(-1);
            if(affinity< -1||affinity>=layers.size()-1||!data["visible"].toBool(true))continue;
            auto &layer=layers[affinity+1];
            if(!layer.visible)continue;
            QString path;
            if(data["type"]=="image"){
                const auto name=QDir::fromNativeSeparators(data["imagePath"].toString());
                if(!name.isEmpty()&&!name.startsWith("//")){
                    if(QDir::isAbsolutePath(name))path=name;
                    else if(QFileInfo(name).fileName()==name)path=bundle+"/assets/images/"+name;
                }
            }else if(data["type"]!="textbox")continue;
            layer.objects.append({data,offset,path});
        }
    }
    QString sourceFile(const QJsonObject &source,bool main,int *index=nullptr)const{
        const auto absolute=source["path"].toString(main?doc["pdf_path"].toString():QString());
        const auto relative=source["relative_path"].toString(main?doc["pdf_relative_path"].toString():QString());
        auto path=LibraryFiles::resolvePdf(bundle,absolute,relative,main);
        if(path.isEmpty()&&source["bundled"].toBool()){
            const auto file=source["bundled_file"].toString();
            if(file.isEmpty())return {};
            if(index)*index=source["page_map"].toObject()[QString::number(*index)].toInt(-1);
            path=QDir(bundle).absoluteFilePath(file);
        }
        return path;
    }
    bool resolve(const QString &id){
        const auto sources=doc["pdf_sources"].toArray();
        bool primary=id.isEmpty();
        QJsonObject source;
        for(int i=0;i<sources.size();++i){
            const auto s=sources[i].toObject();
            const bool main=LibraryFiles::primary(doc,i);
            if(id.isEmpty()?!main:s["id"]!=id)continue;
            source=s;
            primary=main;
            break;
        }
        if(!id.isEmpty()&&source.isEmpty())return false;
        pdf=sourceFile(source,primary,&pdfIndex);
        return !pdf.isEmpty()&&pdfIndex>=0;
    }
    QByteArray cacheKey()const{
        const auto id=doc["notebook_id"].toString();
        if(id.trimmed().isEmpty())return {};
        // Renames and PDF moves preserve the manifest time but can change its length.
        QJsonArray key{id,pageId,width,manifest.lastModified().toMSecsSinceEpoch(),doc["default_background"],meta};
        auto stamp=[&](const QFileInfo &file){
            key.append(file.size());
            key.append(file.lastModified().toMSecsSinceEpoch());
        };
        for(const auto &item:parts){
            key.append(item.offset.x());
            key.append(item.offset.y());
            stamp(item.file);
        }
        if(pageId.isEmpty()){
            key.append(doc["last_position"]);
            key.append(doc["tile_size"]);
            key.append(doc["layers"]);
        }else{
            // Page JSON may override the manifest's choice of PDF source.
            const auto sources=doc["pdf_sources"].toArray();
            bool primary=false;
            auto stampPdf=[&](const QJsonObject &source,bool main){
                const auto file=sourceFile(source,main);
                key.append(source["id"]);
                key.append(main);
                key.append(source["page_map"]);
                if(!file.isEmpty())stamp(QFileInfo(file));
                else key.append(QJsonValue::Null);
            };
            for(int i=0;i<sources.size();++i){
                const bool main=LibraryFiles::primary(doc,i);
                stampPdf(sources[i].toObject(),main);
                primary=primary||main;
            }
            if(!primary&&(!doc["pdf_path"].toString().isEmpty()||!doc["pdf_relative_path"].toString().isEmpty()))
                stampPdf({},true);
        }
        return QCryptographicHash::hash(QJsonDocument(key).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256);
    }
    bool canvas(){
        const auto centre=point(doc["last_position"].toObject());
        if(std::abs(centre.x())>1e12||std::abs(centre.y())>1e12)return false;
        view=QRectF(0,0,768,1024);
        view.moveCenter(centre);
        const int tile=doc["tile_size"].toInt(1024);
        if(tile<1||tile>1000000)return false;
        // Objects and strokes can extend beyond their owner tile.
        const auto nearby=view.adjusted(-tile,-tile,tile,tile);
        const auto index=doc["tile_index"].toArray();
        for(const auto &v:index){
            const auto coords=v.toString().split(',');
            if(coords.size()!=2)continue;
            bool a=false,b=false;
            const int x=coords[0].toInt(&a),y=coords[1].toInt(&b);
            const QPointF offset(double(x)*tile,double(y)*tile);
            if(!a||!b||!nearby.intersects(QRectF(offset,QSizeF(tile,tile))))continue;
            if(!part(QFileInfo(bundle+"/tiles/"+QString::number(x)+","+QString::number(y)+".json"),offset))return false;
        }
        return true;
    }
    bool load(const QString &path,int index,int pixels){
        if(index< -1||pixels<=0||pixels>16384||path.isEmpty())return false;
        bundle=QFileInfo(path).absoluteFilePath();
        width=pixels;
        manifest=QFileInfo(bundle+"/document.json");
        if(!LibraryFiles::plain(bundle,true)||!LibraryFiles::plain(manifest.filePath(),false)||manifest.size()>pageLimit)return false;
        doc=read(manifest);
        if(doc.isEmpty())return false;
        const auto bg=doc["default_background"].toObject();
        paper=colour(bg["color"],Qt::white);
        line=colour(bg["grid_color"],QColor(200,200,200));
        const auto pattern=bg["type"].toString().toLower();
        type=pattern=="grid"?3:pattern=="lines"?4:0;
        spacing=bg[type==3?"grid_spacing":"line_spacing"].toInt(32);
        const bool edgeless=doc["mode"].toString().compare("edgeless",Qt::CaseInsensitive)==0;
        const auto order=doc["page_order"].toArray();
        if(index==-1)index=edgeless?0:std::clamp(doc["last_accessed_page"].toInt(),0,std::max(0,int(order.size())-1));
        if(edgeless)return index==0&&canvas();
        if(index>=order.size())return false;
        pageId=order[index].toString();
        if(pageId.isEmpty()||pageId.contains('/')||pageId.contains('\\')||pageId.contains(':')||pageId.contains(QChar::Null))return false;
        meta=doc["page_metadata"].toObject()[pageId].toObject();
        const QFileInfo file(bundle+"/pages/"+pageId+".json");
        if(file.exists())return part(file);
        return meta["pdf_page"].toInt(-1)>=0&&LibraryFiles::missing(file.filePath());
    }
    bool loadContent(){
        if(pageId.isEmpty()){
            const auto defs=doc["layers"].toArray();
            if(!defs.isEmpty())defineLayers(defs);
            for(const auto &item:std::as_const(parts)){
                const auto data=read(item.file);
                if(data.isEmpty())return false;
                add(data,item.offset);
            }
            return true;
        }
        const auto bg=doc["default_background"].toObject();
        QJsonObject data;
        if(!parts.isEmpty()){
            data=read(parts.constFirst().file);
            if(data.isEmpty()||(!data.contains("width")&&!data.contains("backgroundType")&&
               !data.contains("layers")&&!data.contains("objects")))return false;
        }
        const double w=data["width"].toDouble(meta["width"].toDouble(816));
        const double h=data["height"].toDouble(meta["height"].toDouble(1056));
        if(w<=0||h<=0||w>1e6||h>1e6)return false;
        view=QRectF(0,0,w,h);
        paper=colour(data["backgroundColor"],paper);
        line=colour(data["gridColor"],line);
        pdfIndex=data["pdfPageNumber"].toInt(meta["pdf_page"].toInt(-1));
        type=data["backgroundType"].toInt(pdfIndex>=0?1:type);
        spacing=data[type==3?"gridSpacing":"lineSpacing"].toInt(bg[type==3?"grid_spacing":"line_spacing"].toInt(32));
        if(type==1&&(pdfIndex<0||!resolve(data["pdfSourceId"].toString(meta["pdf_source"].toString()))))return false;
        add(data);
        return true;
    }
    void guides(QPainter &p,double scale)const{
        if(spacing<=0||(type!=3&&type!=4))return;
        QColor ink=line;
        ink.setAlphaF(line.alphaF()*std::min(1.,scale));
        p.setPen(QPen(ink,std::max(1.,1/scale)));
        auto lines=[&](double start,double end,bool vertical){
            for(double t=(std::floor(start/spacing)+1)*spacing;t<end;t+=spacing){
                if(vertical)p.drawLine(QPointF(t,view.top()),QPointF(t,view.bottom()));
                else p.drawLine(QPointF(view.left(),t),QPointF(view.right(),t));
            }
        };
        if(type==3)lines(view.left(),view.right(),true);
        lines(view.top(),view.bottom(),false);
    }
    QImage render(){
        if(!loadContent())return {};
        const double scale=width/view.width(),height=scale*view.height();
        if(height>32767||height*width>64*1024*1024)return {};
        QImage result(width,std::max(1,qRound(height)),QImage::Format_ARGB32_Premultiplied);
        if(result.isNull())return {};
        result.fill(paper);
        QPainter p(&result);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if(!pdf.isEmpty()){
            const auto image=pdfPage(pdf,pdfIndex,width);
            if(image.isNull())return {};
            p.drawImage(result.rect(),image);
        }
        p.scale(scale,scale);
        p.translate(-view.topLeft());
        guides(p,scale);
        p.setRenderHint(QPainter::Antialiasing);
        for(auto &layer:layers)layer.paint(p);
        p.end();
        return result;
    }
};

inline void prune(const QDir &dir){
    const auto files=dir.entryInfoList({"*.png"},QDir::Files|QDir::NoSymLinks,QDir::Time);
    qint64 size=0;
    for(const auto &file:files)size+=file.size();
    for(auto it=files.crbegin();size>cacheLimit&&it!=files.crend();++it){
        const auto name=it->completeBaseName().toLatin1();
        if(name.size()==64&&QByteArray::fromHex(name).toHex()==name&&QFile::remove(it->filePath()))size-=it->size();
    }
}
inline QImage cached(const QString &bundle,int index,int width,const QString &directory){
    Scene scene;
    if(!scene.load(bundle,index,width))return {};
    if(!LibraryFiles::realPath(directory,true))return scene.render();
    const auto key=scene.cacheKey();
    if(key.isEmpty())return scene.render();
    const QDir dir(directory);
    const auto path=dir.filePath(QString::fromLatin1(key.toHex())+".png");
    static QMutex mutex;
    {
        QMutexLocker lock(&mutex);
        QFile file(path);
        if(LibraryFiles::plain(path,false)&&file.open(QIODevice::ReadWrite|QIODevice::ExistingOnly)){
            QImage hit;
            if(hit.load(&file,"PNG")&&hit.width()==width){
                // Windows may defer access time updates, so use our own LRU clock.
                file.setFileTime(QDateTime::currentDateTimeUtc(),QFileDevice::FileModificationTime);
                return hit.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            }
        }
    }
    const auto result=scene.render();
    if(result.isNull())return {};
    QMutexLocker lock(&mutex);
    if(QDir().mkpath(directory)&&LibraryFiles::realPath(directory)&&
       (LibraryFiles::missing(path)||LibraryFiles::plain(path,false))){
        QSaveFile file(path);
        if(file.open(QIODevice::WriteOnly)&&result.save(&file,"PNG")&&file.commit())prune(dir);
    }
    return result;
}
} // namespace CoverDetail

inline QImage page(const QString &bundle,int index,int width){
    CoverDetail::Scene scene;
    return scene.load(bundle,index,width)?scene.render():QImage();
}
inline QImage cover(const Note &note,int index,int width){
    const auto root=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return CoverDetail::cached(note.path,index,width,root.isEmpty()?QString():root+"/pendot-covers");
}
} // namespace Shelf
