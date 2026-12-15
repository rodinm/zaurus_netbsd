/* Decode one bounded image at a time on the 64 MB C860. */
#ifndef PDA_PHOTO_H
#define PDA_PHOTO_H
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 4096
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STB_IMAGE_IMPLEMENTATION
#include "../player/stb_image.h"

typedef struct { unsigned char *data; int w,h; } Photo;
static void release_photo(Photo *p) {
    stbi_image_free(p->data);
    p->data=NULL;
}
static int load_photo(Photo *p,const char *file) {
    int n;
    release_photo(p);
    if (stbi_info(file,&p->w,&p->h,&n) && p->w>0 && p->h>0 && p->w*p->h<=2400000)
        p->data=stbi_load(file,&p->w,&p->h,&n,3);
    return p->data!=NULL;
}
static void blit_photo(Photo *p,int x,int y,int w,int h,int zoom,int dx,int dy) {
    if (!p->data) return;
    int width=w,height=w*p->h/p->w;
    if (height>h) { height=h; width=h*p->w/p->h; }
    if (width<1 || height<1) return;
    width*=zoom; height*=zoom;
    int left=(w-width)/2+dx,top=(h-height)/2+dy;
    for (int j=0;j<h;j++) {
        if (j<top || j>=top+height) continue;
        int row=(j-top)*p->h/height*p->w;
        for (int i=0;i<w;i++) {
            if (i<left || i>=left+width) continue;
            unsigned char *c=p->data+3*(row+(i-left)*p->w/width);
            ui_buf[(y+j)*ui_w+x+i]=rgb(c[0],c[1],c[2]);
        }
    }
}
#endif
