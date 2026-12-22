#include <assert.h>
#include "../experimental/w24/plan.h"
int main(void) {
    for(int id=0;id<=6;id++) {
        assert(cut_cf(id)==(id==3||id==5));
        assert(sharp_bus(id)==(id==4||id==5));
        assert(w24_valid(id,10,0)==(id>0 && id<6));
        assert(!w24_valid(id,599,id));
        for(int q=0;q<=5;q++)
            assert(w24_valid(id,600,q)==(id>0 && id<6 && q==id));
    }
}
