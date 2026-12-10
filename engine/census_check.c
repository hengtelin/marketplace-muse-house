#include <stdio.h>
#include <string.h>
#include "rig.h"
int main(int argc, char **argv){
    const char *name = argc > 1 ? argv[1] : "girl";
    rig_set_character(!strcmp(name, "sketchy") ? &CHAR_SKETCHY : !strcmp(name, "ana") ? &CHAR_ANA : !strcmp(name, "girl") ? &CHAR_GIRL : &CHAR_MAPUPU);
    muse_pixel_set_size(512);
    int mx=0; float arg=0;
    for(float t=0;t<=14.001f;t+=0.4f){
        muse_pose_t pose={.mode=MUSE_MODE_IDLE,.t=t,.mode_t=t,.level=0,.happy=0};
        muse_pixel_render(&pose);
        int enc,ncomp,mxcomp; char detail[2048];
        int vis=rig_census(&enc,&ncomp,&mxcomp,detail,sizeof detail);
        if(enc>mx){mx=enc; arg=t;}
        printf("t=%.1f interior=%d ncomp=%d max=%d visible=%d %s\n",t,enc,ncomp,mxcomp,vis,detail);
    }
    printf("MAX interior=%d at t=%.1f\n", mx, arg);
    return 0;
}
