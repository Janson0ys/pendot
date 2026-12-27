#pragma once
#include <QBuffer>
#include <QImageReader>
#include <QToolButton>

namespace ToolIcons {
// Embedded from design/antigravity/toolbar and design/sidebar/icons so the plugin needs no loose assets.
inline QByteArray source(const QString &name){
    if(name=="line-solid")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <line x1="3.5" y1="12" x2="20.5" y2="12" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
</svg>)svg";
    if(name=="line-dashed")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <line x1="3.5" y1="12" x2="7.5" y2="12" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
  <line x1="10" y1="12" x2="14" y2="12" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
  <line x1="16.5" y1="12" x2="20.5" y2="12" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
</svg>)svg";
    if(name=="shape")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M12.3 8.8 L9 3 L3 13.5 L8.5 13.5" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
  <circle cx="16" cy="16" r="4.5" fill="none" stroke="#000000" stroke-width="2"/>
</svg>)svg";
    if(name=="line")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <line x1="5" y1="19" x2="19" y2="5" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
</svg>)svg";
    if(name=="arrow")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <line x1="5" y1="19" x2="18.5" y2="5.5" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
  <polyline points="11.5,5 19,5 19,12.5" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
</svg>)svg";
    if(name=="circle")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <circle cx="12" cy="12" r="8" fill="none" stroke="#000000" stroke-width="2"/>
</svg>)svg";
    if(name=="ellipse")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <ellipse cx="12" cy="12" rx="9" ry="5.5" fill="none" stroke="#000000" stroke-width="2"/>
</svg>)svg";
    if(name=="rect")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <rect x="3.5" y="5.5" width="17" height="13" rx="1.5" fill="none" stroke="#000000" stroke-width="2"/>
</svg>)svg";
    if(name=="triangle")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <polygon points="12,4 20.5,19 3.5,19" fill="none" stroke="#000000" stroke-width="2" stroke-linejoin="round"/>
</svg>)svg";
    if(name=="hold")return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <polyline points="3,7.5 7.5,4 12,8 16.5,4 21,7.5" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
  <line x1="12" y1="10.5" x2="12" y2="15.8" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
  <polyline points="9.5,13.5 12,16 14.5,13.5" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
  <line x1="3" y1="19.5" x2="21" y2="19.5" stroke="#000000" stroke-width="2" stroke-linecap="round"/>
</svg>)svg";
    return {};
}

inline void set(QAbstractButton *button,const QString &name,bool dark,const QString &fallback){
    auto svg=source(name);
    if(dark)svg.replace("#000000","#FFFFFF");
    if(name=="hold" && !button->isChecked())svg.replace("stroke-width=",R"(stroke-opacity="0.5" stroke-width=)");
    const int side=name=="shape"?24:18;
    const QSize size(side,side);
    const qreal dpr=button->devicePixelRatioF();
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer,"svg");
    reader.setScaledSize(size*dpr);
    auto image=reader.read();
    QIcon icon;
    if(!image.isNull()){
        image.setDevicePixelRatio(dpr);
        icon=QIcon(QPixmap::fromImage(image));
    }
    button->setIconSize(size);
    button->setIcon(icon);
    button->setText(icon.isNull()?fallback:QString());
}
}
