#ifdef _KERNEL
#include <sys/kauth.h>
#include <sys/proc.h>
#endif
#include "engine.h"

int str_display_enter(void);
void str_display_leave(void);

static int
str_display_ioctl(struct w100_softc *sc, void *data, bool bench)
{
    int error = str_display_enter();
    if (error) return error;
    error = bench ? wb_run(sc, data) : w100_set_qvga(sc, *(int *)data);
    str_display_leave();
    return error;
}

static int
str_rect_ioctl(struct w100_softc *sc, struct wb_rect *r)
{
    if (r->op!=WB_FILL && r->op!=WB_COPY) return EINVAL;
    struct wb_cmd c={.op=r->op};
    int error=str_display_enter();
    if (error) return error;
    error=wb_execute(sc,&c,r);
    str_display_leave();
    return error;
}
