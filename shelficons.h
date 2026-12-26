#pragma once
#include <QApplication>
#include <QBuffer>
#include <QIcon>
#include <QImageReader>
#include <QPalette>
#include <QPixmapCache>
#include <QStyleHints>

namespace Shelf {
struct Colors {
    QColor bg,side,card,line,text,sub,primary,primaryText,hover,warn,accent,frame;
    static Colors of(bool dark){
        return dark?Colors{0x1e1f22,0x17181a,0x2b2c2f,0x3a3c40,0xececec,0xa4a9b0,0xececec,0x1b1b1b,0x35373b,0xf2958b,0x8ab4f8,0x4d4d4d}
                   :Colors{0xf4f5f7,0xeaecef,0xffffff,0xd9dce1,0x1b1b1b,0x5a6068,0x1b1b1b,0xffffff,0xe6e8eb,0xb3372b,0x1a73e8,0xc9ccd1};
    }
    static Colors current(){
        // A palette installed at startup can outlive a system theme switch.
        const auto scheme=QGuiApplication::styleHints()->colorScheme();
        if(scheme!=Qt::ColorScheme::Unknown)return of(scheme==Qt::ColorScheme::Dark);
        const auto w=QApplication::palette().color(QPalette::Window);
        return of(.299*w.redF()+.587*w.greenF()+.114*w.blueF()<.5);
    }
    bool dark()const{return bg.lightness()<128;}
};
inline QColor ink(int index){
    static constexpr QRgb inks[]={0x3f6b8c,0x4e7d5b,0xb5653a,0x8a5a83,0xb08a2e,0x5b6470,0xa34848,0x2f7f86};
    return inks[index>=0&&index<8?index:5];
}
// The same eight colours are too dark for a folder on a dark card.
inline QColor folderInk(int index){return Colors::current().dark()?ink(index).lighter(122):ink(index);}
inline int autoInk(const QString &key){return int(qHash(key.toCaseFolded(),0)%8);}

// Paths from design/shelf/shelf.html. Keep a separate raster for each display scale.
inline QByteArray glyphSvg(const QString &name,const QColor &color){
    int box=20;
    QByteArray body,path;
    bool solid=false;
    if(name=="brand"){
        box=28;
        body=R"(<rect x="2" y="2" width="24" height="24" rx="5" fill="white" stroke="#c9ccd1" stroke-width="1.5"/>
            <path d="M7.5 18.5C9.2 13.5 11.4 9.5 12.6 10.2C13.7 10.9 11.8 16.8 13.6 17.2C15.1 17.5 16.5 12.2 17.9 13.1C19 13.8 17.9 17.2 19.6 17.4" stroke="#1b1b1b"/>
            <circle cx="21.5" cy="17.4" r="2.1" fill="#1a73e8" stroke="none"/>)";
    }else if(name=="back")path="M11.5 5.5L7 10L11.5 14.5M7.5 10H15.5";
    else if(name=="all"){
        body=R"(<rect x="4" y="3.5" width="12" height="13" rx="1"/>)";
        path="M7.5 3.5V16.5M10.5 7.5H13.5M10.5 10.5H13.5";
    }else if(name=="recent"){
        body=R"(<circle cx="10" cy="10" r="6.5"/>)";
        path="M10 6.5V10L12.5 11.5";
    }else if(name=="starred"||name=="star"){
        solid=name=="star";
        path="M10 3.5L11.95 7.45L16.3 8.08L13.15 11.15L13.9 15.5L10 13.45L6.1 15.5L6.85 11.15L3.7 8.08L8.05 7.45Z";
    }else if(name=="pdf")path="M5.5 3.5H11.5L15 7V16.5H5.5ZM11.5 3.5V7H15M8 10.5H12.5M8 13.5H11";
    else if(name=="outside")path="M8.5 4H5Q3.5 4 3.5 5.5V15Q3.5 16.5 5 16.5H14.5Q16 16.5 16 15V11.5M11.5 3.5H16.5V8.5M16 4L9 11";
    else if(name=="trash")path="M4.5 6H15.5M8 6V4.2Q8 3.5 8.7 3.5H11.3Q12 3.5 12 4.2V6M6 6L6.7 15.8Q6.8 16.5 7.5 16.5H12.5Q13.2 16.5 13.3 15.8L14 6";
    else if(name=="root"){
        box=16;
        path="M2.5 4.5Q2.5 3.5 3.5 3.5H6.5L8 5H12.5Q13.5 5 13.5 6V11.5Q13.5 12.5 12.5 12.5H3.5Q2.5 12.5 2.5 11.5Z";
    }else if(name=="folder"){
        box=28;
        solid=true;
        path="M3 7.5C3 6.12 4.12 5 5.5 5H10.6C11.2 5 11.78 5.26 12.18 5.72L13.6 7.35C13.85 7.64 14.22 7.8 14.6 7.8H22.5C23.88 7.8 25 8.92 25 10.3V20.5C25 21.88 23.88 23 22.5 23H5.5C4.12 23 3 21.88 3 20.5Z";
    }else if(name=="prev")path="M12.5 5L7.5 10L12.5 15";
    else if(name=="next")path="M7.5 5L12.5 10L7.5 15";
    else if(name=="down"){box=16;path="M4.5 6.5L8 10L11.5 6.5";}
    else if(name=="search"){
        body=R"(<circle cx="9" cy="9" r="5.5"/>)";
        path="M13.2 13.2L16.5 16.5";
    }else if(name=="newFolder")path="M3 5.5Q3 4.5 4 4.5H8L9.5 6.5H16Q17 6.5 17 7.5V14.5Q17 15.5 16 15.5H4Q3 15.5 3 14.5ZM10 9V13M8 11H12";
    else if(name=="import"||name=="export"){
        path=name=="import"?"M10 4V12.5M6.5 9.5L10 13L13.5 9.5":"M10 4V13M6.5 7L10 3.5L13.5 7";
        path+="M4 14.5V15.5Q4 16.5 5 16.5H15Q16 16.5 16 15.5V14.5";
    }else if(name=="newNote")path="M10 4.5V15.5M4.5 10H15.5";
    else if(name=="sort")path="M7 5V15M4.5 7.5L7 5L9.5 7.5M13 15V5M10.5 12.5L13 15L15.5 12.5";
    else if(name=="select"){
        body=R"(<rect x="4" y="4" width="12" height="12" rx="2.5"/>)";
        path="M7.5 10.2L9.3 12L12.8 8.2";
    }else if(name=="grid"){
        box=18;
        body=R"(<rect x="3" y="3" width="4.5" height="4.5" rx="1"/><rect x="10.5" y="3" width="4.5" height="4.5" rx="1"/>
            <rect x="3" y="10.5" width="4.5" height="4.5" rx="1"/><rect x="10.5" y="10.5" width="4.5" height="4.5" rx="1"/>)";
    }else if(name=="list"){box=18;path="M3.5 5H14.5M3.5 9H14.5M3.5 13H14.5";}
    else if(name=="more"){
        solid=true;
        body=R"(<circle cx="4" cy="10" r="1.5"/><circle cx="10" cy="10" r="1.5"/><circle cx="16" cy="10" r="1.5"/>)";
    }else if(name=="swatch"){
        box=16;
        solid=true;
        body=R"(<rect x="1" y="1" width="14" height="14" rx="3"/>)";
    }else if(name=="check")path="M4 10L8.5 14.5L16 6";
    else if(name=="up"){box=16;path="M4.5 9.5L8 6L11.5 9.5";}
    else if(name=="clear")path="M6 6L14 14M14 6L6 14";
    else if(name=="move")path="M9 5.5L13.5 10L9 14.5M13 10H3.5M16.5 4V16";
    else return {};
    if(!path.isEmpty())body+="<path d=\""+path+"\"/>";
    const auto side=QByteArray::number(box),rgb=color.name().toLatin1(),none=QByteArrayLiteral("none");
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 "+side+" "+side+"\" width=\""+side+"\" height=\""+side+
        "\" fill=\""+(solid?rgb:none)+"\" stroke=\""+(solid&&name!="star"?none:rgb)+
        "\" stroke-width=\"1.75\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"+body+"</svg>";
}
inline QPixmap glyph(const QString &name,QColor color,int size,qreal dpr){
    const auto key=QStringLiteral("PenDotShelf/%1/%2/%3/%4").arg(name,color.name()).arg(size).arg(dpr);
    QPixmap pixmap;
    if(QPixmapCache::find(key,&pixmap))return pixmap;
    auto svg=glyphSvg(name,color);
    if(svg.isEmpty())return {};
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer,"svg");
    reader.setScaledSize(QSize(size,size)*dpr);
    pixmap=QPixmap::fromImage(reader.read());
    if(!pixmap.isNull()){
        pixmap.setDevicePixelRatio(dpr);
        QPixmapCache::insert(key,pixmap);
    }
    return pixmap;
}
inline QIcon icon(const QString &name,QColor color,int size,qreal dpr){
    return QIcon(glyph(name,color,size,dpr));
}
} // namespace Shelf
