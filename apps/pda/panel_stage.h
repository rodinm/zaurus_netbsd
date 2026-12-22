/* Bind visual confirmation to the clean panel-only attempt on this boot. */
static inline int panel_qualified(int pass, int attempt, int trial, int ok, int step) {
    return pass>0 && pass==attempt && trial==11 && ok==11 && step==2;
}
static inline int panel_request(int key,int ready) {
    if (key=='v') return ready?12:0;
    if (key=='p') return ready?0:11;
    return 0;
}
