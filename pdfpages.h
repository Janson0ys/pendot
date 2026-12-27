#pragma once
#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMutex>
#include <QSemaphore>
#include <QThread>
#include <QUuid>
#include <atomic>
#include <functional>
#include <QtCore/qt_windows.h>
#include <asyncinfo.h>
#include <shcore.h>
#include <shlwapi.h>
#include <winstring.h>
#include <wrl/client.h>

namespace Shelf {
namespace Pdf {
using Microsoft::WRL::ComPtr;

// Only the vtable prefixes used here, in Windows.Data.Pdf ABI order.
struct Size {float width,height;};
struct Rect {float x,y,width,height;};
struct Options : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_SourceRect(Rect*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_SourceRect(Rect)=0;
    virtual HRESULT STDMETHODCALLTYPE get_DestinationWidth(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_DestinationWidth(UINT32)=0;
    virtual HRESULT STDMETHODCALLTYPE get_DestinationHeight(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_DestinationHeight(UINT32)=0;
};
struct Page : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RenderToStreamAsync(IInspectable*,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE RenderWithOptionsToStreamAsync(IInspectable*,Options*,IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE PreparePageAsync(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Index(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Size*)=0;
};
struct Document : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetPage(UINT32,Page**)=0;
    virtual HRESULT STDMETHODCALLTYPE get_PageCount(UINT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPasswordProtected(boolean*)=0;
};
struct Load : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IUnknown*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IUnknown**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(Document**)=0;
};
struct Factory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE LoadFromFileAsync(IInspectable*,Load**)=0;
    virtual HRESULT STDMETHODCALLTYPE LoadFromFileWithPasswordAsync(IInspectable*,HSTRING,Load**)=0;
    virtual HRESULT STDMETHODCALLTYPE LoadFromStreamAsync(IInspectable*,Load**)=0;
};
struct Closable : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Close()=0;
};
struct OpenPage {
    ComPtr<Page> page;
    ~OpenPage(){
        ComPtr<Closable> close;
        if(page&&SUCCEEDED(page->QueryInterface(QUuid::fromString(u"30d5a829-7fa4-4026-83bb-d75bae4ea99e"),&close)))
            close->Close();
    }
};
inline bool completed(IInspectable *action){
    ComPtr<IAsyncInfo> info;
    if(!action||FAILED(action->QueryInterface(IID_PPV_ARGS(&info))))return false;
    QDeadlineTimer deadline(30000);
    AsyncStatus status;
    while(SUCCEEDED(info->get_Status(&status))){
        if(status!=Started)return status==Completed;
        if(deadline.hasExpired()){info->Cancel();break;}
        Sleep(1);
    }
    return false;
}
struct Module {
    HMODULE handle;
    explicit Module(const wchar_t *name):handle(LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){}
    Module(const Module &)=delete;
    Module &operator=(const Module &)=delete;
    ~Module(){if(handle)FreeLibrary(handle);}
    template<class T> T resolve(const char *name)const{
        return handle?reinterpret_cast<T>(GetProcAddress(handle,name)):nullptr;
    }
};
class Reader {
    Module com{L"combase.dll"},core{L"shcore.dll"},shell{L"shlwapi.dll"};
    decltype(&RoUninitialize) uninit=com.resolve<decltype(uninit)>("RoUninitialize");
    decltype(&RoActivateInstance) activate=com.resolve<decltype(activate)>("RoActivateInstance");
    decltype(&WindowsCreateStringReference) reference=com.resolve<decltype(reference)>("WindowsCreateStringReference");
    decltype(&SHCreateMemStream) memory=shell.resolve<decltype(memory)>("SHCreateMemStream");
    decltype(&CreateRandomAccessStreamOverStream) wrap=core.resolve<decltype(wrap)>("CreateRandomAccessStreamOverStream");
    ComPtr<Factory> factory;
    ComPtr<Document> document;
    bool initialized=false;
    QString path;
    QDateTime modified;
    qint64 length=0;
    UINT32 count=0;

    bool stream(IStream *data,ComPtr<IInspectable> &out)const{
        return data&&SUCCEEDED(wrap(data,BSOS_DEFAULT,QUuid::fromString(u"905a0fe1-bc53-11df-8c49-001e4fc686da"),&out));
    }
    bool open(const QString &file){
        if(!factory)return false;
        const QFileInfo info(file);
        if(!info.isFile()||info.size()<=0||info.size()>UINT_MAX)return false;
        if(document&&path==info.absoluteFilePath()&&modified==info.lastModified()&&length==info.size())return true;
        document.Reset();
        // A cached open file handle prevents Windows from moving the containing notebook.
        QFile input(file);
        if(!input.open(QIODevice::ReadOnly))return false;
        auto bytes=input.map(0,info.size());
        if(!bytes)return false;
        ComPtr<IStream> data;
        data.Attach(memory(bytes,UINT(info.size())));
        input.unmap(bytes);
        ComPtr<IInspectable> source;
        ComPtr<Load> loading;
        ComPtr<Document> pdf;
        boolean locked=true;
        if(!stream(data.Get(),source)||FAILED(factory->LoadFromStreamAsync(source.Get(),&loading))||
           !completed(loading.Get())||FAILED(loading->GetResults(&pdf))||!pdf||
           FAILED(pdf->get_IsPasswordProtected(&locked))||locked||FAILED(pdf->get_PageCount(&count))||!count)return false;
        document=std::move(pdf);
        path=info.absoluteFilePath();modified=info.lastModified();length=info.size();
        return true;
    }
    QSizeF sizeAt(UINT32 index,OpenPage &p)const{
        Size size;
        if(FAILED(document->GetPage(index,&p.page))||!p.page||FAILED(p.page->get_Size(&size))||
           !(size.width>0&&size.height>0&&size.width<1e7f&&size.height<1e7f))return {};
        return {size.width,size.height};
    }
public:
    Reader(){
        auto init=com.resolve<decltype(&RoInitialize)>("RoInitialize");
        auto get=com.resolve<decltype(&RoGetActivationFactory)>("RoGetActivationFactory");
        if(!init||!uninit||!get||!activate||!reference||!memory||!wrap)return;
        HRESULT result=init(RO_INIT_MULTITHREADED);
        if(result==RPC_E_CHANGED_MODE)result=init(RO_INIT_SINGLETHREADED);
        if(FAILED(result))return;
        initialized=true;
        HSTRING_HEADER header;
        HSTRING name;
        constexpr wchar_t type[]=L"Windows.Data.Pdf.PdfDocument";
        if(SUCCEEDED(reference(type,std::size(type)-1,&header,&name)))
            get(name,QUuid::fromString(u"433a0b5f-c007-4788-90f2-08143d922599"),&factory);
    }
    ~Reader(){
        document.Reset();factory.Reset();
        if(!initialized)return;
        // Its Direct3D device must go while Direct3D is still whole: left to the last moments of the process, it crashes.
        // The reader lets go of its last objects a few milliseconds late, so ask until it is out.
        if(auto unload=com.resolve<decltype(&CoFreeUnusedLibrariesEx)>("CoFreeUnusedLibrariesEx"))
            for(QDeadlineTimer limit(1000);GetModuleHandleW(L"Windows.Data.Pdf.dll")&&!limit.hasExpired();Sleep(5))unload(0,0);
        uninit();
    }
    QList<QSizeF> sizes(const QString &file){
        if(!open(file))return {};
        QList<QSizeF> result;
        for(UINT32 i=0;i<count;++i){
            OpenPage p;
            const auto size=sizeAt(i,p);
            if(size.isEmpty())return {};
            result<<size;
        }
        return result;
    }
    QImage render(const QString &file,int index,int width){
        if(index<0||width<=0||width>32768||!open(file)||UINT32(index)>=count)return {};
        OpenPage p;
        const auto size=sizeAt(index,p);
        if(size.isEmpty())return {};
        const double h=width*size.height()/size.width();
        if(h>32768||width*h>32*1024*1024)return {};
        const int height=qMax(1,qRound(h));
        HSTRING_HEADER header;
        HSTRING name;
        constexpr wchar_t type[]=L"Windows.Data.Pdf.PdfPageRenderOptions";
        ComPtr<IInspectable> object,output,action;
        ComPtr<Options> options;
        ComPtr<IStream> data;
        data.Attach(memory(nullptr,0));
        if(!stream(data.Get(),output)||FAILED(reference(type,std::size(type)-1,&header,&name))||
           FAILED(activate(name,&object))||FAILED(object->QueryInterface(QUuid::fromString(u"3c98056f-b7cf-4c29-9a04-52d90267f425"),&options))||
           FAILED(options->put_DestinationWidth(width))||FAILED(options->put_DestinationHeight(height))||
           FAILED(p.page->RenderWithOptionsToStreamAsync(output.Get(),options.Get(),&action))||!completed(action.Get()))return {};
        ULARGE_INTEGER end;
        if(FAILED(data->Seek({},STREAM_SEEK_END,&end))||!end.QuadPart||end.QuadPart>160*1024*1024||
           FAILED(data->Seek({},STREAM_SEEK_SET,nullptr)))return {};
        QByteArray encoded(end.LowPart,Qt::Uninitialized);
        ULONG read=0;
        if(FAILED(data->Read(encoded.data(),end.LowPart,&read))||read!=end.LowPart)return {};
        // WinRT may apply the display scale even with both dimensions specified.
        const auto image=QImage::fromData(encoded);
        if(image.isNull()||image.size()==QSize(width,height))return image;
        return image.scaled(width,height,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
};
class Service {
    QMutex gate;
    QSemaphore ready,done;
    std::function<void(Reader &)> job;
    QThread *worker=nullptr;
    std::atomic_bool stopped=false;

    void run(){
        Reader reader; // Release COM and DLLs before Windows starts thread teardown.
        for(;;){
            ready.acquire();
            if(!job)return;
            job(reader);
            done.release();
        }
    }
public:
    void call(std::function<void(Reader &)> request){
        // One synchronous request at a time, independent of the caller's event loop.
        QMutexLocker lock(&gate);
        auto *app=QCoreApplication::instance();
        if(stopped||!app)return;
        if(!worker){
            worker=QThread::create([this]{run();});
            worker->moveToThread(app->thread()); // The first caller may be short-lived.
            worker->start();
        }
        if(!worker->isRunning())return;
        job=std::move(request);
        ready.release();
        done.acquire();
        job={};
    }
    void stop(){
        stopped=true;
        QMutexLocker lock(&gate);
        if(!worker)return;
        ready.release();
        worker->wait();
        delete worker;
        worker=nullptr;
    }
};
inline Service &service(){
    static Service instance;
    return instance;
}
inline void stop(){service().stop();}
inline void watchQuit(){
    auto *app=QCoreApplication::instance();
    QObject::connect(app,&QCoreApplication::aboutToQuit,app,stop,Qt::DirectConnection);
    qAddPostRoutine(stop); // Also cover programs that never enter exec().
}
Q_COREAPP_STARTUP_FUNCTION(watchQuit)
} // namespace Pdf

inline QList<QSizeF> pdfSizes(const QString &file){
    QList<QSizeF> result;
    Pdf::service().call([&](Pdf::Reader &reader){result=reader.sizes(file);});
    return result;
}
inline QImage pdfPage(const QString &file,int index,int width){
    QImage result;
    Pdf::service().call([&](Pdf::Reader &reader){result=reader.render(file,index,width);});
    return result;
}
} // namespace Shelf
