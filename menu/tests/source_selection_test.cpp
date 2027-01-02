// SPDX-License-Identifier: GPL-2.0-or-later
#include "../source/source_selection.h"
#include <cassert>
#include <cstdio>
using namespace Flow::SourceSelection;
int main() {
    for (int mask=0; mask<4; ++mask) {
        const bool usb=mask&1, pc=mask&2;
        int count=0, source=0;
        do {
            assert(Enabled(source,usb,pc));
            int next=Next(source,1,usb,pc);
            assert(Next(next,-1,usb,pc)==source);
            assert(++count<=4);
            source=next;
        } while (source!=0);
        assert(count==1+usb+pc+(usb||pc));
        assert(Usb(3,usb)==usb && Pc(3,pc)==pc);
        assert(!Usb(0,usb) && !Pc(0,pc));
        assert(Usb(1,usb) && !Pc(1,pc));
        assert(!Usb(2,usb) && Pc(2,pc));
    }
    assert(Next(0,1,true,false)==1);
    assert(Next(1,1,true,false)==3);
    assert(Next(3,1,true,false)==0);
    assert(Next(0,-1,true,false)==3);
    std::puts("Source selection tests passed");
}
