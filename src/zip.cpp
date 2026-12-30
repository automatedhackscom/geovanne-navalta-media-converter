#include "zip.hpp"
#include "engine.hpp"
#include <array>
#include <fstream>
#include <set>
#include <random>
#include <algorithm>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace geo {
namespace {
void w16(std::ostream& o,uint16_t n){for(int i=0;i<2;i++)o.put(static_cast<char>(n>>(8*i)));}
void w32(std::ostream& o,uint32_t n){for(int i=0;i<4;i++)o.put(static_cast<char>(n>>(8*i)));}
void w64(std::ostream& o,uint64_t n){for(int i=0;i<8;i++)o.put(static_cast<char>(n>>(8*i)));}
uint64_t pos(std::ostream&o){auto p=o.tellp();if(p<0)throw Error("Unable to write ZIP");return static_cast<uint64_t>(p);}
const auto crcTable=[](){std::array<uint32_t,256> t{};for(uint32_t n=0;n<256;++n){uint32_t x=n;for(int k=0;k<8;k++)x=(x&1)?0xedb88320U^(x>>1):x>>1;t[n]=x;}return t;}();
uint32_t updateCrc(uint32_t c,const char* p,size_t n){for(size_t i=0;i<n;i++)c=crcTable[(c^static_cast<unsigned char>(p[i]))&255]^(c>>8);return c;}
struct Entry{std::string name;uint64_t size=0,offset=0;uint32_t crc=0;};
}
void exportZip(const fs::path& dest,const std::vector<fs::path>& files,const std::atomic_bool* cancel,std::function<void(double)> progress){
    if(files.empty())throw Error("No converted files available");
    for(auto&f:files)if(fs::absolute(f).lexically_normal()==fs::absolute(dest).lexically_normal())throw Error("ZIP destination is an input file");
    auto check=[&]{if(cancel&&cancel->load())throw Cancelled();};
    uint64_t total=0,done=0;for(auto&f:files)total+=fs::file_size(f);
    auto tmp=dest.parent_path()/path8(".geo-zip-"+std::to_string(std::random_device{}())+".tmp");
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove(p,ec);}} cleanup{tmp};
    std::ofstream o(tmp,std::ios::binary|std::ios::trunc);if(!o)throw Error("Unable to create ZIP");
    std::vector<Entry> entries;std::set<std::string> names;std::array<char,1<<16> buf{};
    for(auto&f:files){
        check();std::ifstream in(f,std::ios::binary);if(!in)throw Error("Cannot open "+utf8(f));
        auto name=utf8(f.filename());for(int n=2;names.contains(name);n++)name=utf8(f.stem())+"_"+std::to_string(n)+utf8(f.extension());
        if(name.size()>65535)throw Error("ZIP filename too long");
        names.insert(name);Entry e{name,fs::file_size(f),pos(o),0};
        // ZIP64 streaming descriptor: sizes are written after file data.
        w32(o,0x04034b50);w16(o,45);w16(o,0x0808);w16(o,0);w16(o,0);w16(o,0x21);
        w32(o,0);w32(o,0xffffffff);w32(o,0xffffffff);w16(o,static_cast<uint16_t>(name.size()));w16(o,20);
        o.write(name.data(),name.size());w16(o,1);w16(o,16);w64(o,0);w64(o,0);
        uint32_t crc=0xffffffff;uint64_t actual=0;
        while(in){check();in.read(buf.data(),buf.size());auto n=in.gcount();if(n<=0)break;
            crc=updateCrc(crc,buf.data(),static_cast<size_t>(n));o.write(buf.data(),n);actual+=n;done+=n;
            if(!o)throw Error("ZIP write failed (disk full?)");
            if(progress)progress(total?100.*done/total:0);
        }
        if(!in.eof()||actual!=e.size)throw Error("Source changed or read failed during ZIP export");
        e.crc=crc^0xffffffff;w32(o,0x08074b50);w32(o,e.crc);w64(o,e.size);w64(o,e.size);entries.push_back(e);
    }
    uint64_t central=pos(o);
    for(auto&e:entries){
        check();w32(o,0x02014b50);w16(o,45);w16(o,45);w16(o,0x0808);w16(o,0);w16(o,0);w16(o,0x21);
        w32(o,e.crc);w32(o,0xffffffff);w32(o,0xffffffff);w16(o,static_cast<uint16_t>(e.name.size()));w16(o,28);
        w16(o,0);w16(o,0);w16(o,0);w32(o,0);w32(o,0xffffffff);o.write(e.name.data(),e.name.size());
        w16(o,1);w16(o,24);w64(o,e.size);w64(o,e.size);w64(o,e.offset);
    }
    auto end=pos(o),centralSize=end-central;
    w32(o,0x06064b50);w64(o,44);w16(o,45);w16(o,45);w32(o,0);w32(o,0);
    w64(o,entries.size());w64(o,entries.size());w64(o,centralSize);w64(o,central);
    w32(o,0x07064b50);w32(o,0);w64(o,end);w32(o,1);
    w32(o,0x06054b50);w16(o,0);w16(o,0);w16(o,0xffff);w16(o,0xffff);w32(o,0xffffffff);w32(o,0xffffffff);w16(o,0);
    o.flush();if(!o)throw Error("Unable to complete ZIP archive");o.close();if(!o)throw Error("Failed to close ZIP archive");
    check();
    // Never overwrite an existing file. The UI selects a unique archive name.
#ifdef _WIN32
    if(!MoveFileW(tmp.c_str(),dest.c_str()))throw Error("Cannot save ZIP without overwrite (Windows error "+std::to_string(GetLastError())+")");
#else
    std::error_code ec;fs::create_hard_link(tmp,dest,ec);
    if(ec&&!fs::copy_file(tmp,dest,fs::copy_options::none,ec))throw Error("Cannot save ZIP without overwrite: "+ec.message());
#endif
    if(progress)progress(100);
}
}
