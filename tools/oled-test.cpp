// c++ -std=c++17 tools/oled-test.cpp -o /tmp/oled-test && /tmp/oled-test
// Optional fixture arguments contain 128 bytes of EDID followed by 0x601 bytes of simulated DPCD.
#include "../src/IrisXeOledBrightness.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using Panel = IrisXeOledBrightness;
using Byte = unsigned char;
struct Bus {
    std::array<Byte,0x601> d{};
    int operations=0, fail=-1, corrupt=-1;
    bool offline=false;
    std::vector<unsigned> writes;
    Bus() {
        d[0x600]=1; d[0x301]=0xaa; d[0x302]=1;
        d[0x340]=1; d[0x341]=0x57; d[0x342]=1;
        d[0x354]=0x90; d[0x355]=1;
    }
    bool read(unsigned a,Byte *b,unsigned n) {
        assert(a+n<=d.size());
        if (++operations==fail || offline) return false;
        memcpy(b,d.data()+a,n);
        if (operations==corrupt) b[0]^=1;
        return true;
    }
    bool write(unsigned a,const Byte *b,unsigned n) {
        assert((a==0x354 && n==4) || (a==0x344 && n==1));
        writes.push_back(a);
        if (++operations==fail || offline) return false;
        if (a==0x344) assert(((d[a]^b[0])&~0x10)==0);
        else assert(!b[2] && !b[3] && b[0]+256*b[1]>=128 && b[0]+256*b[1]<=400);
        memcpy(d.data()+a,b,n);
        if(operations==corrupt) d[a]^=1;
        return true;
    }
};

static void cycle(Bus bus) {
    const auto original=bus.d;
    Panel p;
    assert(!p.state() && p.restore(bus) && !bus.operations);
    assert(p.apply(bus,0,1024));
    assert(bus.d[0x354]==128 && !bus.d[0x355]);
    assert(bus.d[0x344]==(original[0x344]|0x10));
    assert(bus.writes.front()==0x354);
    if (!(original[0x344]&0x10)) assert(bus.writes.at(1)==0x344);
    auto count=bus.writes.size();
    assert(p.apply(bus,0,1024) && bus.writes.size()==count);
    assert(p.apply(bus,1024,1024) && p.value()==400);
    assert(bus.d[0x354]==0x90 && bus.d[0x355]==1);
    assert(p.restore(bus) && bus.d==original && !p.state());
    count=bus.writes.size();
    assert(p.restore(bus) && bus.writes.size()==count);
}

int main(int argc,char **argv) {
    for(int i=1;i<argc;++i) {
        Bus bus; Byte edid[128];
        auto f=fopen(argv[i],"rb");
        assert(f && fread(edid,1,128,f)==128 && fread(bus.d.data(),1,bus.d.size(),f)==bus.d.size());
        assert(fgetc(f)==EOF); fclose(f);
        assert(Panel::matches(edid,sizeof(edid)));
        assert(!Panel::matches(edid,127));
        edid[10]++; edid[127]--; assert(!Panel::matches(edid,128));
        edid[10]--; edid[127]++; edid[114]++; edid[127]--; assert(!Panel::matches(edid,128));
        cycle(bus);
    }
    for (unsigned i=0;i<=1024;++i) {
        auto n=Panel::target(i,1024);
        assert(n>=128 && n<=400 && (!i || n>=Panel::target(i-1,1024)));
    }
    assert(Panel::target(~0u,1024)==400 && Panel::target(1,0)==0);
    for(auto ctrl:{0,0x10,0x80,0x90}) { Bus b; b.d[0x344]=ctrl; cycle(b); }
    for(auto a:{0x600,0x301,0x340,0x341,0x342,0x344,0x355,0x356}) {
        Bus b; Panel p; b.d[a]^=(a==0x341?0x10:1);
        if(a==0x355)b.d[a]=2;
        assert(!p.apply(b,123,1024) && b.writes.empty() && p.state()==0);
    }
    Bus good; Panel ok;
    assert(ok.apply(good,512,1024));
    int n=good.operations;
    for(int i=1;i<=n;++i){
        Bus b; Panel p; auto original=b.d;
        b.fail=i;
        assert(!p.apply(b,512,1024));
        assert(!p.state() && b.d==original);
    }
    // Silent corruption of the target or its readback must not be counted as success.
    for(int i:{4,5,6,7,8,9,11,12,13}){
        Bus b; Panel p; auto original=b.d;
        b.corrupt=i;
        assert(!p.apply(b,512,1024) && !p.state() && b.d==original);
    }
    for(int i=1;i<=4;++i){
        Bus b; Panel p; auto original=b.d;
        assert(p.apply(b,512,1024));
        b.fail=b.operations+i;
        assert(!p.apply(b,128,1024) && !p.state() && b.d==original);
    }
    Bus broken; Panel p; auto original=broken.d;
    assert(p.apply(broken,512,1024));
    broken.offline=true;
    assert(!p.apply(broken,256,1024) && p.state()==2);
    int stopped=broken.operations;
    assert(!p.apply(broken,220,1024) && stopped==broken.operations);
    broken.offline=false;
    assert(p.restore(broken) && broken.d==original && !p.state());
    assert(p.apply(broken,512,1024));
    broken.d[0x344]|=0x80;
    auto external=broken.d;
    assert(!p.restore(broken) && p.state()==2 && broken.d==external);
    std::printf("PASS %d snapshots, 1025 input levels, 4 control modes, 8 refusals, %d first-apply failures, 9 mismatches, live loss, rollback and ownership\n",argc-1,n);
}
