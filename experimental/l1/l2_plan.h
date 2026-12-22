/* Shared by PID 1 and PXA suspend. The probe is outside the two hours. */
#define L2_PLAN(X) \
    X(1,10) X(2,600) X(3,600) X(4,600) X(5,600) X(6,600) X(7,600) \
    X(8,600) X(9,600) X(10,600) X(11,600) X(12,600) X(13,600)
#define L2_COUNT(n,s) +1
#define L2_SUM(n,s) +s
enum { L2_STEPS=0 L2_PLAN(L2_COUNT), L2_SECONDS=0 L2_PLAN(L2_SUM) };
_Static_assert(L2_STEPS==13 && L2_SECONDS==7210,"L2 plan duration");
