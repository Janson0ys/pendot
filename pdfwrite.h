#pragma once
#include <setjmp.h>

namespace PdfWrite {
struct Page {QString path;int number;};

static bool write(const QString &path,const QList<Page> &pages,bool turn){
    auto dll=GetModuleHandleW(L"libmupdf.dll");
    if(!dll || pages.isEmpty())return false;
    using P=void*;
#define PDF_FN(name,result,...) \
    auto name=reinterpret_cast<result(*)(__VA_ARGS__)>(GetProcAddress(dll,#name)); \
    if(!name)return false
    PDF_FN(fz_new_context_imp,P,P,P,size_t,const char*);
    PDF_FN(fz_push_try,jmp_buf*,P);
    PDF_FN(fz_do_try,int,P);
    PDF_FN(fz_do_catch,int,P);
    PDF_FN(pdf_open_document,P,P,const char*);
    PDF_FN(pdf_create_document,P,P);
    PDF_FN(pdf_new_graft_map,P,P,P);
    PDF_FN(pdf_lookup_page_obj,P,P,P,int);
    PDF_FN(pdf_dict_gets,P,P,P,const char*);
    PDF_FN(pdf_bake_document,void,P,P,int,int);
    PDF_FN(pdf_graft_mapped_page,void,P,P,int,P,int);
    PDF_FN(pdf_dict_gets_inheritable,P,P,P,const char*);
    PDF_FN(pdf_to_int,int,P,P);
    PDF_FN(pdf_new_int,P,P,int64_t);
    PDF_FN(pdf_dict_puts_drop,void,P,P,const char*,P);
    PDF_FN(pdf_save_document,void,P,P,const char*,P);
    PDF_FN(pdf_drop_graft_map,void,P,P);
    PDF_FN(pdf_drop_document,void,P,P);
    PDF_FN(fz_drop_context,void,P);
#undef PDF_FN

    // Keep owning objects outside MuPDF's longjmp boundary.
    struct Source {QByteArray file;P doc=nullptr,map=nullptr;bool bake=false;};
    QHash<QString,Source> sources;
    for(const auto &p:pages)if(!sources.contains(p.path))sources.insert(p.path,{p.path.toUtf8()});
    const auto out=path.toUtf8();
    auto ctx=fz_new_context_imp(nullptr,nullptr,64<<20,"1.28.7");
    if(!ctx)return false;
    P volatile dst=nullptr;
    volatile bool ok=false;
    if(!setjmp(*fz_push_try(ctx)))if(fz_do_try(ctx)){
        dst=pdf_create_document(ctx);
        for(auto &s:sources){
            s.doc=pdf_open_document(ctx,s.file.constData());
            s.map=pdf_new_graft_map(ctx,dst);
        }
        // Grafting omits annotations. Flatten the whole source before copying even its first page.
        for(const auto &p:pages){
            auto &s=sources[p.path];
            if(pdf_dict_gets(ctx,pdf_lookup_page_obj(ctx,s.doc,p.number),"Annots"))s.bake=true;
        }
        for(auto &s:sources)if(s.bake)pdf_bake_document(ctx,s.doc,1,1);
        int i=0;
        for(const auto &p:pages){
            const auto &s=sources[p.path];
            pdf_graft_mapped_page(ctx,s.map,-1,s.doc,p.number);
            if(turn){
                auto obj=pdf_lookup_page_obj(ctx,s.doc,p.number);
                const int64_t angle=pdf_to_int(ctx,pdf_dict_gets_inheritable(ctx,obj,"Rotate"));
                pdf_dict_puts_drop(ctx,pdf_lookup_page_obj(ctx,dst,i),"Rotate",pdf_new_int(ctx,angle+90));
            }
            ++i;
        }
        pdf_save_document(ctx,dst,out.constData(),nullptr);
        ok=true;
    }
    if(fz_do_catch(ctx))ok=false;
    for(auto &s:sources){
        if(s.map)pdf_drop_graft_map(ctx,s.map);
        if(s.doc)pdf_drop_document(ctx,s.doc);
    }
    if(dst)pdf_drop_document(ctx,dst);
    fz_drop_context(ctx);
    if(!ok)QFile::remove(path);
    return ok;
}
} // namespace PdfWrite
