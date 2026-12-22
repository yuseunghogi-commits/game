// how hard is it to get somewhere: pairs of spots D metres apart -> walked distance over straight distance, and turns
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cmath>
#include <queue>
#include <algorithm>
#include <random>
using namespace std;
int main(int c,char**v){int W=atoi(v[2]),H=atoi(v[3]);double px=atof(v[4]),D=atof(v[5]);int N=atoi(v[6]);vector<unsigned char>a(W*H);FILE*f=fopen(v[1],"rb");if(!f||fread(a.data(),1,W*H,f)!=(size_t)W*H)return 1;fclose(f);
 mt19937 r(7);vector<double>rat,trn;vector<float>d(W*H,1e9f);vector<int>from(W*H,-1),touched;int fail=0,tr=0;
 auto see=[&](int p,int q){double x0=p%W+.5,y0=p/W+.5,x1=q%W+.5,y1=q/W+.5;int n=ceil(hypot(x1-x0,y1-y0)*2)+1;for(int i=0;i<=n;i++){double t=double(i)/n;if(!a[int(y0+(y1-y0)*t)*W+int(x0+(x1-x0)*t)])return false;}return true;};
 while((int)rat.size()<N&&tr++<N*20){int x=r()%W,y=r()%H;double t=(r()%36000)/36000.*6.2831853;int X=x+cos(t)*D*px,Y=y+sin(t)*D*px;if(X<0||Y<0||X>=W||Y>=H||!a[y*W+x]||!a[Y*W+X])continue;
  for(int q:touched){d[q]=1e9f;from[q]=-1;}touched.clear();priority_queue<pair<float,int>,vector<pair<float,int>>,greater<>>Q;int s=y*W+x,g=Y*W+X;d[s]=0;touched.push_back(s);Q.push({0,s});bool ok=false;
  auto h=[&](int q){return float(hypot(q%W-X,q/W-Y));};
  while(!Q.empty()){auto[e,p]=Q.top();Q.pop();if(p==g){ok=true;break;}if(e>d[p]+h(p)+.01f)continue;int px_=p%W,py=p/W;for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){if(!dx&&!dy)continue;int nx=px_+dx,ny=py+dy;if(nx<0||ny<0||nx>=W||ny>=H)continue;int n=ny*W+nx;if(!a[n])continue;if(dx&&dy&&(!a[py*W+nx]||!a[ny*W+px_]))continue;float w=d[p]+(dx&&dy?1.41421f:1.f);if(w<d[n]-1e-4f){if(d[n]>1e8f)touched.push_back(n);d[n]=w;from[n]=p;Q.push({w+h(n),n});}}}
  if(!ok){fail++;continue;}
  vector<int>P;for(int q=g;q>=0;q=from[q])P.push_back(q);vector<int>V={P[0]};size_t i=0;while(i+1<P.size()){size_t lo=i+1,st=1;while(i+st<P.size()&&see(P[i],P[i+st])){lo=i+st;st=st*1.3+1;}size_t hi=min(P.size()-1,i+st);while(hi>lo+1){size_t m=(lo+hi)/2;if(see(P[i],P[m]))lo=m;else hi=m;}i=lo;V.push_back(P[i]);}
  double L=0;int T=0;for(size_t k=1;k<V.size();k++){double ax=V[k]%W-V[k-1]%W,ay=V[k]/W-V[k-1]/W;L+=hypot(ax,ay);if(k>1){double bx=V[k-1]%W-V[k-2]%W,by=V[k-1]/W-V[k-2]/W;double q=fabs(atan2(ax*by-ay*bx,ax*bx+ay*by));if(q>.35)T++;}}
  rat.push_back(L/px/D);trn.push_back(T);}
 sort(rat.begin(),rat.end());sort(trn.begin(),trn.end());int n=rat.size();if(!n)return 2;printf("%s %d pairs %.0f m apart: walk %.0f m (x%.2f, p90 x%.2f), turns median %.0f p90 %.0f, no way %d\n",v[1],n,D,rat[n/2]*D,rat[n/2],rat[n*9/10],trn[n/2],trn[n*9/10],fail);}
