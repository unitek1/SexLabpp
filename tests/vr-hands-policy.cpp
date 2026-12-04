#include "../src/Thread/VRHands/Policy.h"
#include <cassert>
#include <cstdint>
#include <iostream>
using namespace Thread::VRHands;
int main() {
    for (unsigned bits=0; bits<32; ++bits) {
        bool scene=bits&1, enabled=bits&2, valid=bits&4, down=bits&8, held=bits&16;
        assert(Policy::Suppress(scene,enabled,valid,down,held)==(scene&&enabled&&valid&&!down&&!held));
    }
    assert(Policy::Suppress(true,true,true,false,false)); // one hand idle
    assert(!Policy::Suppress(true,true,true,true,false)); // opposite hand gripping
    for (int mode=-2; mode<5; ++mode)
        for (unsigned b=0;b<4;++b)
            assert(Policy::Button(mode,b&1,b&2)==(mode==0 ? bool(b&1) : mode==1 ? bool(b&2) : mode==2 && bool(b)));
    for (std::uint32_t i=0;i<10000;++i) {
        const auto original=((i*2654435761u)&~Policy::Mask)|56u;
        const auto ghost=Policy::Disable(original);
        assert((ghost&Policy::Mask)==Policy::Ghost);
        assert(Policy::Disable(ghost)==ghost);
        assert(Policy::Restore(ghost,original)==original);
        const auto changed=ghost^0x20000000u;
        assert((Policy::Restore(changed,original)^original)==0x20000000u);
        assert(Policy::Restore((ghost&~Policy::Mask)|57u,original)==((ghost&~Policy::Mask)|57u));
    }
    std::cout<<"PASS: input validity, scene exits, independent hands, button modes, 10000 filter ownership cases\n";
}
