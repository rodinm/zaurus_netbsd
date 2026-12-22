#include <assert.h>
#include "../apps/pda/panel_stage.h"
int main(void) {
    assert(panel_request('p',0)==11);
    assert(panel_request('v',0)==0);
    int ready=panel_qualified(1,1,11,11,2);
    assert(ready && panel_request('p',ready)==0);
    assert(panel_request('v',ready)==12);
    assert(!panel_qualified(0,0,11,11,2));
    assert(!panel_qualified(1,2,11,11,2));
    assert(!panel_qualified(1,1,12,11,2));
    assert(!panel_qualified(1,1,11,0,2));
    assert(!panel_qualified(1,1,11,11,1));
}
