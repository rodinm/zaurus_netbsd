/* reTTYx wordmark. Each row uses five bits, one pixel of tracking.
 * Width 35 units. Keep the same lettering on the splash and toolbar. */
static inline void rettyx_logo(int x, int y, int unit) {
    static const uint8_t glyphs[6][7] = {
        { 0, 0, 23, 25, 16, 16, 16 },
        { 0, 0, 14, 17, 31, 16, 15 },
        { 31, 4, 4, 4, 4, 4, 4 },
        { 31, 4, 4, 4, 4, 4, 4 },
        { 17, 17, 10, 4, 4, 4, 4 },
        { 0, 0, 17, 10, 4, 10, 17 }
    };
    for (int g=0; g<6; g++) {
        uint16_t ink = g<2 ? UI_ACCENT : g==5 ? UI_MINT : UI_TEXT;
        for (int j=0; j<7; j++)
            for (int i=0; i<5; i++)
                if (glyphs[g][j] & (16>>i))
                    fill_rect(x+(6*g+i)*unit, y+j*unit, unit, unit, ink);
    }
}

/* A stepped skyline over the sea. Draw once using the normal RGB565 canvas. */
static inline void rettyx_startup(void) {
    static const int ridge[2][17] = {
        { 236,260,246,290,262,283,312,320,330,318,308,269,283,234,254,228,247 },
        { 277,306,298,319,314,338,346,363,368,354,345,332,314,321,282,294,268 }
    };
    uint16_t sea = paper ? rgb(191,224,229) : rgb(17,52,68);
    uint16_t far = paper ? rgb(132,184,193) : rgb(28,76,93);
    uint16_t near = paper ? rgb(60,120,137) : rgb(12,38,55);
    fill_rect(0,0,640,480,UI_BG);
    for (int i=0; i<64; i++) {
        int x=(i*137+23)%640, y=(i*i*13+17*i+19)%238;
        if (x<110 || x>530 || y<55 || y>190)
            fill_rect(x,y,2,2,i%5 ? far : UI_MINT);
    }
    rettyx_logo(145,80,10);
    fill_rect(194,168,56,26,UI_MINT);
    draw_string(206,173,"Z860",UI_BG,1);
    draw_string(274,173,"P O C K E T   U N I X",UI_MUTED,1);
    for (int y=-76; y<30; y+=2) {
        int dx=0;
        while ((dx+1)*(dx+1)+y*y<=76*76) dx++;
        if (y < -24 || (y+24)%10<6)
            fill_rect(320-dx,300+y,2*dx,2,rgb(255,146-y,42-y/2));
    }
    fill_rect(0,326,640,80,sea);
    for (int i=0; i<13; i++) {
        int w=96-6*i;
        fill_rect(320-w/2+(i*23%31)-15,329+5*i,w,2,i<6 ? UI_ACCENT : far);
    }
    for (int layer=0; layer<2; layer++) {
        for (int x=0; x<640; x+=4) {
            int a=ridge[layer][x/40], b=ridge[layer][x/40+1];
            int y=(a+(b-a)*(x%40)/40)&~3;
            int base=layer ? 364 : 326;
            if (y<base) fill_rect(x,y,4,base-y,layer ? near : far);
        }
    }
    for (int i=0; i<24; i++)
        fill_rect((i*199)%620,370+i*17%34,8+i%13,2,far);
    fill_rect(0,406,640,2,UI_MINT);
    draw_string(28,436,"NetBSD 10.2",UI_TEXT,1);
    draw_string(452,436,"Sharp Zaurus SL-C860",UI_MUTED,1);
}
