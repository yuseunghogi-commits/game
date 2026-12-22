// raster (0 wall, else floor) -> connected share, independent loops, area seen from a random spot
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cmath>
#include <algorithm>
#include <random>
using namespace std;
int main(int c,char**v){int W=atoi(v[2]),H=atoi(v[3]);double px=atof(v[4]);vector<unsigned char>a(W*H);FILE*f=fopen(v[1],"rb");if(!f||fread(a.data(),1,W*H,f)!=(size_t)W*H)return 1;fclose(f);
 vector<int>l(W*H,-1);vector<int>q;long fl=0,best=0;int bid=-1,id=0,holes=0;for(auto x:a)fl+=x>0;
 for(int pass=0;pass<2;pass++)for(int s=0;s<W*H;s++){if(l[s]>=0||(a[s]>0)!=(pass==0))continue;q={s};l[s]=id;bool edge=false;for(size_t k=0;k<q.size();k++){int x=q[k]%W,y=q[k]/W;if(!x||!y||x==W-1||y==H-1)edge=true;for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){if(!dx&&!dy)continue;if(pass==0&&dx&&dy)continue;int X=x+dx,Y=y+dy;if(X<0||Y<0||X>=W||Y>=H)continue;int n=Y*W+X;if(l[n]<0&&(a[n]>0)==(a[s]>0)){l[n]=id;q.push_back(n);}}}
  if(pass==0){if((long)q.size()>best){best=q.size();bid=id;}}else if(!edge&&q.size()/(px*px)>=1.0)holes++;id++;}
 mt19937 r(5);vector<double>ar,far;int R=720;while(ar.size()<500){int x=r()%W,y=r()%H;if(l[y*W+x]!=bid)continue;double A=0,F=0;for(int k=0;k<R;k++){double t=6.2831853*k/R,dx=cos(t),dy=sin(t),d=0;while(true){d+=.5;int X=floor(x+.5+dx*d),Y=floor(y+.5+dy*d);if(X<0||Y<0||X>=W||Y>=H||!a[Y*W+X])break;}A+=d*d/2*(6.2831853/R);F=max(F,d);}ar.push_back(A/px/px);far.push_back(F/px);}
 sort(ar.begin(),ar.end());sort(far.begin(),far.end());double ha=W*H/px/px/1e4;
 printf("%s floor %.0f m2 (%.0f%%) joined %.1f%% loops %d (%.1f per ha) seen median %.0f m2 (p90 %.0f), longest view median %.0f m p90 %.0f\n",v[1],fl/px/px,100.*fl/(W*H),100.*best/fl,holes,holes/ha,ar[250],ar[450],far[250],far[450]);}
