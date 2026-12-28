#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "object.h"
#include <unistd.h>
#include <sys/stat.h>

// A small static linker for x86-64 ET_REL. Addresses below are file
// offsets until symbol resolution. Both PT_LOADs use the same bias.
enum { BASE=0x400000, PAGE=4096, PROGBITS=1, SYMS=2, STRINGS=3, RELA=4, NOBITS=8 };
typedef struct Input Input;
typedef struct Section Section;
typedef struct Entry Entry;
struct Section {
    int kind,flags,align,link,info;
    long start,size,offset;
};
struct Input {
    char *path;
    unsigned char *bytes;
    long size;
    int count,nsyms;
    Section *sections,*symtab,*strings;
    long *got;
    Input *next;
};
struct Entry { char *name; long addr,got; int weak,needed; Entry *next; };
static Entry *defined[1024];
static Buffer image;
static char *pending;
static void cleanup(void) { if(pending) unlink(pending); }
static void bounds(Input *f,long offset,long size) {
    if(offset<0 || size<0 || size>f->size || offset>f->size-size)
        fail("%s: invalid ELF range",f->path);
}
static unsigned long get(Input *f,long offset,int width) {
    bounds(f,offset,width);
    unsigned long v=0;
    for(int i=width-1;i>=0;i--) v=(v<<8)|f->bytes[offset+i];
    return v;
}
static void check_index(Input *f,int j) {
    if(j<=0 || j>=f->count) fail("%s: bad section index",f->path);
}
static Input *read_input(char *path) {
    Input *f=alloc(sizeof(Input)); f->path=path;
    FILE *in=fopen(path,"rb");
    if(!in || fseek(in,0,SEEK_END)) fail("cannot open %s",path);
    f->size=ftell(in);
    if(f->size<64 || f->size>100000000) fail("%s: invalid object size",path);
    rewind(in);
    f->bytes=alloc(f->size+1);
    if(fread(f->bytes,1,f->size,in)!=(size_t)f->size || fclose(in)) fail("cannot read %s",path);
    if(memcmp(f->bytes,"\177ELF\2\1\1",7) || get(f,16,2)!=1 || get(f,18,2)!=62 || get(f,58,2)!=64)
        fail("%s: expected x86-64 ELF relocatable",path);
    long sh=get(f,40,8);
    f->count=get(f,60,2);
    bounds(f,sh,64*f->count);
    f->sections=alloc(f->count*sizeof(Section));
    for(int j=1;j<f->count;j++) {
        long p=sh+j*64;
        Section *s=&f->sections[j];
        s->kind=get(f,p+4,4); s->flags=get(f,p+8,8);
        s->start=get(f,p+24,8); s->size=get(f,p+32,8);
        s->link=get(f,p+40,4); s->info=get(f,p+44,4);
        s->align=get(f,p+48,8);
        if(s->size<0 || s->size>100000000) fail("%s: section too large",path);
        if(s->kind!=NOBITS) bounds(f,s->start,s->size);
        if(s->kind==SYMS) {
            if(f->symtab || s->size%24 || get(f,p+56,8)!=24) fail("%s: invalid symbol table",path);
            f->symtab=s;
            check_index(f,s->link);
            f->strings=&f->sections[s->link];
            f->nsyms=s->size/24;
            f->got=alloc(f->nsyms*sizeof(long));
        }
        if(s->kind==RELA && (s->size%24 || get(f,p+56,8)!=24)) fail("%s: bad relocation table",path);
        if((s->flags&2) && (s->kind!=PROGBITS && s->kind!=NOBITS))
            fail("%s: unsupported allocated section %d",path,s->kind);
        if((s->flags&2) && ((s->flags&1024) || (s->flags&5)==5))
            fail("%s: TLS or writable code unsupported",path);
        if(s->kind==9) fail("%s: expected explicit relocation addends",path);
    }
    if(!f->symtab || f->strings->kind!=STRINGS || !f->strings->size ||
       get(f,f->strings->start+f->strings->size-1,1)) fail("%s: invalid string table",path);
    return f;
}
static void layout(Input *inputs,int writable) {
    for(Input *f=inputs;f;f=f->next) {
        for(int j=1;j<f->count;j++) {
            Section *s=&f->sections[j];
            if(!(s->flags&2) || (s->flags&1)!=writable) continue;
            if(!s->align) s->align=1;
            if(s->align<1 || s->align>PAGE || (s->align&(s->align-1))) fail("%s: invalid alignment",f->path);
            if(s->flags&4) { while(image.len%s->align) write_le(&image,204,1); }
            else pad(&image,s->align);
            s->offset=image.len;
            if(s->kind==NOBITS) write_le(&image,0,s->size);
            else append_data(&image,f->bytes+s->start,s->size);
        }
    }
}
static char *symbol_name(Input *f,long pos) {
    long n=get(f,pos,4);
    if(n>=f->strings->size) fail("%s: invalid symbol name",f->path);
    return (char *)f->bytes+f->strings->start+n;
}
static Entry *lookup(char *name,int create) {
    unsigned hash=0;
    for(char *p=name;*p;p++) hash=hash*31+*p;
    hash%=1024;
    for(Entry *e=defined[hash];e;e=e->next) if(!strcmp(e->name,name)) return e;
    if(!create) return NULL;
    Entry *e=alloc(sizeof(Entry)); e->name=name;
    e->next=defined[hash]; defined[hash]=e;
    return e;
}
static long address(Input *f,long pos,int j) {
    long value=get(f,pos+8,8);
    if(j==0xfff1) return value;
    check_index(f,j);
    Section *s=&f->sections[j];
    if(!s->offset || value<0 || value>s->size) fail("%s: invalid allocated symbol",f->path);
    return BASE+s->offset+value;
}
static void collect(Input *f) {
    for(int j=1;j<f->nsyms;j++) {
        long p=f->symtab->start+j*24;
        int sec=get(f,p+6,2),binding=get(f,p+4,1)>>4;
        if(!sec || !binding) continue;
        char *name=symbol_name(f,p);
        if(binding>2 || sec==0xfff2) fail("%s: unsupported symbol %s",f->path,name);
        Entry *e=lookup(name,0);
        if(e && binding==2) continue;
        if(e && !e->weak) fail("%s: duplicate definition of %s",f->path,name);
        if(!e) e=lookup(name,1);
        e->addr=address(f,p,sec); e->weak=binding==2;
    }
}
static long resolve(Input *f,unsigned long index) {
    if(index>=(unsigned long)f->nsyms) fail("%s: bad symbol index",f->path);
    long p=f->symtab->start+index*24;
    int sec=get(f,p+6,2),binding=get(f,p+4,1)>>4;
    if(!binding && sec) return address(f,p,sec);
    char *name=symbol_name(f,p);
    Entry *e=lookup(name,0);
    if(e) return e->addr;
    if(binding==2) return 0;
    fail("%s: undefined symbol %s",f->path,name);
    return 0;
}
// Give each referenced global one GOT slot in definition order, even
// when several translation units contain independent undefined entries.
static Entry *global_entry(Input *f,unsigned long index) {
    if(index>=(unsigned long)f->nsyms) fail("%s: bad symbol index",f->path);
    long p=f->symtab->start+24*index;
    if(!(get(f,p+4,1)>>4)) return NULL;
    return lookup(symbol_name(f,p),0);
}
static void prepare_got(Input *files) {
    for(Input *f=files;f;f=f->next) {
        for(int j=1;j<f->count;j++) {
            Section *r=&f->sections[j];
            if(r->kind!=RELA) continue;
            for(long p=r->start;p<r->start+r->size;p+=24) {
                int type=get(f,p+8,4);
                if(type!=GOTPCREL && type!=41 && type!=42) continue;
                Entry *e=global_entry(f,get(f,p+12,4));
                if(e) e->needed=1;
            }
        }
    }
    for(Input *f=files;f;f=f->next) {
        for(int j=1;j<f->nsyms;j++) {
            if(!get(f,f->symtab->start+24*j+6,2)) continue;
            Entry *e=global_entry(f,j);
            if(e && e->needed && !e->got) {
                pad(&image,8);
                e->got=BASE+image.len;
                write_le(&image,e->addr,8);
            }
        }
    }
}
static void relocate(Input *f) {
    for(int j=1;j<f->count;j++) {
        Section *r=&f->sections[j];
        if(r->kind!=RELA) continue;
        check_index(f,r->info); check_index(f,r->link);
        if(&f->sections[r->link]!=f->symtab) fail("%s: bad relocation symbol table",f->path);
        Section *target=&f->sections[r->info];
        if(!target->offset) continue;
        for(long p=r->start;p<r->start+r->size;p+=24) {
            long offset=get(f,p,8);
            int type=get(f,p+8,4);
            unsigned long index=get(f,p+12,4),addend=get(f,p+16,8);
            if(!type) continue;
            int width=type==ABS64?8:4;
            if(offset<0 || offset>target->size-width) fail("%s: relocation outside section",f->path);
            long at=target->offset+offset;
            unsigned long value=resolve(f,index);
            if(type==GOTPCREL || type==41 || type==42) {
                Entry *e=global_entry(f,index);
                if(e) f->got[index]=e->got;
                if(!f->got[index]) {
                    pad(&image,8);
                    f->got[index]=BASE+image.len;
                    write_le(&image,value,8);
                }
                value=f->got[index]; type=PC32;
            }
            value+=addend;
            if(type==PC32 || type==PLT32) value-=BASE+at;
            else if(type!=ABS64 && type!=10 && type!=11) fail("%s: unsupported relocation %d",f->path,type);
            if(width==4 && (type==10?value>4294967295UL:(long)value!=(int)value))
                fail("%s: relocation overflow",f->path);
            for(int k=0;k<width;k++) { image.data[at+k]=value; value>>=8; }
        }
    }
}
static void segment(Buffer *h,int kind,int flags,int start,int size) {
    write_le(h,kind,4); write_le(h,flags,4);
    write_le(h,start,8);
    write_le(h,kind==1?BASE+start:0,8); write_le(h,kind==1?BASE+start:0,8);
    write_le(h,size,8); write_le(h,size,8); write_le(h,kind==1?PAGE:16,8);
}
static void executable(long entry,int data,char *path) {
    if(entry<BASE+PAGE || entry>=BASE+data) fail("entry outside executable segment");
    Buffer h={0};
    append_data(&h,"\177ELF\2\1\1",7); write_le(&h,0,9);
    write_le(&h,2,2); write_le(&h,62,2); write_le(&h,1,4);
    write_le(&h,entry,8); write_le(&h,64,8); write_le(&h,0,12);
    write_le(&h,64,2); write_le(&h,56,2); write_le(&h,3,2);
    write_le(&h,0,6);
    segment(&h,1,5,0,data);
    segment(&h,1,6,data,image.len-data);
    segment(&h,0x6474e551,6,0,0);
    memcpy(image.data,h.data,h.len);
    char *tmp=fmt("%s.XXXXXX",path);
    int fd=mkstemp(tmp);
    if(fd<0) fail("cannot create executable");
    pending=tmp; atexit(cleanup);
    FILE *out=fdopen(fd,"wb");
    if(!out || fwrite(image.data,1,image.len,out)!=(size_t)image.len || fclose(out))
        fail("failed to write executable");
    if(chmod(tmp,0755) || rename(tmp,path)) fail("cannot install %s",path);
    pending=NULL;
}
int main(int argc,char **argv) {
    Input *files=NULL,**tail=&files;
    char *output="a.out",*entry="_start";
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"-static")) continue;
        if(!strcmp(argv[i],"-m") && i+1<argc && !strcmp(argv[i+1],"elf_x86_64")) { i++; continue; }
        if(!strcmp(argv[i],"-o") && i+1<argc) output=argv[++i];
        else if(!strcmp(argv[i],"-e") && i+1<argc) entry=argv[++i];
        else if(*argv[i]=='-') fail("unsupported linker option %s",argv[i]);
        else { *tail=read_input(argv[i]); tail=&(*tail)->next; }
    }
    if(!files) fail("expected ELF object files");
    write_le(&image,0,PAGE);
    layout(files,0); pad(&image,PAGE);
    int data=image.len;
    layout(files,1);
    for(Input *f=files;f;f=f->next) collect(f);
    prepare_got(files);
    for(Input *f=files;f;f=f->next) relocate(f);
    Entry *start=lookup(entry,0);
    if(!start) fail("undefined entry %s",entry);
    if(image.len==data) write_le(&image,0,1);
    executable(start->addr,data,output);
    return 0;
}
