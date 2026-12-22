// split labels into connected pieces; pieces under the given area become wall
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace std;
int main(int c,char**v){int W=atoi(v[2]),H=atoi(v[3]),mn=atoi(v[4]);vector<int>a(W*H),o(W*H,0),q,src={0};FILE*f=fopen(v[1],"rb");if(fread(a.data(),4,W*H,f)!=(size_t)W*H)return 1;fclose(f);
 for(int s=0;s<W*H;s++){if(!a[s]||o[s])continue;int id=src.size();q={s};o[s]=id;for(size_t k=0;k<q.size();k++){int x=q[k]%W,y=q[k]/W;const int D[4][2]={{1,0},{-1,0},{0,1},{0,-1}};for(auto&d:D){int X=x+d[0],Y=y+d[1];if(X<0||Y<0||X>=W||Y>=H)continue;int n=Y*W+X;if(!o[n]&&a[n]==a[s]){o[n]=id;q.push_back(n);}}}
  if((int)q.size()<mn){for(int n:q){o[n]=-1;}}else src.push_back(a[s]);if((int)q.size()<mn){}}
 for(auto&x:o)if(x<0)x=0;f=fopen(v[1],"wb");fwrite(o.data(),4,W*H,f);fclose(f);f=fopen((string(v[1])+".map").c_str(),"wb");fwrite(src.data(),4,src.size(),f);fclose(f);}
