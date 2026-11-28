/* SPDX-License-Identifier: Apache-2.0 */
#include "geofence_geometry.h"
#include <math.h>
static double unwrap(double lon, double origin) {
    double delta=lon-origin;
    if (delta>180) delta-=360;
    if (delta< -180) delta+=360;
    return origin+delta;
}
static double cross(double ax,double ay,double bx,double by,double cx,double cy) {
    return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
}
static bool between(double a,double b,double x) { return x>=fmin(a,b)-1e-12 && x<=fmax(a,b)+1e-12; }
static bool on(double ax,double ay,double bx,double by,double x,double y) {
    return fabs(cross(ax,ay,bx,by,x,y))<=1e-12 && between(ax,bx,x) && between(ay,by,y);
}
static bool intersect(double ax,double ay,double bx,double by,double cx,double cy,double dx,double dy) {
    double a=cross(ax,ay,bx,by,cx,cy),b=cross(ax,ay,bx,by,dx,dy);
    double c=cross(cx,cy,dx,dy,ax,ay),d=cross(cx,cy,dx,dy,bx,by);
    return ((a>0 && b<0)||(a<0 && b>0)) && ((c>0 && d<0)||(c<0 && d>0)) ? true :
        on(ax,ay,bx,by,cx,cy)||on(ax,ay,bx,by,dx,dy)||on(cx,cy,dx,dy,ax,ay)||on(cx,cy,dx,dy,bx,by);
}
bool geofence_geometry_valid(const struct geofence_geometry *g) {
    if (g->shape>2 || g->count>16) return false;
    if (!g->shape) return g->count==0;
    if ((g->shape==1 && g->count!=2) || (g->shape==2 && g->count<3)) return false;
    double x[16],lo=0,hi=0;
    for (int i=0;i<g->count;++i) {
        if (!isfinite(g->lat[i]) || !isfinite(g->lon[i]) || g->lat[i]<=-90 || g->lat[i]>=90 ||
            g->lon[i]<-180 || g->lon[i]>180) return false;
        x[i]=unwrap(g->lon[i],g->lon[0]);
        if (!i) lo=hi=x[i]; else {lo=fmin(lo,x[i]);hi=fmax(hi,x[i]);}
    }
    if (hi-lo>=180) return false;
    if (g->shape==1) return fabs(x[0]-x[1])>1e-12 && fabs(g->lat[0]-g->lat[1])>1e-12;
    double area=0;
    for (int i=0;i<g->count;++i) {
        int j=(i+1)%g->count,k=(i+2)%g->count;
        /* Reject duplicate vertices and redundant/overlapping collinear corners. */
        if (fabs(cross(x[i],g->lat[i],x[j],g->lat[j],x[k],g->lat[k]))<=1e-12) return false;
        for (int n=i+1;n<g->count;++n)
            if (fabs(x[i]-x[n])<=1e-12 && fabs(g->lat[i]-g->lat[n])<=1e-12) return false;
        area+=(x[i]-x[0])*(g->lat[j]-g->lat[0])-(x[j]-x[0])*(g->lat[i]-g->lat[0]);
        for (int n=i+1;n<g->count;++n) {
            int m=(n+1)%g->count;
            if (n==j || m==i) continue;
            if (intersect(x[i],g->lat[i],x[j],g->lat[j],x[n],g->lat[n],x[m],g->lat[m])) return false;
        }
    }
    return fabs(area)>1e-12;
}
bool geofence_geometry_contains(const struct geofence_geometry *g, double lat, double lon) {
    double x=unwrap(lon,g->lon[0]);
    if (g->shape==1) return between(g->lat[0],g->lat[1],lat) && between(g->lon[0],unwrap(g->lon[1],g->lon[0]),x);
    bool inside=false;
    for (int i=0,j=g->count-1;i<g->count;j=i++) {
        double xi=unwrap(g->lon[i],g->lon[0]),xj=unwrap(g->lon[j],g->lon[0]);
        if (on(xi,g->lat[i],xj,g->lat[j],x,lat)) return true;
        if ((g->lat[i]>lat)!=(g->lat[j]>lat) && x<(xj-xi)*(lat-g->lat[i])/(g->lat[j]-g->lat[i])+xi) inside=!inside;
    }
    return inside;
}
