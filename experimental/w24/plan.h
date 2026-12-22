/* Only the embedded init can run the five RAM-root experiments. */
enum { BASE=1, STANDBY, CF_OFF, SHARP_BUS, COMBINED };
static inline int cut_cf(int id) { return id==CF_OFF || id==COMBINED; }
static inline int sharp_bus(int id) { return id==SHARP_BUS || id==COMBINED; }
static inline int w24_valid(int id,int secs,int qualified) {
    return id>=BASE && id<=COMBINED &&
        (secs==10 || (secs==600 && qualified==id));
}
