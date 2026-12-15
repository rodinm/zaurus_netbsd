/* Compiled into str.c only for the combined Boxer kernel. Share the
 * nonblocking STR request gate with synchronous graphics operations. */
int str_display_enter(void);
void str_display_leave(void);

int
str_display_enter(void)
{
    if (atomic_cas_uint(&busy, 0, 1)) return EBUSY;
    membar_enter();
    return 0;
}

void
str_display_leave(void)
{
    membar_exit();
    atomic_swap_uint(&busy, 0);
}
