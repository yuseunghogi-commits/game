// Dumps every region's render buffers (core frame) and the fixtures for Docs/preview/viewer.html.
// A preview of the engine-independent geometry only: it is not an Unreal render.
#include "Core/YRDirector.h"
#include "Mesh/YRRegionMesh.h"
#include <cstdio>
#include <string>
using namespace yr; using namespace yr::mesh;
#include <cstdlib>
int main(int argc,char**argv){
  if(argc<2){std::printf("usage: yr_mesh_export <dir> [seed]\n");return 1;}
  World w; StartInfo s; BuildStartingWorld(w, argc>2?atoi(argv[2]):20190513, s);
  std::string dir=argv[1];
  FILE* bin=fopen((dir+"/mesh.bin").c_str(),"wb"); FILE* js=fopen((dir+"/mesh.json").c_str(),"w");
  long off=0;
  fprintf(js,"{\"start\":[%f,%f,%f],\"pieces\":[",s.x,s.z,s.yaw);
  bool first=true;
  auto Emit=[&](const Piece& p,int region){
    for(int k=0;k<kSurfaces;k++){const Buffer&b=p.surf[k]; if(b.Empty())continue;
      fprintf(js,"%s{\"region\":%d,\"surface\":\"%s\",\"verts\":%zu,\"tris\":%zu,\"off\":%ld}",first?"":",",region,SurfaceName((Surface)k),b.Verts(),b.Tris(),off); first=false;
      fwrite(b.pos.data(),4,b.pos.size(),bin); fwrite(b.nrm.data(),4,b.nrm.size(),bin); fwrite(b.uv0.data(),4,b.uv0.size(),bin); fwrite(b.uv1.data(),4,b.uv1.size(),bin); fwrite(b.col.data(),4,b.col.size(),bin); fwrite(b.idx.data(),4,b.idx.size(),bin);
      off+= (long)(b.pos.size()+b.nrm.size()+b.uv0.size()+b.uv1.size()+b.col.size()+b.idx.size())*4; }};
  for(int r=0;r<64;r++){ RegionBuild b=BuildRegion(w,r); Emit(b.main,r); Emit(b.moving,r);}
  Emit(BuildShell(w),-1);
  fprintf(js,"],\"fixtures\":["); first=true;
  for(int r=0;r<64;r++) for(const Fixture&f:AllFixtures(w.Region(r).content)){ fprintf(js,"%s[%f,%f,%d,%f,%d]",first?"":",",f.x,f.z,f.alongX?1:0,f.off?0.0:f.intensity,(int)w.blackout.count(r)); first=false;}
  fprintf(js,"]}"); fclose(js); fclose(bin); printf("start %f %f %f\n",s.x,s.z,s.yaw);
}
