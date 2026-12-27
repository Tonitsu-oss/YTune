// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Where libReactNative.Modules.Vsh.Media.sprx keeps the quick menu's music entry. Read from its own code, so that
// every firmware gives its own positions. Whatever is not recognised beyond doubt leaves ok() false: no menu entry.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
namespace pcm_transport {
struct Places {
    std::uint64_t signature=0x31534543414c5059ULL,token=0,type=0,table=0,show=0,hide=0,shuffle=0;
    std::uint64_t found=0,texts=0,awake=0; // texts, awake: the entry's fields are where card_meta and card_awake write them
    bool ok() const {return signature==0x31534543414c5059ULL&&found==1;}
};
constexpr std::uint32_t entry_size=0x27d0;
// Positions in the module. exports: the addresses of the four functions, relative to the module as well.
struct MediaExports {std::size_t set_type=0,get_type=0,current=0,info=0;};
class PlaceFinder {
    const unsigned char* code;std::size_t size;
    std::uint32_t word(std::size_t at) const {std::uint32_t v;std::memcpy(&v,code+at,4);return v;}
    bool is(std::size_t at,const char* bytes,std::size_t n) const {return at+n<=size&&!std::memcmp(code+at,bytes,n);}
    // An instruction of `length` bytes that ends in a distance from its own end.
    std::uint64_t target(std::size_t at,std::size_t length) const {
        return at+length+std::int64_t(std::int32_t(word(at+length-4)));
    }
    // mov reg,[rip+x] / mov [rip+x],reg
    bool uses(std::size_t from,std::size_t n,std::uint64_t wanted) const {
        for(std::size_t i=from;i<from+n&&i+6<=size;++i)
            if((code[i]==0x8b||code[i]==0x89)&&(code[i+1]&0xc7)==5&&target(i,6)==wanted)return true;
        return false;
    }
    // lea reg,[rip+x]
    std::size_t lea(std::size_t from,std::size_t n) const {
        for(std::size_t i=from;i<from+n&&i+7<=size;++i)
            if((code[i]==0x48||code[i]==0x4c)&&code[i+1]==0x8d&&(code[i+2]&0xc7)==5)return i;
        return size;
    }
    bool points(std::size_t from,std::size_t n,std::uint64_t wanted) const {
        for(std::size_t i=from,end=from+n;i<end;++i) {i=lea(i,end-i);if(i>=end)return false;if(target(i,7)==wanted)return true;}
        return false;
    }
    bool holds(std::size_t from,std::size_t n,std::uint32_t value) const {
        for(std::size_t i=from;i<from+n&&i+4<=size;++i)if(word(i)==value)return true;
        return false;
    }
public:
    // For the log: the fields the info function reads from an entry, lea reg,[reg+field].
    template<class F> void fields(std::size_t info,F each) const {
        for(std::size_t i=info;i<info+0x600&&i+7<=size;++i)
            if((code[i]&0xf8)==0x48&&code[i+1]==0x8d&&(code[i+2]&0xc0)==0x80&&(code[i+2]&7)!=4&&word(i+3)<entry_size)each(word(i+3));
    }
    PlaceFinder(const unsigned char* bytes,std::size_t n):code(bytes),size(n){}
    const char* find(const MediaExports& e,Places& p) const {
        const std::size_t furthest=size>0x700?size-0x700:0;
        if(e.set_type>=furthest||e.get_type>=furthest||e.current>=furthest||e.info>=furthest)return "exports";
        if(!is(e.get_type,"\x8b\x05",2))return "GetServiceType";
        p.type=target(e.get_type,6);
        if(!uses(e.set_type,12,p.type)||!uses(e.current,16,p.type))return "service type";
        const auto at=lea(e.current,0x30);
        if(at>=size)return "table";
        p.table=target(at,7);
        if(!holds(e.current,0x30,entry_size))return "entry size";
        // Not on every firmware (14.40). Without them the entry still gives the menus their play, pause and time bar;
        // the card script fills in the names.
        const auto known=[&](std::initializer_list<std::uint32_t> fields){for(auto f:fields)if(!holds(0,size,f))return 0;return 1;};
        p.texts=known({0x1060,0x130a,0x11b5,0x145f}); // title, artist, album, cover
        p.awake=known({0x2580,0x2594,0x259c});
        unsigned shows=0,hides=0;
        for(std::size_t i=16;i+0x100<=size;i+=16) {
            // a function of (source, type): type 0 stands for the current one
            if(!is(i,"\x55\x48\x89\xe5",4)||(code[i-1]!=0xcc&&code[i-1]!=0xc3)||!uses(i,0x40,p.type)||!points(i,0x60,p.table)||
               !holds(i,0x60,entry_size))continue;
            bool tested=false,large=false,cleared=false;
            for(std::size_t k=i;k<i+0x60;++k) {
                tested=tested||is(k,"\x85\xf6",2);
                large=large||(k<i+0x20&&is(k,"\x48\x81\xec",3)&&word(k+3)>=0x2000&&word(k+3)<0x3000);
                cleared=cleared||is(k,"\xc7\x00\x18\xfc\xff\xff",6);
            }
            if(!tested)continue;
            if(large&&holds(i,0x60,0xfffffc18U)){p.show=i;++shows;}
            else if(cleared){p.hide=i;++hides;}
        }
        if(shows!=1)return "register";
        if(hides!=1)return "remove";
        return nullptr;
    }
};
}
