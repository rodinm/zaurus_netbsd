extern int w26_mmc(int);
static int w26_empty, w26_qualified=-1;
static int
w26_state(void)
{
    int flags=0;
    if (!(GPIO(GPIO_GPLR0)&(1U<<C860_GPIO_SD_DETECT_PIN))) flags|=1;
    if (GPIO(GPIO_GPLR1)&(1U<<(C860_GPIO_SD_POWER_PIN-32))) flags|=2;
    if (device_find_by_xname("ld0")) flags|=4;
    if (device_find_by_xname("dk0")) flags|=8;
    return flags;
}
static int
sd_control(SYSCTLFN_ARGS)
{
    struct sysctlnode node=*rnode;
    int value=w26_state();
    node.sysctl_data=&value;
    int error=sysctl_lookup(SYSCTLFN_CALL(&node));
    if (error || !newp) return error;
#ifdef RAM27
    return EPERM;
#else
    if (curproc->p_pid!=1 || sd_slot_state()!=1 || value<1 || value>3)
        return EPERM;
    if (atomic_cas_uint(&busy,0,1)) return EBUSY;
    sysctl_unlock();
    KERNEL_LOCK(1,NULL);
    error=w26_mmc(value);
    KERNEL_UNLOCK_ONE(NULL);
    sysctl_relock();
    atomic_swap_uint(&busy,0);
    return error;
#endif
}
